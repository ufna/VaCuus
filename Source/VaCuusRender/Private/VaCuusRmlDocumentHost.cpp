// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusRmlDocumentHost.h"

#include "VaCuusDefines.h"
#include "VaCuusPanelScheduler.h"
#include "VaCuusFrameSink.h"
#include "VaCuusInteractiveSnapshot.h"
#include "VaCuusRecordingRenderInterface.h"
#include "VaCuusScriptHost.h"
#include "VaCuusStats.h"
#include "VaCuusUIThread.h"
#include "VaCuusViewStatus.h"

#include "CoreGlobals.h"
#include "HAL/PlatformTLS.h"
#include "HAL/PlatformTime.h"
#include "RenderingThread.h"

#include <RmlUi/Core.h>
#include <limits>

namespace VaCuusRmlDocumentHost
{
/** Virtual source name for documents loaded from memory (used in RmlUi log messages). */
static const char* GMemorySourceName = "vacuus://memory.rml";

/**
 * How often the snapshot cost is logged (Verbose): the first frame, then every
 * ~10 s at 60 Hz. The DFS is cheap enough that measuring it every frame would
 * cost more than the walk, and one line per frame would be unreadable anyway.
 */
static constexpr uint64 GSnapshotLogInterval = 600;
}	 // namespace VaCuusRmlDocumentHost

FVaCuusRmlDocumentHost::FVaCuusRmlDocumentHost(const TSharedRef<IVaCuusFrameSink>& InSink,
	TSharedPtr<FVaCuusPanelBudget> InBudget)
	: Sink(InSink)
	, PanelBudget(MoveTemp(InBudget))
{
	// Runs on the owner's thread (the UI thread may not even exist yet). Nothing
	// RmlUi-affine may happen here -- that is Initialize()'s job.
}

FVaCuusRmlDocumentHost::~FVaCuusRmlDocumentHost()
{
	// Normal path: the UI thread already ran Shutdown(), so the context is gone and
	// only the retained recorder is left (which is why Recorder is not part of the
	// test below). A live context means teardown was skipped, and it can only be
	// finished on the thread that built it.
	if (Context != nullptr)
	{
		check(FVaCuusUIThread::IsInUIThread());
		Shutdown();
	}
}

bool FVaCuusRmlDocumentHost::Initialize(uint32 InViewId, const TSharedRef<FVaCuusViewStatus>& InStatus)
{
	check(FVaCuusUIThread::IsInUIThread());

	ViewId = InViewId;
	Status = InStatus;

	// Per-view render interface: RmlUi gives each distinct interface its own
	// RenderManager, which is what keeps this view's geometry, textures and command
	// buffer separate from every other view's.
	Recorder = MakeUnique<FVaCuusRecordingRenderInterface>();

	// The real size arrives with the first command (every command carries one) and
	// is applied before the first Update(), so nothing is ever laid out at 1x1.
	ContextName = FString::Printf(TEXT("VaCuusView%u"), ViewId);
	Context = Rml::CreateContext(
		Rml::String(TCHAR_TO_UTF8(*ContextName)), Rml::Vector2i(1, 1), Recorder.Get());
	if (!Context)
	{
		UE_LOG(LogVaCuus, Error, TEXT("View %u failed to create its Rml context"), ViewId);
		Recorder.Reset();
		return false;
	}

	UE_LOG(LogVaCuus, Log, TEXT("View %u booted on the UI thread (id %u; game thread is %u)"),
		ViewId, FPlatformTLS::GetCurrentThreadId(), GGameThreadId);
	return true;
}

void FVaCuusRmlDocumentHost::Shutdown()
{
	check(FVaCuusUIThread::IsInUIThread());

	if (Document)
	{
		// Announced like every other close (M4 Task 6) -- though on the one
		// production path that reaches this branch with a document still up,
		// RemoveView, the script host already ran OnViewRemoved and this call
		// finds no per-view JS state: the unload was dispatched THERE, before
		// the context died (the mirror of Exit's ordering, where the step-1a
		// CloseDocument loop empties this branch instead). Kept unconditional so
		// no close of a current document is ever silent to the seam.
		if (IVaCuusScriptHost* ScriptHost = FVaCuusUIThread::GetActiveScriptHost())
		{
			ScriptHost->OnDocumentClosing(ViewId);
		}

		// Queues the document unload; RmlUi processes it during RemoveContext (the
		// context destructor owns `unloaded_documents`, so nothing is left behind).
		Document->Close();
		Document = nullptr;

		// NO CLEARING FRAME HERE, unlike CloseDocument(), and the difference is that this
		// path takes the render target away rather than needing something drawn into it:
		// the ENQUEUE_RENDER_COMMAND below releases it (ReleaseResources_RenderThread), and
		// FVaCuusSlateElement::Draw_RenderThread draws nothing without one. Recording a
		// frame here would be impossible anyway -- RemoveContext runs immediately after.
		//
		// Same retraction as CloseDocument(): nothing is interactive any more, and no
		// future frame will say so on our behalf.
		PublishEmptyInteractiveSnapshot();
	}

	if (Context)
	{
		// Destroys this view's element tree, which releases its geometry and
		// textures back through Recorder (still alive, and staying alive -- see the
		// header: RmlUi keeps a RenderManager keyed on it until Rml::Shutdown()).
		Rml::RemoveContext(Rml::String(TCHAR_TO_UTF8(*ContextName)));
		Context = nullptr;
	}

	if (Sink.IsValid())
	{
		// Render-side teardown from THIS thread, so it is ordered after our own last
		// publish (same-thread enqueues keep their order); the sink ref rides
		// along in the lambda and dies with it, after the release has run.
		ENQUEUE_RENDER_COMMAND(VaCuusReleaseView)(
			[LocalSink = MoveTemp(Sink)](FRHICommandListImmediate&)
			{
				LocalSink->ReleaseResources_RenderThread();
			});
		Sink.Reset();
	}
}

void FVaCuusRmlDocumentHost::SetViewSize(FIntPoint InViewSize)
{
	check(FVaCuusUIThread::IsInUIThread());

	if (InViewSize == ViewSize || InViewSize.X <= 0 || InViewSize.Y <= 0)
	{
		return;
	}

	ViewSize = InViewSize;
	bPanelNeedsFrame = true;
	if (Context)
	{
		Context->SetDimensions(Rml::Vector2i(ViewSize.X, ViewSize.Y));
	}

	// The resize proof: this line only ever prints on the UI thread, in response to
	// a queued Resize command, and means the context has been re-laid out.
	UE_LOG(LogVaCuus, Log, TEXT("View %u size now %dx%d (UI thread %u)"),
		ViewId, ViewSize.X, ViewSize.Y, FPlatformTLS::GetCurrentThreadId());
}

void FVaCuusRmlDocumentHost::LoadDocumentFromFile(const FString& VfsPath, uint64 LoadSerial)
{
	check(FVaCuusUIThread::IsInUIThread());
	if (!Context)
	{
		ReportLoadResult(LoadSerial, /*bSuccess=*/false);
		return;
	}

	// Goes through Rml::GetFileInterface() (FVaCuusFileInterface): relative paths --
	// including the document's own <link>/<img> references -- resolve against
	// the ordered DevUI roots (plugin's Content/DevUI first -- D19).
	AdoptDocument(Context->LoadDocument(Rml::String(TCHAR_TO_UTF8(*VfsPath))),
		FString::Printf(TEXT("VFS ('%s')"), *VfsPath), LoadSerial);
}

void FVaCuusRmlDocumentHost::LoadDocumentFromMemory(const FString& RmlSource, uint64 LoadSerial)
{
	check(FVaCuusUIThread::IsInUIThread());
	if (!Context)
	{
		ReportLoadResult(LoadSerial, /*bSuccess=*/false);
		return;
	}

	AdoptDocument(
		Context->LoadDocumentFromMemory(
			Rml::String(TCHAR_TO_UTF8(*RmlSource)), VaCuusRmlDocumentHost::GMemorySourceName),
		TEXT("inline"), LoadSerial);
}

void FVaCuusRmlDocumentHost::AdoptDocument(Rml::ElementDocument* NewDocument, const FString& Description, uint64 LoadSerial)
{
	check(FVaCuusUIThread::IsInUIThread());

	if (!NewDocument)
	{
		// The previous document (if any) stays up: a failed load must not blank a
		// working view. The game thread hears about it through the status and can
		// decide on a fallback (vacuus.M1HUD does).
		UE_LOG(LogVaCuus, Error, TEXT("View %u failed to load the %s document"), ViewId, *Description);
		ReportLoadResult(LoadSerial, /*bSuccess=*/false);
		return;
	}

	CloseDocument();
	Document = NewDocument;
	bPanelNeedsFrame = true;

	// FocusFlag::Document, spelled out rather than left to the default, because
	// keyboard and pad navigation are DEAD without it. Tab, the arrow keys and
	// Return/Space all live in ElementDocument::ProcessDefaultAction, which only runs
	// when the keydown was dispatched to something inside a document -- and
	// Context::ProcessKeyDown falls back to the context ROOT when nothing holds focus
	// (Context.cpp:561-565). The root is not an ElementDocument and has no default
	// action, so every arrow key would be silently swallowed.
	//
	// NOT FocusFlag::Auto (the library default), and that is a policy choice: Auto
	// additionally focuses the first element carrying `autofocus`
	// (ElementDocument.cpp:371-388), which would make a freshly loaded HUD take the
	// keyboard away from the game the moment it appears -- exactly what controller
	// decision D9 exists to prevent. Focus lands on the document itself, which
	// bWantsKeyboardFocus deliberately does not count, so navigation works while the
	// game keeps its keys until the player actually moves the focus. Honouring
	// `autofocus` for a modal dialog is a per-view opt-in for a later milestone.
	Document->Show(Rml::ModalFlag::None, Rml::FocusFlag::Document);

	// THE HOST-ORDERED SCRIPT POINT (M4 Task 6, spec 2(f)): after the old
	// document's close above -- whose OnDocumentClosing dispatched unload JS
	// into the old context while it was still alive -- and after Show(), so the
	// captured <head> scripts run against a shown, current document. HERE and
	// never from Plugin::OnDocumentLoad: that hook fires inside
	// Context::LoadDocument (Context.cpp:296), before this function even
	// regains control, while a replace's OLD context is still the view's --
	// scripts executed there land in a context OnDocumentReady's recycle then
	// frees, leaving JS silently dead after every reload (v1's recorded bug,
	// spec 12.1).
	//
	// BEFORE ReportLoadResult, deliberately: scripts are the document's ready
	// signal (they run like `defer`), so a game thread that has seen the load
	// complete may assume they ran.
	if (IVaCuusScriptHost* ScriptHost = FVaCuusUIThread::GetActiveScriptHost())
	{
		ScriptHost->OnDocumentReady(ViewId, Document);
	}

	UE_LOG(LogVaCuus, Log, TEXT("View %u loaded the %s document (%dx%d)"),
		ViewId, *Description, ViewSize.X, ViewSize.Y);
	ReportLoadResult(LoadSerial, /*bSuccess=*/true);
}

void FVaCuusRmlDocumentHost::ReportLoadResult(uint64 LoadSerial, bool bSuccess)
{
	if (!Status.IsValid() || LoadSerial == 0)
	{
		return;
	}

	// Result first, serial second (release): a game-thread reader that sees the new
	// serial is guaranteed to see the matching result.
	Status->LoadResult.store(
		static_cast<uint8>(bSuccess ? EVaCuusLoadResult::Succeeded : EVaCuusLoadResult::Failed),
		std::memory_order_relaxed);
	Status->LoadCompletedSerial.store(LoadSerial, std::memory_order_release);
}

void FVaCuusRmlDocumentHost::CloseDocument()
{
	check(FVaCuusUIThread::IsInUIThread());

	if (Document)
	{
		// Unload JS first (M4 Task 6): OnDocumentClosing runs `vacuus.onUnload`
		// in this view's context BEFORE Close() below queues the unload, so the
		// callback sees a document that is still current -- the spec 3.4 order,
		// identical on every path that funnels through here (explicit close, the
		// replace inside AdoptDocument, the in-band Shutdown drain, Exit's
		// hard-stop close loop).
		if (IVaCuusScriptHost* ScriptHost = FVaCuusUIThread::GetActiveScriptHost())
		{
			ScriptHost->OnDocumentClosing(ViewId);
		}

		// QUEUES the unload -- it does not perform it. Close() only calls
		// Context::UnloadDocument (ElementDocument.cpp:421-425), which moves the document
		// into the context's `unloaded_documents` list; the elements, their compiled
		// geometry and their textures are not freed until the context's next Update()
		// reaches ReleaseUnloadedDocuments (Context.cpp:217-218). So a close with no
		// further Update() leaks the whole document tree on both sides until
		// Rml::RemoveContext.
		Document->Close();
		Document = nullptr;

		// THE ONE FRAME THIS VIEW STILL OWES, and the reason HasView() below has a second
		// clause. It is not an optimisation; without it the closed document stays on screen
		// forever.
		//
		// On an idle UI the render target is the ONLY copy of the pixels -- the idle gate
		// withholds every frame that draws what the render thread already has, so the
		// recorder will never resend them -- and FVaCuusSlateElement::Draw_RenderThread
		// composites that RT unconditionally, outside its `PendingBuffers.Num() > 0` branch
		// (VaCuusSlateElement.cpp:148-231). Any path that stops recording must therefore emit
		// one CLEARING frame first: an empty command list hashes differently from the last
		// published one, so it publishes, and the replayer opens its pass with
		// ERenderTargetActions::Clear_Store (VaCuusReplayRenderer.cpp:263) -- that clear with
		// no draws behind it is what wipes the view.
		//
		// Before this flag existed, HasView() went false the moment Document did, the UI
		// thread's record loop skipped this view for good (VaCuusUIThread.cpp:1220-1223), and
		// the player was left with a pixel-perfect ghost of a dead document: clicks fall
		// through (the empty snapshot below), the cursor reverts, focus is released, and
		// nothing dismisses it short of loading another document, hiding the widget or
		// destroying the view. SetVisible(false) had this right all along -- see the comment
		// there, which describes this exact failure and rules it out for the hide path.
		//
		// The frame it buys is also the Update() that drains `unloaded_documents`, so it
		// discharges both debts at once.
		bOwesClearingFrame = true;

		// The snapshot retraction, separately and immediately: hit coverage must stop
		// NOW, not one frame later, or the game thread keeps answering Handled from the
		// closed document's geometry for a frame. It is also the only retraction that
		// survives the one path where the clearing frame cannot run -- an in-band Shutdown
		// closes every document and then leaves the loop (VaCuusUIThread.cpp:1282-1296) --
		// and there the render side is retracted by Shutdown()'s
		// ReleaseResources_RenderThread instead, which drops the RT outright.
		PublishEmptyInteractiveSnapshot();
	}
}

void FVaCuusRmlDocumentHost::SetVisible(bool bVisible)
{
	check(FVaCuusUIThread::IsInUIThread());

	if (!Document)
	{
		return;
	}

	bPanelNeedsFrame = true;
	// HIDE THE DOCUMENT rather than stop recording the view. Hide still works, but not by
	// the mechanism this comment used to describe, and the correction matters because the old
	// wording sends a reader looking for a bug that is not there.
	//
	// WHAT HAPPENS: Hide() sets `visibility: hidden` on the document
	// (ThirdParty/RmlUi/Source/Core/ElementDocument.cpp:406-419), so the next recorded frame's
	// Render() emits nothing at all. An empty command list hashes differently from the last
	// published frame's, so that ONE frame publishes; the replayer opens its render pass with
	// ERenderTargetActions::Clear_Store (VaCuusReplayRenderer.cpp:263), and that clear with no
	// draws behind it is what wipes this view's render target. Every hidden frame after it
	// records the same empty list, hashes equal, and is WITHHELD by the idle gate.
	//
	// So: one empty publish, not one per frame. "The view keeps publishing frames, they are
	// simply empty" has been false since M2 Task 12, and the warning that used to follow it --
	// "skipping the frame would leave the last published content in this view's render target"
	// -- describes exactly what the gate now does from the second hidden frame onward. That is
	// safe for the reason the old comment had no way to state: the RT was already cleared by
	// the frame before, so withholding a frame that would clear it again changes nothing.
	//
	// The alternative that warning was really aimed at is still ruled out. Skipping the frame
	// ENTIRELY -- never recording, never publishing -- would leave the last VISIBLE content in
	// the RT, because nothing would ever emit the empty frame that clears it. A hidden view
	// therefore owes the clearing publish before vacuus.StaticSleep can skip any frames.
	// It also stops claiming hit coverage without any extra work here, because the
	// snapshot walk skips invisible elements (VaCuusInteractiveSnapshot.cpp:520-523).
	if (bVisible)
	{
		// FocusFlag::Keep, not Document: Hide() ran UnfocusDocument() but left this
		// document's own focus chain intact (ElementDocument.cpp:415-418), so Keep
		// re-focuses the leaf the player was on (ElementDocument.cpp:392-395, the
		// focus_previous branch calling GetFocusLeafNode) and a hide/show round trip does
		// not throw away where they were. It degrades to focusing the document when there
		// was no leaf, which is the Document case.
		Document->Show(Rml::ModalFlag::None, Rml::FocusFlag::Keep);
	}
	else
	{
		Document->Hide();
	}

	UE_LOG(LogVaCuus, Verbose, TEXT("View %u is now %s"), ViewId, bVisible ? TEXT("visible") : TEXT("hidden"));
}

bool FVaCuusRmlDocumentHost::HasView() const
{
	check(FVaCuusUIThread::IsInUIThread());

	// bOwesClearingFrame is what keeps a just-closed view recordable for exactly one more
	// frame. See CloseDocument() for why that frame is mandatory; the short version is that
	// the render target is the only copy of an idle UI's pixels, so a view that stops being
	// recorded stops being erasable.
	//
	// Context and ViewSize are still hard requirements: with no context there is nothing to
	// Update() or Render(), and at a degenerate size the replayer skips its draw pass
	// entirely (VaCuusReplayRenderer.cpp:53-74) so the clearing frame would clear nothing.
	// Neither case can leave a ghost anyway -- a view that never had a size never published
	// pixels, and a view whose context is gone has been through Shutdown(), which released
	// the render target itself.
	return Context != nullptr && (Document != nullptr || bOwesClearingFrame) &&
		ViewSize.X > 0 && ViewSize.Y > 0;
}

void FVaCuusRmlDocumentHost::DrainAsyncArrivals()
{
	check(FVaCuusUIThread::IsInUIThread());

	// UNGATED ON HasView(), WHICH IS THE POINT (bead akj.6.27): the drain touches recorder
	// state only -- it moves finished payloads into the pending command buffer -- so it needs
	// neither a document nor a size, and the two states that fail HasView() while decodes are
	// in flight (a view still waiting for its first size, a view between its clearing frame and
	// its next load) are exactly the ones that used to strand them.
	//
	// The Recorder null-check is teardown, not an unsized view: Shutdown() drops the context
	// but deliberately keeps the recorder alive for RmlUi, and a host that failed
	// Initialize() has neither. A retired host is not in the UI thread's Hosts map anyway, so
	// in practice this only guards the failed-Initialize case.
	if (Recorder)
	{
		Recorder->DrainCompletedDecodes();
	}
}

uint64 FVaCuusRmlDocumentHost::GetNumDecodeArrivals() const
{
	// No thread assert on purpose -- the counter is atomic precisely so a test (or a
	// diagnostic) can read it from off the UI thread; see the recorder's accessor.
	return Recorder ? Recorder->GetNumDecodeArrivals() : 0;
}

/**
 * VaCuus-dqs.2. THE CORE-LEVEL ENTRY POINTS, MATCHED ON THIS VIEW'S RENDER INTERFACE.
 *
 * RenderManager::ReleaseTexture / ReleaseAllTextures look public in RenderManager.h:98-99 and
 * are NOT -- they sit behind the class's private section, which is why Core.cpp reaches them
 * through its friend RenderManagerAccess (Core.cpp:386-408). The supported door is
 * Rml::ReleaseTexture(source, render_interface) / Rml::ReleaseTextures(render_interface)
 * (Core.h:156, :161), and handing them THIS host's recorder is what keeps the release
 * per-view: RmlUi keys a RenderManager -- and therefore a FileTextureDatabase -- on the render
 * interface, and every view has its own.
 *
 * The release lands in the recorder as ordinary ReleasedTextures traffic, so it rides the
 * existing publish path: resource traffic defeats the idle gate, the replayer retires the
 * handles on the next replayed buffer, and vacuus.TextureStats / vacuus.textureStats() drop
 * accordingly. Nothing new had to be told about this.
 */
bool FVaCuusRmlDocumentHost::ReleaseTextures(const FString& Source)
{
	check(FVaCuusUIThread::IsInUIThread());

	if (!Recorder.IsValid())
	{
		return false;
	}

	if (Source.IsEmpty())
	{
		// No count comes back (Rml::ReleaseTextures returns void), so this answers "there was
		// a render interface to ask" rather than inventing a number. The census is where the
		// size of the effect is read.
		Rml::ReleaseTextures(Recorder.Get());
		return true;
	}
	return Rml::ReleaseTexture(Rml::String(TCHAR_TO_UTF8(*Source)), Recorder.Get());
}

Rml::Context* FVaCuusRmlDocumentHost::GetContext() const
{
	// Handed to the UI thread's input drain, which owns every FKey/modifier/button
	// translation (see IVaCuusDocumentHost::GetContext for why the seam is here).
	// Note it stays valid while there is no DOCUMENT: input into an empty context is
	// harmless, and refusing it would mean losing the mouse-leave that clears hover.
	check(FVaCuusUIThread::IsInUIThread());
	return Context;
}

/**
 * VaCuus-dqs.3: the texture budget, and it is OFF BY DEFAULT.
 *
 * A plugin that silently unloads a buyer's art because of a heuristic is a support ticket, so
 * this ships as something you turn on with a number you chose after looking at
 * vacuus.TextureStats on your own screen. Zero means the behaviour every version until now
 * had: nothing is ever evicted, which is also RmlUi's own (FileTextureDatabase has no
 * eviction at all).
 *
 * WHICH BYTES IT COUNTS IS PART OF WHAT IT MEANS, and the help text says so (VaCuus-cyn). The
 * number is compared in the bytes the PLATFORM RESERVES wherever the view's replayer could ask
 * -- the same figure vacuus.TextureStats prints as ALLOCATED -- and falls back to the logical
 * extent x bpp sum where it could not. The two differ by ~46% on icon-sized art
 * (VaCuus.Render.Texture.PlatformSize), so a knob that took a census figure and quietly meant
 * something 46% larger by it would be worse than one that named its unit.
 */
static TAutoConsoleVariable<int32> CVarVaCuusTextureBudgetMB(
	TEXT("vacuus.TextureBudgetMB"),
	0,
	TEXT("0 (default) = never evict UI textures, which is RmlUi's own behaviour.\n")
		TEXT("N = evict file textures not drawn recently until this view's total is under N MiB.\n")
		TEXT("N IS IN THE BYTES THE PLATFORM RESERVES -- the figure vacuus.TextureStats labels ALLOCATED -- ")
		TEXT("so a number read off that census means here what it meant there. Where no RHI can be asked ")
		TEXT("(NullRHI) the comparison falls back to the LOGICAL extent x bpp sum, which for icon-sized art ")
		TEXT("runs ~46% lower. The eviction log line names which of the two it used. See VaCuus-dqs.3, VaCuus-cyn."));

/**
 * How long a texture must go UNDRAWN before it is evictable, in RECORDED frames.
 *
 * RECORDED, NOT PUBLISHED, and the difference is the whole gate: a static HUD records
 * thousands of frames per publication, so a published-frame clock would evict a screen nobody
 * is touching. The default is deliberately long -- at a few hundred frames a second, 1800 is
 * several seconds of not being drawn, which no scrolled-off catalogue row reaches by accident
 * and no visible element ever reaches at all.
 */
static TAutoConsoleVariable<int32> CVarVaCuusTextureEvictIdleFrames(
	TEXT("vacuus.TextureEvictIdleFrames"),
	1800,
	TEXT("Recorded frames a texture must go undrawn before vacuus.TextureBudgetMB may evict it."));

/**
 * THE SWEEP, at the top of the frame and never inside it.
 *
 * Rml::ReleaseTexture walks and mutates the FileTextureDatabase; doing that between
 * Context::Update() and Context::Render() would change the cache while the render is walking
 * it. Here, before BeginFrame, the previous frame's draw record is complete and nothing is
 * mid-walk -- so this is the one point where the question "what has not been drawn lately"
 * has a settled answer and acting on it is safe.
 *
 * THE LOW-WATER MARK IS 80% OF THE BUDGET, not the budget itself, and that is the hysteresis
 * the recorder's CollectEvictableSources asks its caller for: evicting down to the ceiling
 * would put the very next load back over it and start a decode-per-frame loop. A returning
 * texture costs a synchronous probe plus a decode, and EnsureLoaded recovers its source with
 * a linear scan of the whole database, so thrash is super-linear in exactly the database big
 * enough to need this.
 *
 * THE BUDGET IS CONVERTED DOWN INTO THE RECORDER'S UNIT, NOT THE TOTAL UP INTO THE CVAR'S
 * (VaCuus-cyn), even though the cvar is the number a human typed and the log has to speak in
 * it. Everything under this line -- the comparison, the low-water mark, and every per-texture
 * figure CollectEvictableSources adds up as it walks -- is the recorder's own logical bytes,
 * and converting the one threshold keeps all of it in a single unit. Scaling the total instead
 * would compare in allocated bytes and then evict against a low-water mark in logical ones:
 * two units in one decision, with a ~46% gap between them, which is the shape of the bug this
 * is fixing rather than a fix for it. The scale is only ever applied to the two numbers that
 * cross the seam, and both LOG LINES SAY WHICH UNIT THEY ARE PRINTING.
 */
void FVaCuusRmlDocumentHost::SweepTextureBudget()
{
	check(FVaCuusUIThread::IsInUIThread());

	const int32 BudgetMB = CVarVaCuusTextureBudgetMB.GetValueOnAnyThread();
	if (BudgetMB <= 0 || !Recorder.IsValid())
	{
		return;
	}

	// Two relaxed atomic loads, no render-thread round trip: the sink's census is published at
	// the far end whenever the texture set actually changed. A view that has not published yet
	// leaves this unknown and every conversion below is an identity, i.e. exactly the
	// pre-VaCuus-cyn behaviour, which is the right answer when there is nothing resident to
	// have a ratio about.
	FVaCuusTextureUnitScale Scale;
	if (Sink.IsValid())
	{
		Sink->GetPublishedTextureCensus(Scale.LogicalBytes, Scale.AllocatedBytes);
	}
	const TCHAR* const Unit = Scale.IsKnown() ? TEXT("allocated") : TEXT("logical");

	const uint64 BudgetBytes = Scale.AllocatedToLogical(uint64(BudgetMB) * 1024ull * 1024ull);
	const uint64 LowWater = (BudgetBytes * 4ull) / 5ull;
	const uint64 Tracked = Recorder->GetTrackedTextureBytes();
	if (Tracked <= BudgetBytes)
	{
		return;
	}

	// The one number the log prints that the caller can compare against what they typed.
	const double TrackedMB = double(Scale.LogicalToAllocated(Tracked)) / (1024.0 * 1024.0);

	TArray<FString> Evictable;
	Recorder->CollectEvictableSources(
		LowWater, uint64(FMath::Max(0, CVarVaCuusTextureEvictIdleFrames.GetValueOnAnyThread())), Evictable);
	if (Evictable.Num() == 0)
	{
		// OVER BUDGET WITH NOTHING COLD ENOUGH TO DROP is a legitimate state -- a screen really
		// can be showing more art than the budget allows -- and it must not be silent, because
		// the alternative reading is "the budget does not work". Logged once per frame it
		// happens would be a flood, so this rides the same gate as the eviction itself: it can
		// only be reached while over budget, which is already the exceptional case.
		UE_LOG(LogVaCuus, Verbose,
			TEXT("View %u: over the %d MiB texture budget (%.2f MiB %s) but nothing has been undrawn long enough"),
			ViewId, BudgetMB, TrackedMB, Unit);
		return;
	}

	for (const FString& Source : Evictable)
	{
		Rml::ReleaseTexture(Rml::String(TCHAR_TO_UTF8(*Source)), Recorder.Get());
	}

	UE_LOG(LogVaCuus, Display,
		TEXT("View %u: texture budget %d MiB exceeded at %.2f MiB %s — evicted %d undrawn texture(s)"),
		ViewId, BudgetMB, TrackedMB, Unit, Evictable.Num());
}

static TAutoConsoleVariable<int32> CVarVaCuusStaticSleep(
	TEXT("vacuus.StaticSleep"),
	0,
	TEXT("1 skips Update, snapshots and recording after two unchanged frames of a static document. ")
	TEXT("0 (default) records each tick. Disable when waiting for a specific recorded frame count."));

void FVaCuusRmlDocumentHost::RecordAndPublishFrame()
{
	check(FVaCuusUIThread::IsInUIThread());
	check(HasView());

	// Apply the rate after the command, model, script and decode drains. Loading,
	// resizing and clearing a document must still publish even on a paused panel.
	if (PanelBudget)
	{
		if (!PanelBudget->IsDue(FPlatformTime::Seconds(), bPanelNeedsFrame || bOwesClearingFrame))
		{
			return;
		}
		bPanelNeedsFrame = false;
	}

	// Context.cpp:178-186 resets the delay on Update. Any finite request, including
	// the animation tick in Element.cpp:153-156, keeps the full frame cadence.
	// An active texture budget also needs the recorder's frame clock to advance.
	const bool bAccessibility = Status.IsValid() && Status->bAccessibilityRequested.load(std::memory_order_relaxed);
	if (bWasAccessibilityRequested != bAccessibility)
	{
		bWasAccessibilityRequested = bAccessibility;
		RequestFrame();
	}
	const bool bAllowSleep = CVarVaCuusStaticSleep.GetValueOnAnyThread() != 0;
	if (bAllowSleep && QuietFrames >= 2 && Document && !bOwesClearingFrame &&
		Context->GetNextUpdateDelay() == std::numeric_limits<double>::infinity() &&
		CVarVaCuusTextureBudgetMB.GetValueOnAnyThread() <= 0 && Recorder->CanSleep())
	{
		const IVaCuusScriptHost* ScriptHost = FVaCuusUIThread::GetActiveScriptHost();
		if (!ScriptHost || !ScriptHost->RequiresDocumentUpdate(ViewId))
		{
			if (Status.IsValid())
			{
				Status->FramesSlept.fetch_add(1, std::memory_order_release);
			}
			return;
		}
	}

	if (!bLoggedFirstFrame)
	{
		// Standing evidence for the M2 threading contract: if RmlUi ever crept back
		// onto the game thread, this line (and the checks above) would say so.
		bLoggedFirstFrame = true;
		UE_LOG(LogVaCuus, Log,
			TEXT("View %u recorded its first UI frame on thread %u (game thread is %u; IsInGameThread=%s)"),
			ViewId, FPlatformTLS::GetCurrentThreadId(), GGameThreadId,
			IsInGameThread() ? TEXT("true") : TEXT("false"));
	}

	// ONE SHOT, CLEARED HERE RATHER THAN ON THE CLOSE PATH, because ANY frame discharges the
	// debt and only this function knows one ran. Two cases, both correct by the same rule:
	//
	//  - nothing was loaded in between, so this frame records an empty context: the publish
	//    clears the render target, which is the debt;
	//  - a load landed first (AdoptDocument() calls CloseDocument() before adopting), so this
	//    frame records the NEW document and overwrites the render target with it. The old
	//    pixels are gone either way, and clearing first would only add a one-frame blank
	//    between two documents.
	bOwesClearingFrame = false;

	// BEFORE BeginFrame, deliberately -- see SweepTextureBudget.
	SweepTextureBudget();

	Recorder->BeginFrame(ViewSize);

	{
		VACUUS_PERF_SCOPE(Update);
		Context->Update();
	}

	// Between Update() and Render(), and deliberately so: Update() is what leaves
	// every element's absolute offset and box clean, which is the whole reason the
	// walk is a field read per element rather than a layout pass.
	//
	// UNCONDITIONAL, AND BEFORE THE GATE: this publishes on EVERY recorded frame, including
	// the ones whose command buffer is withheld. That is not an oversight and it must not be
	// "optimised" to match the publish, because the DOM can change hit geometry with NO pixel
	// change at all -- `pointer-events` toggled, `disabled` removed from a button whose
	// styling does not move, an invisible overlay activated. Every one of those produces a
	// byte-identical command list, so the gate withholds the frame; gating the snapshot on
	// the same decision would freeze hit-testing on exactly the changes that only affect
	// hit-testing, and clicks would land in the wrong place with nothing to show why.
	//
	// It costs a DFS over the visible tree per frame either way, which is what the Verbose
	// timing line in PublishInteractiveSnapshot() is there to keep honest.
	//
	// PRE-EXISTING SKEW, unchanged by Task 12 and noted so nobody blames it: on a frame that
	// DOES publish, the snapshot reaches the game thread through a triple buffer while the
	// command buffer travels via ENQUEUE_RENDER_COMMAND, so the game thread can hit-test the
	// new geometry a frame before the matching pixels land. The gate neither creates nor
	// widens that; it is the cost of the two channels being independent.
	//
	// REVEAL-FRAME SKEW, since RmlUi Patch #7 (Source/ThirdParty/RmlUi/VENDORED_TAG.txt): an element
	// shown or created inside a transformed ancestor gets its transform_state in THIS frame's Render(),
	// below, after this walk has already read it as null (VaCuusInteractiveSnapshot.cpp:547 gates the
	// projected path on it). So on the reveal frame the snapshot hit-tests the element's untransformed
	// rect and converges one frame later -- the same one-frame lag every transform property change has
	// (OnPropertyChange dirties, Element.cpp:1962-1963; Render computes). Before the patch the element
	// stayed untransformed forever, on both channels.
	PublishInteractiveSnapshot();

	// The hash the idle gate compares is computed inside EndFrameAndPublish(), so its
	// cost is deliberately inside the Record scope: it is part of what recording a
	// frame costs now, and hiding it outside the scope it pays for would make the
	// perf log lie about the trade.
	TUniquePtr<FVaCuusCommandBuffer> Buffer;
	int32 NumCommands = 0;
	int32 NumDrawCalls = 0;
	{
		VACUUS_PERF_SCOPE(Record);
		Context->Render();
		Buffer = Recorder->EndFrameAndPublish();

		// INSIDE the Record scope, the same rule the idle gate's hash follows two lines
		// above: this walk is part of what recording a frame costs now, and hiding it
		// outside the scope it is paid in would make the perf log lie about the trade.
		// It runs only on a PUBLISHED frame (Buffer is null otherwise), i.e. never on the
		// ~13,000-to-1 idle path, and it is one pass over an array the line above just
		// finished building -- see FVaCuusViewStatus::LastPublishedCommands for why the
		// count is taken here and not from the replayer that also counts it.
		if (Buffer.IsValid())
		{
			NumCommands = Buffer->Commands.Num();
			for (const FVaCuusCommand& Command : Buffer->Commands)
			{
				if (Command.Type == EVaCuusCommandType::DrawGeometry || Command.Type == EVaCuusCommandType::DrawShader)
				{
					++NumDrawCalls;
				}
			}
		}
	}

	// Null == the idle gate withheld this frame because it draws what the render
	// thread already has (FVaCuusRecordingRenderInterface::EndFrameAndPublish). The
	// right response is to enqueue NOTHING: the Slate element re-composites its
	// persistent render target every frame regardless of whether a buffer arrived
	// (VaCuusSlateElement.cpp:148-231 -- the composite sits outside the
	// PendingBuffers branch), and the world sink's copy destination keeps its last
	// copy the same way -- which is the whole idle model.
	const bool bPublished = Buffer.IsValid();
	if (bPublished)
	{
		// Straight from the UI thread to the render thread: FRenderThreadCommandPipe
		// has no game-thread requirement, and the sink is a thread-safe shared ptr
		// captured by value, so it outlives the enqueue no matter what the game thread
		// is doing with its own reference.
		ENQUEUE_RENDER_COMMAND(VaCuusPublishUIFrame)(
			[LocalSink = Sink, Buf = MoveTemp(Buffer)](FRHICommandListImmediate& RHICmdList) mutable
			{
				LocalSink->SetPendingBuffer_RenderThread(RHICmdList, MoveTemp(Buf));
			});
	}

	// Both outcomes are counted, so the perf log can show how much of the window was
	// idle next to the Replay samples that stopped happening.
	FVaCuusPerfLog::AddUIFrame(bPublished);

	// THE SECOND-CHEAPEST DIAGNOSTIC for a gate whose failure mode is a silently frozen UI,
	// after the vacuus.IdleGate kill switch itself. Per TRANSITION, never per frame: a static
	// HUD records ~13,000 frames per minute and publishes one, so a per-frame line would bury
	// the log and a per-frame Verbose check would still cost a string format. Two lines per
	// idle period is enough to answer "is this view wedged or just idle" from
	// -LogCmds="LogVaCuus Verbose" instead of from a rebuild.
	//
	// The view id is in the line because the process-wide perf log cannot tell two views
	// apart, and the counters are there because "went idle and never came back" versus "went
	// idle at frame 12 of 13,000" are different bugs.
	const bool bNowIdle = !bPublished;
	if (!bAllowSleep || bPublished || Context->GetNextUpdateDelay() != std::numeric_limits<double>::infinity())
	{
		QuietFrames = 0;
	}
	else if (QuietFrames < 2)
	{
		++QuietFrames;
	}
	if (bNowIdle != bIdle)
	{
		bIdle = bNowIdle;
		UE_LOG(LogVaCuus, Verbose, TEXT("View %u UI frames went %s (published=%llu withheld=%llu)"),
			ViewId, bIdle ? TEXT("IDLE, publishes withheld from here") : TEXT("ACTIVE, publishing again"),
			Recorder->GetNumFramesPublished(), Recorder->GetNumFramesSkipped());
	}

	if (Status.IsValid())
	{
		// Two counters, and the game thread needs both: RECORDED is what a headless wait
		// thresholds on (see FVaCuusViewStatus), PUBLISHED is the only per-view readout of
		// whether the gate is firing. Their difference is this view's idle signal.
		Status->FramesRecorded.fetch_add(1, std::memory_order_release);
		if (bPublished)
		{
			Status->FramesPublished.fetch_add(1, std::memory_order_release);

			// Only on a publish, so the pair keeps describing the picture the render
			// target is actually showing rather than being zeroed by every withheld frame.
			Status->LastPublishedCommands.store(NumCommands, std::memory_order_release);
			Status->LastPublishedDrawCalls.store(NumDrawCalls, std::memory_order_release);
		}
	}
}

void FVaCuusRmlDocumentHost::PublishInteractiveSnapshot()
{
	check(FVaCuusUIThread::IsInUIThread());

	if (!Status.IsValid() || Context == nullptr)
	{
		return;
	}

	// Built straight into the triple buffer's write slot: the three buffers keep
	// their rect-array capacity between publishes, so a steady-state UI frame does
	// not allocate.
	FVaCuusInteractiveSnapshot& Snapshot = Status->GetSnapshotWriteBuffer();

	const double StartSeconds = FPlatformTime::Seconds();
	const FVaCuusSnapshotBuildStats Stats =
		BuildVaCuusInteractiveSnapshot(*Context, ViewSize, ++SnapshotGeneration, Snapshot, bWasAccessibilityRequested);
	const double ElapsedMs = (FPlatformTime::Seconds() - StartSeconds) * 1000.0;

	// The cursor RmlUi asked for during the Update() that just ran. Sampled HERE, one
	// call after our own Update() and before any other view's, because the latch is
	// process-wide while `cursor` is per context -- a serial that moved in this window
	// belongs to this view. Set after the build, which resets the whole snapshot.
	uint64 CursorSerial = 0;
	const EMouseCursor::Type PushedCursor = GetVaCuusLatchedMouseCursor(CursorSerial);
	if (CursorSerial != LatchedCursorSerial)
	{
		LatchedCursorSerial = CursorSerial;
		LatchedCursor = PushedCursor;
	}
	Snapshot.Cursor = LatchedCursor;

	// Copied out BEFORE the publish: the swap hands this buffer to the game thread,
	// and reading it afterwards means reading a buffer somebody else now owns.
	const int32 NumRects = Snapshot.InteractiveRects.Num();
	const bool bWantsKeyboardFocus = Snapshot.bWantsKeyboardFocus;

	Status->PublishSnapshot();

	// First frame, then every ~10 s at 60 Hz. Verbose because on a healthy view this
	// says nothing new; it is here so the DFS cost and the rect count are measurable
	// on a real document without attaching a profiler
	// (-LogCmds="LogVaCuus Verbose").
	if (++NumSnapshotsPublished % VaCuusRmlDocumentHost::GSnapshotLogInterval == 1)
	{
		UE_LOG(LogVaCuus, Verbose,
			TEXT("View %u snapshot %llu: %d interactive rect(s) from %d element(s) in %d document(s), %.4f ms (%dx%d, keyboard focus %s, cursor %d)"),
			ViewId, SnapshotGeneration, NumRects, Stats.NumElementsVisited,
			Stats.NumDocuments, ElapsedMs, ViewSize.X, ViewSize.Y,
			bWantsKeyboardFocus ? TEXT("yes") : TEXT("no"), int32(LatchedCursor));
	}
}

void FVaCuusRmlDocumentHost::PublishEmptyInteractiveSnapshot()
{
	check(FVaCuusUIThread::IsInUIThread());

	if (!Status.IsValid())
	{
		return;
	}

	// The generation still advances: an empty snapshot is a real publish that the
	// game thread must notice, not an absence of one.
	FVaCuusInteractiveSnapshot& Snapshot = Status->GetSnapshotWriteBuffer();
	Snapshot.Reset();
	Snapshot.Generation = ++SnapshotGeneration;
	Snapshot.ViewSize = ViewSize;
	Status->PublishSnapshot();
}
