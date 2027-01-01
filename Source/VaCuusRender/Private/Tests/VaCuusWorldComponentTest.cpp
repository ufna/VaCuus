// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"

#include "VaCuus.h"
#include "VaCuusBasecamp.h"
#include "VaCuusBasecampHero.h"
#include "VaCuusCommandBuffer.h"
#include "VaCuusDefines.h"
#include "VaCuusPanelScheduler.h"
#include "VaCuusScenePreviewComponent.h"
#include "VaCuusSubsystem.h"
#include "VaCuusStyleSet.h"
#include "VaCuusTextureRegistry.h"
#include "VaCuusUIThread.h"
#include "VaCuusVaultPreview.h"
#include "VaCuusView.h"
#include "VaCuusWorldComponent.h"
#include "VaCuusWorldSink.h"
#include "VaCuusWorldSubsystem.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/SkeletalMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#include "StaticMeshCompiler.h"
#endif
#if __has_include("FXSystemComponent.h")
#include "FXSystemComponent.h"
#else
#include "Particles/ParticleSystemComponent.h"
#endif
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProcess.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "Misc/EngineVersionComparison.h"
#include "Misc/ScopeExit.h"
#include "PhysicsEngine/BodySetup.h"
#include "RHI.h"
#include "RHIGPUReadback.h"
#include "RenderingThread.h"
#include "TextureResource.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace VaCuusWorldComponentTest
{
/** One UI frame at a time; the wake event coalesces, so N triggers are not N frames. */
static bool RunFrames(FVaCuusUIThread& UIThread, int32 NumFrames)
{
	for (int32 Index = 0; Index < NumFrames; ++Index)
	{
		const uint64 Before = UIThread.GetFrameCount();
		UIThread.Trigger();
		if (!UIThread.WaitForFrameCount(Before + 1, 5.0))
		{
			return false;
		}
	}
	return true;
}

/**
 * A textless document (no font dependency in a headless suite) with one colored div.
 * The explicit display:block on BOTH elements is load-bearing, not style: RmlUi has
 * no default display for arbitrary tags, so without it nothing lays out, nothing
 * records, and every frame hashes empty-equal -- the idle gate then withholds the
 * very publishes these tests count (observed: the first version of this document
 * omitted display and the heal-probe publish never came). The proven shape copied
 * here is VaCuusCloseDocumentTest.cpp:52-55's "geometry to lose" document.
 */
static const TCHAR* GTinyDocument =
	TEXT("<rml><head><style>body{display:block;width:100%;height:100%;}")
	TEXT("div{display:block;position:absolute;left:4px;top:4px;width:40px;height:16px;background-color:#d04030;}")
	TEXT("</style></head><body><div/></body></rml>");

/**
 * The shared scaffold: a standalone game instance (real EWorldType::Game world, so
 * IsGameWorld() and both subsystems are the production ones -- the
 * VaCuus.UMG.Widget precedent, argued at length there) plus the UI thread.
 */
struct FWorldFixture
{
	TStrongObjectPtr<UGameInstance> GameInstance;

	UWorld* GetWorld() const { return GameInstance ? GameInstance->GetWorld() : nullptr; }

	bool Init(FAutomationTestBase& Test)
	{
		GameInstance = TStrongObjectPtr<UGameInstance>(NewObject<UGameInstance>(GEngine));
		GameInstance->InitializeStandalone();
		return Test.TestNotNull(TEXT("The standalone game instance has a world"), GetWorld());
	}

	~FWorldFixture()
	{
		if (GameInstance)
		{
			UWorld* World = GameInstance->GetWorld();
			GameInstance->Shutdown();
			if (World)
			{
				GEngine->DestroyWorldContext(World);
				World->DestroyWorld(/*bInformEngineOfWorld=*/false);
			}
		}
	}
};

/** Every test's entry gate; returns false with the skip already logged. */
static bool SuiteViable(FAutomationTestBase& Test)
{
	if (!FPlatformProcess::SupportsMultithreading())
	{
		Test.AddInfo(TEXT("Skipped: no multithreading support, so there is no worker thread to drive"));
		return false;
	}
	if (!FSlateApplication::IsInitialized())
	{
		Test.AddInfo(TEXT("Skipped: no FSlateApplication, so a game instance cannot be initialized"));
		return false;
	}
	return GEngine != nullptr;
}
}	 // namespace VaCuusWorldComponentTest

/**
 * The component's whole lifecycle in a minimal real game world: the zero-size named
 * refusal (spec 2(h)), view creation with DrawSize up front, the render target's
 * non-sRGB contract, the MID's texture binding, copy-on-publish, the WS-COPY-COST
 * idle half (~0 copies while the idle gate withholds), and teardown leaving nothing
 * behind. This is the headless stand-in for a PIE smoke: the world is a real
 * EWorldType::Game world and the registration path is the production one; what it
 * cannot exercise is a player, a camera or a scene draw -- Task 7's PIE input test
 * covers that end.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusWorldComponentLifecycleTest, "VaCuus.World.ComponentLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusWorldComponentLifecycleTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusWorldComponentTest;
	if (!SuiteViable(*this))
	{
		return true;
	}

	FVaCuusModule& Module = FVaCuusModule::Get();
	FVaCuusUIThread* UIThread = Module.GetOrStartUIThread();
	if (!TestNotNull(TEXT("UI thread"), UIThread))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		Module.StopUIThread();
	};

	FWorldFixture Fixture;
	if (!Fixture.Init(*this))
	{
		return false;
	}
	UWorld* World = Fixture.GetWorld();

	AActor* Actor = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Host actor"), Actor))
	{
		return false;
	}

	// 1. THE NAMED REFUSAL: degenerate DrawSize registers the component but creates
	// no view and says so exactly once, as an Error.
	{
		UVaCuusWorldComponent* Refused = NewObject<UVaCuusWorldComponent>(Actor);
		Refused->DrawSize = FIntPoint(0, 0);
		Refused->bAutoLoadDocument = false;
		AddExpectedError(TEXT("refused: degenerate DrawSize"), EAutomationExpectedErrorFlags::Contains, 1);
		Refused->RegisterComponentWithWorld(World);

		TestNull(TEXT("A refused panel has no view"), Refused->GetView());
		TestFalse(TEXT("...and no sink"), Refused->GetWorldSink().IsValid());
		if (UVaCuusWorldSubsystem* WorldSubsystem = World->GetSubsystem<UVaCuusWorldSubsystem>())
		{
			TestEqual(TEXT("...and did not join the input roster"), WorldSubsystem->GetWorldComponents().Num(), 0);
		}
		Refused->UnregisterComponent();
		Refused->DestroyComponent();
	}

	// 2. A valid panel: view up at DrawSize with no first-tick dance, RT and MID
	// wired, roster joined.
	UVaCuusWorldComponent* Component = NewObject<UVaCuusWorldComponent>(Actor);
	Component->DrawSize = FIntPoint(128, 64);
	Component->bAutoLoadDocument = false;
	Component->RegisterComponentWithWorld(World);

	UVaCuusView* View = Component->GetView();
	if (!TestNotNull(TEXT("Registering in a game world created a view"), View))
	{
		return false;
	}
	TestTrue(TEXT("The view handle is valid"), View->IsViewValid());
	TestFalse(TEXT("Material path is the default"), Component->bAfterTonemap);
	const auto OriginalSink = Component->GetWorldSink();
	Component->SetAfterTonemap(true);
	TestTrue(TEXT("Late composition can be enabled on an existing view"), Component->bAfterTonemap);
	TestTrue(TEXT("Changing the stage keeps the view and sink"), View == Component->GetView() &&
		OriginalSink == Component->GetWorldSink());
	Component->SetAfterTonemap(false);
	TestFalse(TEXT("The material route can be restored"), Component->bAfterTonemap);
	if (!TestTrue(TEXT("UI frames ran"), RunFrames(*UIThread, 2)))
	{
		return false;
	}
	TestEqual(TEXT("The UI thread has exactly one view"), UIThread->GetNumViews(), 1);

	UTextureRenderTarget2D* RenderTarget = Component->GetRenderTarget();
	if (TestNotNull(TEXT("The render target exists at registration"), RenderTarget))
	{
		TestEqual(TEXT("...at DrawSize"), FIntPoint(RenderTarget->SizeX, RenderTarget->SizeY), FIntPoint(128, 64));
		// The non-sRGB half of the copy contract: the pixels are display-encoded
		// already (replay RT, no TexCreate_SRGB) and the gamma decision belongs to
		// the preset's graph, not the sampler (WS-GAMMA).
		TestFalse(TEXT("...and NOT sRGB-tagged"), RenderTarget->IsSRGB());
	}

	UMaterialInstanceDynamic* Mid = Component->GetMaterialInstance();
	if (TestNotNull(TEXT("The MID over the preset exists"), Mid))
	{
		TestEqual(TEXT("The MID's VaCuusUI parameter is the render target"),
			Cast<UTexture>(Mid->K2_GetTextureParameterValue(TEXT("VaCuusUI"))), Cast<UTexture>(RenderTarget));
	}

	if (UVaCuusWorldSubsystem* WorldSubsystem = World->GetSubsystem<UVaCuusWorldSubsystem>())
	{
		TestEqual(TEXT("The panel joined the world roster (Task 7's seam)"), WorldSubsystem->GetWorldComponents().Num(), 1);
	}

	// 3. Copy-on-publish: a loaded document publishes, the sink replays on arrival
	// and copies once per published frame.
	TSharedPtr<FVaCuusWorldSink> Sink = Component->GetWorldSink();
	if (!TestTrue(TEXT("The sink exists"), Sink.IsValid()))
	{
		return false;
	}

	View->LoadDocumentFromMemory(GTinyDocument);
	if (!TestTrue(TEXT("UI frames ran for the load"), RunFrames(*UIThread, 3)))
	{
		return false;
	}
	FlushRenderingCommands();

	const uint64 ArrivalsAfterLoad = Sink->GetNumArrivals();
	const uint64 CopiesAfterLoad = Sink->GetNumCopies();
	TestTrue(TEXT("Published buffers reached the world sink"), ArrivalsAfterLoad >= 1);

	// The copy needs the render target's RHI TEXTURE, and under the suite's -nullrhi
	// there is none to need: UTexture::UpdateResource creates no resource at all when
	// the app can never render (Texture.cpp:336-339), so the slot update delivered
	// null and the sink parked. That is the production dedicated-server behavior, not
	// a gap in the sink -- the texture-level copy/skip/heal discipline is asserted in
	// VaCuus.World.SinkDiscipline on raw RHI textures (null-RHI-viable), and THESE
	// assertions run whenever the suite runs on a real RHI.
	const bool bTextureResourcesExist = FApp::CanEverRender();
	if (bTextureResourcesExist)
	{
		TestTrue(TEXT("Each publish copied into the render target (extents match)"), CopiesAfterLoad >= 1);
		TestEqual(TEXT("No extent skips on a static size"), int64(Sink->GetNumExtentSkips()), int64(0));
	}
	else
	{
		TestEqual(TEXT("Without texture resources (null RHI) the sink parks: no copies"),
			int64(CopiesAfterLoad), int64(0));
		AddInfo(TEXT("Copy-on-publish assertions deferred to a real-RHI run (FApp::CanEverRender() is false)"));
	}

	// 4. THE IDLE HALF OF WS-COPY-COST, asserted exactly: a static document's frames
	// are withheld by the idle gate, so NOTHING arrives and NOTHING is copied --
	// not "few", zero. The arrival count is the RHI-independent half; the copy count
	// rides it one-to-one on a real RHI (step 3).
	if (!TestTrue(TEXT("Idle UI frames ran"), RunFrames(*UIThread, 20)))
	{
		return false;
	}
	FlushRenderingCommands();
	TestEqual(TEXT("An idle panel arrives no buffers"), int64(Sink->GetNumArrivals()), int64(ArrivalsAfterLoad));
	TestEqual(TEXT("...and costs zero copies"), int64(Sink->GetNumCopies()), int64(CopiesAfterLoad));

	// 5. Runtime SetDrawSize shares the named refusal; the size stays put.
	AddExpectedError(TEXT("refused SetDrawSize"), EAutomationExpectedErrorFlags::Contains, 1);
	Component->SetDrawSize(FIntPoint(0, 64));
	TestEqual(TEXT("A refused SetDrawSize changes nothing"), Component->GetCurrentDrawSize(), FIntPoint(128, 64));

	// 6. Teardown mirrors RetireView: no view survives the component.
	Component->UnregisterComponent();
	TestNull(TEXT("Unregistering forgets the view"), Component->GetView());
	if (TestTrue(TEXT("UI frames ran after the unregister"), RunFrames(*UIThread, 2)))
	{
		TestEqual(TEXT("The UI thread has no views left"), UIThread->GetNumViews(), 0);
	}
	if (UVaCuusWorldSubsystem* WorldSubsystem = World->GetSubsystem<UVaCuusWorldSubsystem>())
	{
		TestEqual(TEXT("The roster is empty again"), WorldSubsystem->GetWorldComponents().Num(), 0);
	}
	FlushRenderingCommands();

	return true;
}

/**
 * Spec 2(g)'s destination-slot discipline, driven deterministically on a bare sink
 * (no component, no view -- the render commands ARE the contract):
 *
 *   dest(64) -> publish(64)  : copy          -- the normal path
 *   publish(48)              : extent SKIP   -- the UI half of a resize landed first
 *   dest(48)                 : copy          -- the slot update REPAINTS from the
 *                                              persistent OutputRT; without this, an
 *                                              idle view's fresh destination would
 *                                              stay blank forever (the idle gate
 *                                              sends no more publishes)
 *   publish(48)              : copy          -- self-healed steady state
 *
 * Totals: 3 arrivals, 3 copies, 1 skip. Every mutation is a single render command
 * stream, so the interleaving is exact, not raced.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusWorldSinkDisciplineTest, "VaCuus.World.SinkDiscipline",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusWorldSinkDisciplineTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusWorldComponentTest;
	if (!SuiteViable(*this))
	{
		return true;
	}

	const TSharedRef<FVaCuusWorldSink> Sink = MakeShared<FVaCuusWorldSink>();

	ENQUEUE_RENDER_COMMAND(VaCuusWorldSinkDiscipline)(
		[Sink](FRHICommandListImmediate& RHICmdList)
		{
			const auto MakeDest = [&RHICmdList](FIntPoint Size)
			{
				const FRHITextureCreateDesc Desc =
					FRHITextureCreateDesc::Create2D(TEXT("VaCuusWorldSinkTestDest"), Size, PF_B8G8R8A8)
						.SetFlags(ETextureCreateFlags::RenderTargetable | ETextureCreateFlags::ShaderResource)
						.SetInitialState(ERHIAccess::SRVMask);
				return RHICmdList.CreateTexture(Desc);
			};
			const auto MakeBuffer = [](uint64 Generation, FIntPoint Size)
			{
				TUniquePtr<FVaCuusCommandBuffer> Buffer = MakeUnique<FVaCuusCommandBuffer>();
				Buffer->Generation = Generation;
				Buffer->ViewSize = Size;
				return Buffer;
			};

			// Destination before any replay: harmless no-copy (no OutputRT yet).
			Sink->SetDestination_RenderThread(RHICmdList, MakeDest(FIntPoint(64, 64)));

			Sink->SetPendingBuffer_RenderThread(RHICmdList, MakeBuffer(1, FIntPoint(64, 64)));
			Sink->SetPendingBuffer_RenderThread(RHICmdList, MakeBuffer(2, FIntPoint(48, 48)));
			Sink->SetDestination_RenderThread(RHICmdList, MakeDest(FIntPoint(48, 48)));
			Sink->SetPendingBuffer_RenderThread(RHICmdList, MakeBuffer(3, FIntPoint(48, 48)));

			Sink->ReleaseResources_RenderThread();
		});
	FlushRenderingCommands();

	TestEqual(TEXT("Three buffers arrived"), int64(Sink->GetNumArrivals()), int64(3));
	TestEqual(TEXT("Three copies: publish(64), the dest(48) slot-update repaint, publish(48)"),
		int64(Sink->GetNumCopies()), int64(3));
	TestEqual(TEXT("One extent skip: publish(48) against the 64x64 destination"),
		int64(Sink->GetNumExtentSkips()), int64(1));

	return true;
}

/**
 * Bead VaCuus-9b3: the world sink starts the ASYNC upload too, and it does it from its
 * own entry point rather than from a caller that remembered to.
 *
 * WHAT THIS TEST CAN AND CANNOT SEE, said plainly because the split is deliberate. The
 * async path's pixels and its RHI-thread ordering are already gated byte-for-byte by
 * VaCuus.Render.Upload.AsyncPayload, which drives the SAME FVaCuusReplayRenderer both
 * sinks own -- re-reading them here would test the replayer twice and the sink zero
 * times. What was untested until this bead is the sink's own decision, and its only
 * observable is the route counters (both routes leave the same pixels in the same map,
 * which is why FVaCuusReplayRenderer::GetNumAsyncTextureUploads exists at all): one
 * buffer, two payloads, one on each side of the shipped threshold, arriving through
 * SetPendingBuffer_RenderThread must split 1 async / 1 sync.
 *
 * A bare sink, no component and no view -- the render command IS the contract, exactly
 * as VaCuus.World.SinkDiscipline argues.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusWorldAsyncUploadTest, "VaCuus.World.AsyncUpload",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusWorldAsyncUploadTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusWorldComponentTest;
	if (!SuiteViable(*this))
	{
		return true;
	}

	IConsoleVariable* ThresholdVar = IConsoleManager::Get().FindConsoleVariable(TEXT("vacuus.AsyncTextureUploadBytes"));
	if (!TestNotNull(TEXT("vacuus.AsyncTextureUploadBytes exists"), ThresholdVar))
	{
		return false;
	}
	const int32 SavedThreshold = ThresholdVar->GetInt();
	ON_SCOPE_EXIT
	{
		ThresholdVar->Set(SavedThreshold, ECVF_SetByCode);
	};

	// The SHIPPED default, and payload sizes chosen against it rather than against a
	// threshold invented for the test: 1024x1024 RGBA is exactly 4 MB (so it is at the
	// bound, which the >= comparison sends async), 8x8 is 256 bytes.
	ThresholdVar->Set(4 * 1024 * 1024, ECVF_SetByCode);
	const FVaCuusTextureHandle BigHandle = 21;
	const FVaCuusTextureHandle SmallHandle = 22;

	TUniquePtr<FVaCuusCommandBuffer> Buffer = MakeUnique<FVaCuusCommandBuffer>();
	Buffer->Generation = 1;
	Buffer->ViewSize = FIntPoint(64, 64);
	FVaCuusTextureData& Big = Buffer->NewTextures.Add(BigHandle);
	Big.Size = FIntPoint(1024, 1024);
	Big.RGBA.SetNumZeroed(int64(Big.Size.X) * int64(Big.Size.Y) * 4);
	FVaCuusTextureData& Small = Buffer->NewTextures.Add(SmallHandle);
	Small.Size = FIntPoint(8, 8);
	Small.RGBA.SetNumZeroed(int64(Small.Size.X) * int64(Small.Size.Y) * 4);

	const TSharedRef<FVaCuusWorldSink> Sink = MakeShared<FVaCuusWorldSink>();
	ENQUEUE_RENDER_COMMAND(VaCuusWorldAsyncUpload)(
		[Sink, &Buffer](FRHICommandListImmediate& RHICmdList)
		{
			Sink->SetPendingBuffer_RenderThread(RHICmdList, MoveTemp(Buffer));
			Sink->ReleaseResources_RenderThread();
		});
	FlushRenderingCommands();

	TestEqual(TEXT("The buffer arrived"), int64(Sink->GetNumArrivals()), int64(1));
	TestEqual(TEXT("The 4 MB payload took the async path"),
		int64(Sink->GetReplayerForTest().GetNumAsyncTextureUploads()), int64(1));
	TestEqual(TEXT("The 256-byte payload took the inline path"),
		int64(Sink->GetReplayerForTest().GetNumSyncTextureUploads()), int64(1));

	return true;
}

/**
 * The resize race on the real pipeline: rapid DrawSize churn while the view keeps
 * publishing. Every interleaving of the three streams (UI-thread publishes,
 * game-thread RT re-inits, game-thread slot-update enqueues) must land on the
 * extent guard rather than a stale-pointer copy -- no crash, and after the churn
 * settles the first matching publish heals the panel (copies grow again at the
 * final size). Skip counts are reported, not asserted: how many publishes lose the
 * race is timing, the invariant is that losing it is always a SKIP.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusWorldResizeRaceTest, "VaCuus.World.ResizeRace",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusWorldResizeRaceTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusWorldComponentTest;
	if (!SuiteViable(*this))
	{
		return true;
	}

	FVaCuusModule& Module = FVaCuusModule::Get();
	FVaCuusUIThread* UIThread = Module.GetOrStartUIThread();
	if (!TestNotNull(TEXT("UI thread"), UIThread))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		Module.StopUIThread();
	};

	FWorldFixture Fixture;
	if (!Fixture.Init(*this))
	{
		return false;
	}
	UWorld* World = Fixture.GetWorld();

	AActor* Actor = World->SpawnActor<AActor>();
	UVaCuusWorldComponent* Component = NewObject<UVaCuusWorldComponent>(Actor);
	Component->DrawSize = FIntPoint(96, 64);
	Component->bAutoLoadDocument = false;
	Component->RegisterComponentWithWorld(World);

	UVaCuusView* View = Component->GetView();
	TSharedPtr<FVaCuusWorldSink> Sink = Component->GetWorldSink();
	if (!TestNotNull(TEXT("View"), View) || !TestTrue(TEXT("Sink"), Sink.IsValid()))
	{
		return false;
	}

	// Copy counters need texture resources; under -nullrhi UTextures have none
	// (Texture.cpp:336-339 -- the lifecycle test's step 3 argues this in full), so
	// there the race still proves "no crash, arrivals flow, sizes settle" while the
	// guard/heal counters light up on a real-RHI run.
	const bool bTextureResourcesExist = FApp::CanEverRender();

	View->LoadDocumentFromMemory(GTinyDocument);
	if (!TestTrue(TEXT("UI frames ran for the load"), RunFrames(*UIThread, 3)))
	{
		return false;
	}
	FlushRenderingCommands();
	TestTrue(TEXT("The panel published before the churn"), Sink->GetNumArrivals() >= 1);
	if (bTextureResourcesExist)
	{
		TestTrue(TEXT("...and copied before the churn"), Sink->GetNumCopies() >= 1);
	}

	// The churn: each step re-inits the RT and enqueues its slot update on THIS
	// thread while the UI thread relayouts and publishes on its own clock. One UI
	// frame per step keeps publishes flowing mid-churn instead of after it.
	const FIntPoint Sizes[] = {{128, 64}, {96, 96}, {160, 120}, {120, 80}, {200, 100}, {160, 120}};
	for (const FIntPoint& Size : Sizes)
	{
		Component->SetDrawSize(Size);
		if (!TestTrue(TEXT("UI frame ran mid-churn"), RunFrames(*UIThread, 1)))
		{
			return false;
		}
	}

	// Settle: drain the queued resizes, then prove the pipe healed by forcing one
	// more publish at the final size (a content change -- the idle gate would
	// withhold a byte-identical frame) and watching it copy.
	if (!TestTrue(TEXT("UI frames ran to settle"), RunFrames(*UIThread, 3)))
	{
		return false;
	}
	FlushRenderingCommands();

	const uint64 CopiesSettled = Sink->GetNumCopies();
	const uint64 SkipsSettled = Sink->GetNumExtentSkips();
	AddInfo(FString::Printf(TEXT("Churn totals: %llu arrival(s), %llu copie(s), %llu extent skip(s)"),
		Sink->GetNumArrivals(), CopiesSettled, SkipsSettled));

	const uint64 ArrivalsSettled = Sink->GetNumArrivals();
	View->LoadDocumentFromMemory(
		TEXT("<rml><head><style>body{display:block;width:100%;height:100%;}")
		TEXT("div{display:block;position:absolute;left:8px;top:8px;width:60px;height:24px;background-color:#3040d0;}")
		TEXT("</style></head><body><div/></body></rml>"));
	if (!TestTrue(TEXT("UI frames ran for the heal probe"), RunFrames(*UIThread, 3)))
	{
		return false;
	}
	FlushRenderingCommands();

	TestTrue(TEXT("The heal probe published"), Sink->GetNumArrivals() > ArrivalsSettled);
	if (bTextureResourcesExist)
	{
		TestTrue(TEXT("After the churn settles, a publish at the final size copies again (self-healed)"),
			Sink->GetNumCopies() > CopiesSettled);
	}
	else
	{
		AddInfo(TEXT("Extent-guard/heal counters deferred to a real-RHI run (FApp::CanEverRender() is false); ")
			TEXT("the texture-level discipline is asserted in VaCuus.World.SinkDiscipline"));
	}
	TestEqual(TEXT("...into an RT at the final DrawSize"),
		FIntPoint(Component->GetRenderTarget()->SizeX, Component->GetRenderTarget()->SizeY), FIntPoint(160, 120));

	Component->UnregisterComponent();
	if (TestTrue(TEXT("UI frames ran after the unregister"), RunFrames(*UIThread, 2)))
	{
		TestEqual(TEXT("No views survive the component"), UIThread->GetNumViews(), 0);
	}
	FlushRenderingCommands();

	return true;
}

/**
 * The bGenerateMips contract at the resource level, both ways, on one component
 * (post-M6, the minification-strobe fix):
 *
 *   ON  (the default): the RT reports the full chain -- NumMips = FloorLog2(max
 *        side) + 1, computed at resource creation (TextureRenderTarget2D.cpp:96-103)
 *        -- filtered trilinearly, and every copy is followed by exactly one mip
 *        generation (the counter rides NumCopies one-to-one).
 *   OFF (SetGenerateMips(false)): exactly 1 mip, the filter back at the class
 *        default, and the generation counter FROZEN while copies keep flowing --
 *        the off path's zero-cost observable, not a comment.
 *   ON again: the slot-update repaint alone (no new publish -- the idle gate is
 *        withholding) rebuilds the chain, because a fresh >1-mip destination on an
 *        idle view would otherwise minify against garbage far mips forever.
 *
 * THE SAMPLER IS THE INVARIANT, NOT THE UPROPERTY: what the material draws with is
 * the resource's SamplerStateRHI, bound by identity into the MID's
 * uniform-expression cache at fill time (MaterialUniformExpressions.cpp:1714) and
 * re-carried there only by UpdateRenderTarget's RecacheUniformExpressions -- a
 * Filter UPROPERTY that never reached a new sampler object would pass a
 * property-level test while the GPU kept filtering with the old one. So each toggle
 * asserts the resource-level sampler IDENTITY moved. Identity is exact here, not
 * flaky: FTexture::GetOrCreateSamplerState dedupes by full initializer into an
 * immortal global cache (RenderResource.cpp:449-467), so equal filters mean the
 * SAME pointer (ON twice returns the identical object) and different filters mean
 * different pointers. On a platform whose RenderTarget LOD group already filtered
 * trilinearly the ON/OFF identity check would fail loudly -- flagging that the
 * toggle's filtering half is a no-op there -- rather than pass vacuously.
 *
 * Under -nullrhi UTextures create no resource at all (Texture.cpp:336-339, the
 * lifecycle test's step-3 argument), so there the test pins the property plumbing
 * (bAutoGenerateMips/Filter reach the RT object) and the counters' zeros; the
 * NumMips/counter-motion/sampler halves run wherever the suite has a real RHI.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusWorldMipChainTest, "VaCuus.World.MipChain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusWorldMipChainTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusWorldComponentTest;
	if (!SuiteViable(*this))
	{
		return true;
	}

	FVaCuusModule& Module = FVaCuusModule::Get();
	FVaCuusUIThread* UIThread = Module.GetOrStartUIThread();
	if (!TestNotNull(TEXT("UI thread"), UIThread))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		Module.StopUIThread();
	};

	FWorldFixture Fixture;
	if (!Fixture.Init(*this))
	{
		return false;
	}
	UWorld* World = Fixture.GetWorld();

	AActor* Actor = World->SpawnActor<AActor>();
	UVaCuusWorldComponent* Component = NewObject<UVaCuusWorldComponent>(Actor);
	TestTrue(TEXT("bGenerateMips defaults ON"), Component->bGenerateMips);
	Component->DrawSize = FIntPoint(128, 64);
	Component->bAutoLoadDocument = false;
	Component->RegisterComponentWithWorld(World);

	UVaCuusView* View = Component->GetView();
	TSharedPtr<FVaCuusWorldSink> Sink = Component->GetWorldSink();
	UTextureRenderTarget2D* RenderTarget = Component->GetRenderTarget();
	if (!TestNotNull(TEXT("View"), View) || !TestTrue(TEXT("Sink"), Sink.IsValid()) ||
		!TestNotNull(TEXT("Render target"), RenderTarget))
	{
		return false;
	}

	const bool bTextureResourcesExist = FApp::CanEverRender();
	// TextureRenderTarget2D.cpp:96-103's exact formula; 128x64 -> 8. NPOT sides are
	// fine: only the max side sets the count and the generator clamps each level to
	// max(size >> level, 1) (GenerateMips.cpp:158-160).
	const int32 ExpectedNumMips = int32(FMath::FloorLog2(128u)) + 1;

	// The bound-sampler probe (see the test comment: the sampler is the invariant).
	// Safe to read from the game thread after FlushRenderingCommands: the field is
	// written once by InitRHI and the flush orders that write before this read.
	const auto BoundSampler = [&]() -> FRHISamplerState*
	{
		FTextureRenderTargetResource* Resource = RenderTarget->GameThread_GetRenderTargetResource();
		return Resource ? Resource->SamplerStateRHI.GetReference() : nullptr;
	};

	// 1. ON at registration.
	TestTrue(TEXT("ON: the RT object asks for mips"), RenderTarget->bAutoGenerateMips);
	TestEqual(TEXT("ON: trilinear filtering, so minification blends between the mips"),
		RenderTarget->Filter, TEnumAsByte<TextureFilter>(TF_Trilinear));
	FRHISamplerState* SamplerOn = nullptr;
	if (bTextureResourcesExist)
	{
		FlushRenderingCommands();
		TestEqual(TEXT("ON: the RT resource carries the full chain"), RenderTarget->GetNumMips(), ExpectedNumMips);
		FTextureRenderTargetResource* Resource = RenderTarget->GameThread_GetRenderTargetResource();
		FRHITexture* TextureRHI = Resource ? Resource->GetRenderTargetTexture() : nullptr;
		if (TestNotNull(TEXT("ON: the RHI texture exists"), TextureRHI))
		{
			TestEqual(TEXT("ON: ...and was created with the chain"), int32(TextureRHI->GetDesc().NumMips), ExpectedNumMips);
		}
		SamplerOn = BoundSampler();
		TestNotNull(TEXT("ON: the resource carries a sampler"), SamplerOn);
	}

	// 2. Publish once; on a real RHI the generation counter must ride the copies 1:1.
	View->LoadDocumentFromMemory(GTinyDocument);
	if (!TestTrue(TEXT("UI frames ran for the load"), RunFrames(*UIThread, 3)))
	{
		return false;
	}
	FlushRenderingCommands();
	if (bTextureResourcesExist)
	{
		TestTrue(TEXT("ON: publishes copied"), Sink->GetNumCopies() >= 1);
		TestEqual(TEXT("ON: one generation per copy, no more, no fewer"),
			int64(Sink->GetNumMipGenerations()), int64(Sink->GetNumCopies()));
	}
	else
	{
		TestEqual(TEXT("Without texture resources (null RHI) the sink parks: no generations either"),
			int64(Sink->GetNumMipGenerations()), int64(0));
	}

	// 3. OFF at runtime: one mip, default filter, and the counter freezes while the
	// slot-update repaint still copies.
	const uint64 GenerationsBeforeOff = Sink->GetNumMipGenerations();
	const uint64 CopiesBeforeOff = Sink->GetNumCopies();
	Component->SetGenerateMips(false);
	FlushRenderingCommands();
	TestFalse(TEXT("OFF: the RT object no longer asks for mips"), RenderTarget->bAutoGenerateMips);
	TestEqual(TEXT("OFF: the filter is the class default again (LOD-group behavior, untouched)"),
		RenderTarget->Filter, TEnumAsByte<TextureFilter>(TF_Default));
	FRHISamplerState* SamplerOff = nullptr;
	if (bTextureResourcesExist)
	{
		TestEqual(TEXT("OFF: exactly 1 mip"), RenderTarget->GetNumMips(), 1);
		TestTrue(TEXT("OFF: the re-init's slot-update repaint copied"), Sink->GetNumCopies() > CopiesBeforeOff);
		TestEqual(TEXT("OFF: ...and generated NOTHING -- the off path's zero new cost"),
			int64(Sink->GetNumMipGenerations()), int64(GenerationsBeforeOff));
		SamplerOff = BoundSampler();
		TestTrue(TEXT("OFF: the BOUND sampler moved with the toggle (a new object -- trilinear left the initializer)"),
			SamplerOff != nullptr && SamplerOff != SamplerOn);
	}

	// 4. ON again while idle: the repaint alone rebuilds the chain.
	const uint64 GenerationsBeforeOn = Sink->GetNumMipGenerations();
	Component->SetGenerateMips(true);
	FlushRenderingCommands();
	if (bTextureResourcesExist)
	{
		TestEqual(TEXT("ON again: the chain is back"), RenderTarget->GetNumMips(), ExpectedNumMips);
		TestTrue(TEXT("ON again: the repaint generated without waiting for a publish the idle gate withholds"),
			Sink->GetNumMipGenerations() > GenerationsBeforeOn);
		// The dedup cache makes this exact: same initializer, same immortal object
		// (RenderResource.cpp:449-467) -- so "back to trilinear" is pointer equality
		// with step 1's sampler, not just "different from OFF".
		TestTrue(TEXT("ON again: the bound sampler is step 1's trilinear object, identically"),
			BoundSampler() == SamplerOn);
		AddInfo(FString::Printf(TEXT("Sampler identity: on=%p off=%p on-again=%p"),
			static_cast<void*>(SamplerOn), static_cast<void*>(SamplerOff), static_cast<void*>(BoundSampler())));
	}

	Component->UnregisterComponent();
	if (TestTrue(TEXT("UI frames ran after the unregister"), RunFrames(*UIThread, 2)))
	{
		TestEqual(TEXT("No views survive the component"), UIThread->GetNumViews(), 0);
	}
	FlushRenderingCommands();

	return true;
}

namespace VaCuusWorldMipsGPU
{
/** One mip level of the panel RT, staged through a 1-mip texture (FRHIGPUTextureReadback has no mip parameter) and read back. */
struct FMipReadback
{
	TArray<FColor> Pixels;
	FIntPoint Size = FIntPoint::ZeroValue;
	bool bRead = false;

	FColor At(int32 X, int32 Y) const { return Pixels[Y * Size.X + X]; }
};

static FMipReadback ReadMip(FRHICommandListImmediate& RHICmdList, FRHITexture* WorldRT, int32 MipIndex)
{
	FMipReadback Result;
	Result.Size = FIntPoint(FMath::Max(WorldRT->GetSizeXY().X >> MipIndex, 1), FMath::Max(WorldRT->GetSizeXY().Y >> MipIndex, 1));

	// The readback's own staging texture clones the SOURCE's desc (mip count and
	// all, RHIGPUReadback.cpp EnqueueCopy), and its copy has no mip argument -- so
	// mip N is first isolated into a 1-mip texture of mip-N extent.
	const FRHITextureCreateDesc StageDesc =
		FRHITextureCreateDesc::Create2D(TEXT("VaCuusMipStage"), Result.Size, WorldRT->GetFormat())
			.SetFlags(ETextureCreateFlags::ShaderResource)
			.SetInitialState(ERHIAccess::CopyDest);
	FTextureRHIRef Stage = RHICmdList.CreateTexture(StageDesc);

	// The panel RT sits in SRVMask between publishes (the sink's steady state).
	RHICmdList.Transition(FRHITransitionInfo(WorldRT, ERHIAccess::SRVMask, ERHIAccess::CopySrc));
	FRHICopyTextureInfo CopyInfo;
	CopyInfo.SourceMipIndex = uint32(MipIndex);
	CopyInfo.Size = FIntVector(Result.Size.X, Result.Size.Y, 1);
	RHICmdList.CopyTexture(WorldRT, Stage, CopyInfo);
	RHICmdList.Transition(FRHITransitionInfo(WorldRT, ERHIAccess::CopySrc, ERHIAccess::SRVMask));
	RHICmdList.Transition(FRHITransitionInfo(Stage, ERHIAccess::CopyDest, ERHIAccess::CopySrc));

	FRHIGPUTextureReadback Readback(TEXT("VaCuusMipReadback"));
	Readback.EnqueueCopy(RHICmdList, Stage, FIntVector::ZeroValue, 0, FIntVector(Result.Size.X, Result.Size.Y, 1));
	RHICmdList.SubmitAndBlockUntilGPUIdle();

	if (Readback.IsReady())
	{
		int32 RowPitchInPixels = 0;
		if (const void* Data = Readback.Lock(RowPitchInPixels))
		{
			// PF_B8G8R8A8 rows; FColor is the same B,G,R,A byte order.
			Result.Pixels.SetNumUninitialized(Result.Size.X * Result.Size.Y);
			for (int32 Y = 0; Y < Result.Size.Y; ++Y)
			{
				FMemory::Memcpy(Result.Pixels.GetData() + Y * Result.Size.X,
					static_cast<const FColor*>(Data) + Y * RowPitchInPixels, Result.Size.X * sizeof(FColor));
			}
			Result.bRead = true;
			Readback.Unlock();
		}
	}
	return Result;
}
}	 // namespace VaCuusWorldMipsGPU

/**
 * GPU proof that the chain is REAL -- generated pixels in mip 1, not just a mip
 * count in a desc. The tiny document's solid #d04030 div (premultiplied a=1, so
 * bytes 208/64/48/255 exactly) is published into a 128x64 mips-on panel; mip 0 and
 * mip 1 are read back and compared at three points:
 *
 *   - mip 0 div center (24,12): the copy landed -- exact bytes.
 *   - mip 1 (12,6), whose 2x2 mip-0 source block sits entirely inside the div: a
 *     box filter of four identical texels IS that texel, so a generated mip 1
 *     equals the div color to rounding -- while an UNWRITTEN mip 1 holds whatever
 *     the allocation held (typically zero, never accidentally 208/64/48/255).
 *   - mip 1 (56,28), whose source block is entirely background: generated
 *     transparent black, exactly.
 *
 * Venue discipline copied from VaCuus.Render.Composite.LinearOutputGPU: under
 * NullRHI this self-skips loudly and passes vacuously; the real-RHI leg carries
 * the evidence.
 *
 * Restore-the-bug (2026-08-02): with the sink's GenerateDestinationMips call
 * suppressed, "mip 1 over the div equals the div color" failed at (0 0 0 0) vs
 * (208 64 48 255) while every mip 0 assertion kept passing; restored, all green.
 * Both outcomes verbatim in docs/research/proofs/worldpanel-mips/restore-the-bug.md.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusWorldMipContentGPUTest, "VaCuus.World.MipContentGPU",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusWorldMipContentGPUTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusWorldComponentTest;
	using namespace VaCuusWorldMipsGPU;
	if (!SuiteViable(*this))
	{
		return true;
	}

	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		UE_LOG(LogVaCuus, Display,
			TEXT("VaCuus.World.MipContentGPU: SKIPPED under NullRHI (no RT resource, no copy, no readback)"));
		return true;
	}

	FVaCuusModule& Module = FVaCuusModule::Get();
	FVaCuusUIThread* UIThread = Module.GetOrStartUIThread();
	if (!TestNotNull(TEXT("UI thread"), UIThread))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		Module.StopUIThread();
	};

	FWorldFixture Fixture;
	if (!Fixture.Init(*this))
	{
		return false;
	}
	UWorld* World = Fixture.GetWorld();

	AActor* Actor = World->SpawnActor<AActor>();
	UVaCuusWorldComponent* Component = NewObject<UVaCuusWorldComponent>(Actor);
	Component->DrawSize = FIntPoint(128, 64);
	Component->bAutoLoadDocument = false;
	Component->RegisterComponentWithWorld(World);

	UVaCuusView* View = Component->GetView();
	TSharedPtr<FVaCuusWorldSink> Sink = Component->GetWorldSink();
	if (!TestNotNull(TEXT("View"), View) || !TestTrue(TEXT("Sink"), Sink.IsValid()))
	{
		return false;
	}

	View->LoadDocumentFromMemory(GTinyDocument);
	if (!TestTrue(TEXT("UI frames ran for the load"), RunFrames(*UIThread, 3)))
	{
		return false;
	}
	FlushRenderingCommands();
	if (!TestTrue(TEXT("The panel published and copied"), Sink->GetNumCopies() >= 1))
	{
		return false;
	}
	TestEqual(TEXT("Every copy generated the chain"), int64(Sink->GetNumMipGenerations()), int64(Sink->GetNumCopies()));

	// No scene render can interleave here: RunTest owns the game thread, and only the
	// game thread's own Tick enqueues scene renders -- so the RT still holds exactly
	// what the last copy + generation left in it.
	FTextureRenderTargetResource* Resource = Component->GetRenderTarget()->GameThread_GetRenderTargetResource();
	if (!TestNotNull(TEXT("The RT resource exists"), Resource))
	{
		return false;
	}

	FMipReadback Mip0, Mip1;
	ENQUEUE_RENDER_COMMAND(VaCuusWorldMipReadback)
	([&Mip0, &Mip1, Resource](FRHICommandListImmediate& RHICmdList)
		{
			FRHITexture* WorldRT = Resource->GetRenderTargetTexture();
			if (!WorldRT || WorldRT->GetDesc().NumMips < 2)
			{
				return;
			}
			Mip0 = ReadMip(RHICmdList, WorldRT, 0);
			Mip1 = ReadMip(RHICmdList, WorldRT, 1);
		});
	FlushRenderingCommands();

	if (!TestTrue(TEXT("Both mip readbacks completed"), Mip0.bRead && Mip1.bRead))
	{
		return false;
	}

	const FColor DivColor(208, 64, 48, 255);
	const auto TestClose = [this](const TCHAR* What, const FColor& Actual, const FColor& Expected, int32 Tolerance)
	{
		TestTrue(FString::Printf(TEXT("%s: got (%d %d %d %d), expected (%d %d %d %d) +/-%d"), What, Actual.R, Actual.G,
					 Actual.B, Actual.A, Expected.R, Expected.G, Expected.B, Expected.A, Tolerance),
			FMath::Abs(int32(Actual.R) - int32(Expected.R)) <= Tolerance &&
				FMath::Abs(int32(Actual.G) - int32(Expected.G)) <= Tolerance &&
				FMath::Abs(int32(Actual.B) - int32(Expected.B)) <= Tolerance &&
				FMath::Abs(int32(Actual.A) - int32(Expected.A)) <= Tolerance);
	};

	// The div spans (4,4)-(44,20) at mip 0. Centers avoid every AA edge.
	TestClose(TEXT("mip 0 div center (the copy)"), Mip0.At(24, 12), DivColor, 2);
	TestClose(TEXT("mip 1 over the div equals the div color (the generation)"), Mip1.At(12, 6), DivColor, 6);
	TestClose(TEXT("mip 1 over the background is transparent black"), Mip1.At(56, 28), FColor(0, 0, 0, 0), 2);

	AddInfo(FString::Printf(TEXT("GPU evidence: mip0(24,12)=(%d %d %d %d), mip1(12,6)=(%d %d %d %d), mip1(56,28)=(%d %d %d %d), ")
							TEXT("%llu cop(ies), %llu generation(s)"),
		Mip0.At(24, 12).R, Mip0.At(24, 12).G, Mip0.At(24, 12).B, Mip0.At(24, 12).A, Mip1.At(12, 6).R, Mip1.At(12, 6).G,
		Mip1.At(12, 6).B, Mip1.At(12, 6).A, Mip1.At(56, 28).R, Mip1.At(56, 28).G, Mip1.At(56, 28).B, Mip1.At(56, 28).A,
		Sink->GetNumCopies(), Sink->GetNumMipGenerations()));

	Component->UnregisterComponent();
	if (TestTrue(TEXT("UI frames ran after the unregister"), RunFrames(*UIThread, 2)))
	{
		TestEqual(TEXT("No views survive the component"), UIThread->GetNumViews(), 0);
	}
	FlushRenderingCommands();

	return true;
}

/**
 * THE FIRST PUBLISH SURVIVES THE RENDER TARGET'S DEFERRED CLEAR (bead VaCuus-wwdn, a
 * field report: a freshly spawned VR hand menu with a static document showed an empty
 * quad until something in the document changed).
 *
 * The window: InitRHI links every fresh render-target resource on the deferred-update
 * list once (AddToDeferredUpdateList(true), TextureRenderTarget2D.cpp:578), and the
 * next scene render runs that update -- a CLEAR, plus mips of the cleared content
 * (UpdateDeferredResource, :617-660) -- as the first thing its render command does
 * (FDeferredUpdateResource::UpdateResources, SceneRenderBuilder.cpp:844). Publishes
 * reach the render thread from the UI thread on their own schedule, so behind a long
 * game-thread frame (a headset frame) the first one lands BEFORE that scene render;
 * on a static document the idle gate then withholds every later frame, and nothing
 * ever repaints what the clear erased.
 *
 * Built deterministically instead of raced for: RunTest owns the game thread, so no
 * scene render can run between registration and the readbacks (the MipContentGPU
 * argument) and the publish is guaranteed to land first. The scene render's
 * deferred-update step is then made by hand -- the renderer's exact call -- and the
 * panel is read back from the GPU on each side of it:
 *
 *   - BEFORE: the div is there. The control -- it proves the publish really did land
 *     ahead of any clear; a run where the clear happened to go first would otherwise
 *     pass vacuously.
 *   - AFTER: the div is STILL there, and no buffer arrived in between, so what
 *     survives is the first publish itself, with no heal to lean on.
 *
 * Both halves of bGenerateMips: the window was the same on the single-mip path, and
 * with mips on a wipe also rebuilds the chain from cleared content, so mip 1 is read
 * too. Under NullRHI this self-skips loudly, as MipContentGPU does.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusWorldFirstPublishSurvivesClearTest, "VaCuus.World.FirstPublishSurvivesDeferredClear",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusWorldFirstPublishSurvivesClearTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusWorldComponentTest;
	using namespace VaCuusWorldMipsGPU;
	if (!SuiteViable(*this))
	{
		return true;
	}

	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		UE_LOG(LogVaCuus, Display,
			TEXT("VaCuus.World.FirstPublishSurvivesDeferredClear: SKIPPED under NullRHI (no RT resource, no copy, no readback)"));
		return true;
	}

	FVaCuusModule& Module = FVaCuusModule::Get();
	FVaCuusUIThread* UIThread = Module.GetOrStartUIThread();
	if (!TestNotNull(TEXT("UI thread"), UIThread))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		Module.StopUIThread();
	};

	FWorldFixture Fixture;
	if (!Fixture.Init(*this))
	{
		return false;
	}
	UWorld* World = Fixture.GetWorld();

	const FColor DivColor(208, 64, 48, 255);
	const auto TestClose = [this](const FString& What, const FColor& Actual, const FColor& Expected, int32 Tolerance)
	{
		TestTrue(FString::Printf(TEXT("%s: got (%d %d %d %d), expected (%d %d %d %d) +/-%d"), *What, Actual.R, Actual.G,
					 Actual.B, Actual.A, Expected.R, Expected.G, Expected.B, Expected.A, Tolerance),
			FMath::Abs(int32(Actual.R) - int32(Expected.R)) <= Tolerance &&
				FMath::Abs(int32(Actual.G) - int32(Expected.G)) <= Tolerance &&
				FMath::Abs(int32(Actual.B) - int32(Expected.B)) <= Tolerance &&
				FMath::Abs(int32(Actual.A) - int32(Expected.A)) <= Tolerance);
	};

	const bool MipLegs[] = {true, false};
	for (const bool bMips : MipLegs)
	{
		const TCHAR* Leg = bMips ? TEXT("mips on") : TEXT("mips off");

		AActor* Actor = World->SpawnActor<AActor>();
		UVaCuusWorldComponent* Component = NewObject<UVaCuusWorldComponent>(Actor);
		Component->DrawSize = FIntPoint(128, 64);
		Component->bGenerateMips = bMips;
		Component->bAutoLoadDocument = false;
		Component->RegisterComponentWithWorld(World);

		UVaCuusView* View = Component->GetView();
		TSharedPtr<FVaCuusWorldSink> Sink = Component->GetWorldSink();
		if (!TestNotNull(*FString::Printf(TEXT("%s: view"), Leg), View) ||
			!TestTrue(*FString::Printf(TEXT("%s: sink"), Leg), Sink.IsValid()))
		{
			return false;
		}

		View->LoadDocumentFromMemory(GTinyDocument);
		if (!TestTrue(*FString::Printf(TEXT("%s: UI frames ran for the load"), Leg), RunFrames(*UIThread, 3)))
		{
			return false;
		}
		FlushRenderingCommands();
		if (!TestTrue(*FString::Printf(TEXT("%s: the first publish copied into the fresh panel"), Leg), Sink->GetNumCopies() >= 1))
		{
			return false;
		}

		FTextureRenderTargetResource* Resource = Component->GetRenderTarget()->GameThread_GetRenderTargetResource();
		if (!TestNotNull(*FString::Printf(TEXT("%s: the RT resource exists"), Leg), Resource))
		{
			return false;
		}

		const auto ReadPanel = [Resource, bMips](FMipReadback& OutMip0, FMipReadback& OutMip1)
		{
			ENQUEUE_RENDER_COMMAND(VaCuusWorldFirstPublishReadback)
			([&OutMip0, &OutMip1, Resource, bMips](FRHICommandListImmediate& RHICmdList)
				{
					FRHITexture* WorldRT = Resource->GetRenderTargetTexture();
					if (!WorldRT)
					{
						return;
					}
					OutMip0 = ReadMip(RHICmdList, WorldRT, 0);
					if (bMips && WorldRT->GetDesc().NumMips > 1)
					{
						OutMip1 = ReadMip(RHICmdList, WorldRT, 1);
					}
				});
			FlushRenderingCommands();
		};

		FMipReadback Before0, Before1;
		ReadPanel(Before0, Before1);
		if (!TestTrue(*FString::Printf(TEXT("%s: control readback completed"), Leg), Before0.bRead))
		{
			return false;
		}
		TestClose(FString::Printf(TEXT("%s: CONTROL -- the publish landed before any scene render"), Leg),
			Before0.At(24, 12), DivColor, 2);

		// The scene render's first act, verbatim (SceneRenderBuilder.cpp:844). Global by
		// nature: it flushes every resource on the list, which is what the next real
		// scene render would have done to them anyway.
		const uint64 ArrivalsBefore = Sink->GetNumArrivals();
		ENQUEUE_RENDER_COMMAND(VaCuusWorldSimulatedSceneRender)
		([](FRHICommandListImmediate& RHICmdList)
			{
				FDeferredUpdateResource::UpdateResources(RHICmdList);
			});
		FlushRenderingCommands();
		TestEqual(*FString::Printf(TEXT("%s: no publish arrived to heal anything"), Leg),
			int64(Sink->GetNumArrivals()), int64(ArrivalsBefore));

		FMipReadback After0, After1;
		ReadPanel(After0, After1);
		if (!TestTrue(*FString::Printf(TEXT("%s: readback after the scene render completed"), Leg),
				After0.bRead && (!bMips || After1.bRead)))
		{
			return false;
		}
		TestClose(FString::Printf(TEXT("%s: mip 0 still shows the first publish after the scene render"), Leg),
			After0.At(24, 12), DivColor, 2);
		if (bMips)
		{
			TestClose(FString::Printf(TEXT("%s: mip 1 is still the chain of the first publish, not of a clear"), Leg),
				After1.At(12, 6), DivColor, 6);
		}

		AddInfo(FString::Printf(TEXT("GPU evidence (%s): mip0(24,12) before=(%d %d %d %d) after=(%d %d %d %d), %llu cop(ies)"),
			Leg, Before0.At(24, 12).R, Before0.At(24, 12).G, Before0.At(24, 12).B, Before0.At(24, 12).A, After0.At(24, 12).R,
			After0.At(24, 12).G, After0.At(24, 12).B, After0.At(24, 12).A, Sink->GetNumCopies()));

		Component->UnregisterComponent();
		if (TestTrue(*FString::Printf(TEXT("%s: UI frames ran after the unregister"), Leg), RunFrames(*UIThread, 2)))
		{
			TestEqual(*FString::Printf(TEXT("%s: no views survive the component"), Leg), UIThread->GetNumViews(), 0);
		}
		FlushRenderingCommands();
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusPanelBudgetTest, "VaCuus.Scene.PanelBudget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusPanelBudgetTest::RunTest(const FString& Parameters)
{
	FVaCuusPanelUpdatePolicy Policy;
	const FBoxSphereBounds Bounds(FVector(100, 0, 0), FVector(4), 7);
	TArray<FVaCuusPanelCamera> Cameras;
	auto Rate = [&](bool bVisible = true) { return UVaCuusPanelScheduler::SelectRate(Policy, bVisible, Bounds, Cameras); };
	TestEqual(TEXT("Default never throttles even a hidden panel"), Rate(false), 0);
	Policy.bEnabled = true;
	Policy.NearFramesPerSecond = 45;
	Policy.FarFramesPerSecond = 10;
	Policy.FarDistance = 250;
	TestEqual(TEXT("Unknown camera fails open"), Rate(), 45);
	TestEqual(TEXT("Hidden panels can pause without a camera"), Rate(false), -1);

	// Independent half-spaces model split-screen cameras looking opposite ways.
	auto AddCamera = [&](double X, double NormalX)
	{
		auto& Camera = Cameras.AddDefaulted_GetRef();
		Camera.Origin = FVector(X, 0, 0);
		Camera.Frustum.Planes.Add(FPlane(Camera.Origin, FVector(NormalX, 0, 0)));
		Camera.Frustum.Init();
	};
	AddCamera(0, 1);
	TestEqual(TEXT("No local camera sees the bounds"), Rate(), -1);
	AddCamera(2000, 1);
	TestEqual(TEXT("Only a distant spectator sees the panel"), Rate(), 10);
	AddCamera(0, -1);
	TestEqual(TEXT("A nearby second player keeps full detail"), Rate(), 45);
	Policy.bPaused = true;
	TestEqual(TEXT("Explicit suspension wins"), Rate(), -1);

	FVaCuusPanelBudget Budget(7);
	Budget.Rate.store(10);
	TestTrue(TEXT("First far frame is immediate"), Budget.IsDue(10, false));
	TestFalse(TEXT("Far frames are limited"), Budget.IsDue(10.001, false));
	TestTrue(TEXT("The next interval eventually runs"), Budget.IsDue(10.11, false));
	TestFalse(TEXT("A continuous stream of pulses does not repaint early"), Budget.IsDue(10.18, false));
	Budget.BoostFrames.store(2);
	TestTrue(TEXT("Input can interrupt the interval"), Budget.IsDue(10.181, false));
	TestTrue(TEXT("Input arriving after this drain still has a frame"), Budget.IsDue(10.182, false));
	TestFalse(TEXT("The interaction boost expires"), Budget.IsDue(10.183, false));
	Budget.Rate.store(-1);
	TestFalse(TEXT("An invisible panel can sleep indefinitely"), Budget.IsDue(500, false));
	TestTrue(TEXT("Suspension cannot lose a clearing frame"), Budget.IsDue(500.1, true));
	Budget.Rate.store(10);
	TestTrue(TEXT("A newly visible panel resumes immediately"), Budget.IsDue(500.101, false));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusPanelEffectTest, "VaCuus.World.PanelEffect",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusPanelEffectTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusWorldComponentTest;
	if (!SuiteViable(*this)) return true;
	auto& Module = FVaCuusModule::Get();
	auto* Thread = Module.GetOrStartUIThread();
	if (!TestNotNull(TEXT("UI thread"), Thread)) return false;
	ON_SCOPE_EXIT { Module.StopUIThread(); };
	FWorldFixture Fixture;
	if (!Fixture.Init(*this)) return false;
	UWorld* World = Fixture.GetWorld();
	auto* Owner = World->SpawnActor<AActor>();
	auto* Panel = NewObject<UVaCuusWorldComponent>(Owner);
	Owner->SetRootComponent(Panel);
	Panel->DrawSize = FIntPoint(200, 120);
	Panel->Pivot = FVector2D(.25, .75);
	Panel->SetWorldTransform(FTransform(FRotator(14, 127, 3), FVector(600, 12, 17), FVector(1.2, .75, .6)));
	Panel->RegisterComponentWithWorld(World);
	auto* View = Panel->GetView();
	if (!TestNotNull(TEXT("Panel view"), View)) return false;
	View->LoadDocumentFromMemory(TEXT("<rml><head><style>body{display:block;width:100%;height:100%;margin:0;}")
		TEXT("button{display:block;position:absolute;left:90px;top:24px;width:40px;height:20px;}</style></head>")
		TEXT("<body><button vacuus-measure=\"42\"/></body></rml>"));
	if (!RunFrames(*Thread, 3)) return false;
	View->PollStatus();
	FVector Position;
	TestTrue(TEXT("Find asymmetric button anchor"), Panel->GetPanelAnchor(42, FVector2D(.75, .25), 6, Position));
	TestTrue(TEXT("UV and pivot map to Y and Z, depth to X"), Position.Equals(FVector(6, -70, 61)));
	const FVector Origin = Panel->GetComponentTransform().TransformPosition(FVector(120, -70, 61));
	TestTrue(TEXT("Ray through emitter hits the button"), Panel->SendPanelRay(EVaCuusRayPhase::Press, Origin,
		Panel->GetComponentTransform().TransformPosition(Position) - Origin, 0, 0));
	Panel->SendPanelRay(EVaCuusRayPhase::Cancel, Origin, FVector::ZeroVector, 0, 0);
	TestFalse(TEXT("Unknown measure"), Panel->GetPanelAnchor(999, FVector2D(.5, .5), 1, Position));
	TestFalse(TEXT("Outside UV"), Panel->GetPanelAnchor(42, FVector2D(0, 1.1), 0, Position));
	auto* Type = FindObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraComponent"));
	if (Type && Type->IsChildOf(UFXSystemComponent::StaticClass()))
	{
		auto* FX = NewObject<UFXSystemComponent>(Owner, Type);
		FX->SetupAttachment(Panel);
		FX->SetAutoActivate(false);
		const FVector Start(2, 3, 5);
		FX->SetRelativeLocation(Start);
		FX->RegisterComponentWithWorld(World);
		TestTrue(TEXT("Bind Niagara"), Panel->BindPanelEffect(FX, 42, FVector2D(.75, .25), 6));
		TestTrue(TEXT("Emitter center"), FX->GetRelativeLocation().Equals(FVector(6, -70, 61)));
		Panel->AddWorldOffset(FVector(91, 23, 18));
		TestTrue(TEXT("Emitter follows moving panel"), FX->GetComponentLocation().Equals(
			Panel->GetComponentTransform().TransformPosition(FVector(6, -70, 61))));
		View->LoadDocumentFromMemory(TEXT("<rml><head><style>body{display:block;width:100%;height:100%;margin:0;}")
			TEXT("div{display:block;position:absolute;left:40px;top:44px;width:40px;height:20px;}</style></head>")
			TEXT("<body><div vacuus-measure=\"42\"/></body></rml>"));
		if (!RunFrames(*Thread, 3)) return false;
		View->PollStatus();
		FWorldDelegates::OnWorldPreActorTick.Broadcast(World, LEVELTICK_All, .016f);
		TestTrue(TEXT("Layout updates relocate the existing binding"), FX->GetRelativeLocation().Equals(FVector(6, -20, 41)));
		Panel->SetVisibility(false);
		FWorldDelegates::OnWorldPreActorTick.Broadcast(World, LEVELTICK_All, .016f);
		TestFalse(TEXT("Hidden panel hides its effect"), FX->IsVisible());
		Panel->SetVisibility(true);
		Panel->BindPanelEffect(FX, 404);
		TestFalse(TEXT("Missing target hides emitter"), FX->IsVisible());
		Panel->BindPanelEffect(FX, 42);
		TestTrue(TEXT("Rebinding restores visibility"), FX->IsVisible());
		Panel->UnbindPanelEffect(FX);
		TestTrue(TEXT("Unbind restores original location"), FX->GetRelativeLocation().Equals(Start));
		Panel->BindPanelEffect(FX, 42);
		Panel->UnregisterComponent();
		TestTrue(TEXT("Teardown restores location"), FX->GetRelativeLocation().Equals(Start));
	}
	else Panel->UnregisterComponent();
	RunFrames(*Thread, 2);
	FlushRenderingCommands();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusPanelSuspensionTest, "VaCuus.Scene.WorldPanels",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusPanelSuspensionTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusWorldComponentTest;
	if (!SuiteViable(*this)) return true;

	FVaCuusModule& Module = FVaCuusModule::Get();
	FVaCuusUIThread* Thread = Module.GetOrStartUIThread();
	if (!TestNotNull(TEXT("UI thread"), Thread)) return false;
	ON_SCOPE_EXIT { Module.StopUIThread(); };
	FWorldFixture Fixture;
	if (!Fixture.Init(*this)) return false;
	UWorld* World = Fixture.GetWorld();
	auto* Scheduler = World->GetSubsystem<UVaCuusPanelScheduler>();
	if (!TestNotNull(TEXT("Shared world scheduler"), Scheduler)) return false;

	TArray<UVaCuusWorldComponent*> Panels;
	for (int32 Index = 0; Index < 8; ++Index)
	{
		AActor* Owner = World->SpawnActor<AActor>();
		auto* Panel = NewObject<UVaCuusWorldComponent>(Owner);
		Panel->DrawSize = FIntPoint(128, 64);
		Panel->UpdatePolicy.bEnabled = true;
		Panel->RegisterComponentWithWorld(World);
		if (!TestNotNull(TEXT("Registered view"), Panel->GetView())) return false;
		Panel->GetView()->LoadDocumentFromMemory(GTinyDocument);
		Panels.Add(Panel);
	}
	if (!TestTrue(TEXT("Initial load"), RunFrames(*Thread, 3))) return false;
	for (int32 Index = 1; Index < Panels.Num(); ++Index)
	{
		if (Index % 2 == 0) Panels[Index]->SetVisibility(false);
		else Panels[Index]->GetOwner()->SetActorHiddenInGame(true);
	}
	Scheduler->Tick(0.016f);
	const uint64 ActiveBefore = Panels[0]->GetView()->GetFramesRecorded();
	const uint64 SleepingBefore = Panels[1]->GetView()->GetFramesRecorded();
	if (!TestTrue(TEXT("Hidden frames ran"), RunFrames(*Thread, 6))) return false;
	TestTrue(TEXT("Visible peer continues recording"), Panels[0]->GetView()->GetFramesRecorded() > ActiveBefore);
	TestEqual(TEXT("Paused peer avoids RmlUi layout and draw"), Panels[1]->GetView()->GetFramesRecorded(), SleepingBefore);
	for (int32 Index = 1; Index < Panels.Num(); ++Index)
	{
		TestTrue(TEXT("Every hidden peer reports saved frames"), Panels[Index]->GetPanelFramesSkipped() >= 6);
		TestEqual(TEXT("Both component and actor visibility count"), Panels[Index]->GetPanelUpdateRate(), -1);
	}

	Panels[1]->GetOwner()->SetActorHiddenInGame(false);
	Scheduler->Tick(0.016f);
	const uint64 BeforeClose = Panels[2]->GetView()->GetFramesPublished();
	Panels[2]->Close();
	Panels[3]->SetDrawSize(FIntPoint(256, 96));
	Panels[4]->SetPanelUpdatePolicy(FVaCuusPanelUpdatePolicy());
	TestTrue(TEXT("Resume, resize and close"), RunFrames(*Thread, 3));
	TestTrue(TEXT("Showing a panel wakes it"), Panels[1]->GetView()->GetFramesRecorded() > SleepingBefore);
	TestTrue(TEXT("Close publishes the clearing frame even while paused"), Panels[2]->GetView()->GetFramesPublished() > BeforeClose);
	Panels[3]->GetView()->PollStatus();
	TestEqual(TEXT("Suspension cannot swallow a resize"), Panels[3]->GetView()->GetSnapshot().ViewSize, FIntPoint(256, 96));
	TestEqual(TEXT("Runtime opt-out restores the default"), Panels[4]->GetPanelUpdateRate(), 0);

	for (auto* Panel : Panels) Panel->UnregisterComponent();
	TestFalse(TEXT("The empty scheduler stops ticking"), Scheduler->IsTickable());
	TestTrue(TEXT("Teardown"), RunFrames(*Thread, 2));
	TestEqual(TEXT("No orphaned views"), Thread->GetNumViews(), 0);
	FlushRenderingCommands();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusDepthCaptureTest, "VaCuus.Scene.DepthSurface",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusDepthCaptureTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusWorldComponentTest;
	using namespace VaCuusWorldMipsGPU;
	if (!SuiteViable(*this) || !FApp::CanEverRender() || GUsingNullRHI)
	{
		AddInfo(TEXT("A live device-depth capture requires a rendering RHI."));
		return true;
	}

	FVaCuusModule& Module = FVaCuusModule::Get();
	FVaCuusUIThread* Thread = Module.GetOrStartUIThread();
	if (!TestNotNull(TEXT("UI thread"), Thread)) return false;
	ON_SCOPE_EXIT { Module.StopUIThread(); };
	FWorldFixture Fixture;
	if (!Fixture.Init(*this)) return false;
	UWorld* World = Fixture.GetWorld();
	AActor* Owner = World->SpawnActor<AActor>();
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("Engine fixture mesh"), Cube)) return false;
#if WITH_EDITOR
	if (Cube->IsCompiling()) FStaticMeshCompilingManager::Get().FinishCompilation({Cube});
#endif
	auto* Item = NewObject<UStaticMeshComponent>(Owner);
	Item->SetStaticMesh(Cube);
	Item->RegisterComponentWithWorld(World);

	// Capture a flat face in the middle half of the image. Real SCS_DeviceDepth
	// writes opaque alpha even in the corners (UE 5.9 SceneCapturePixelShader.usf:51-54).
	auto* Target = NewObject<UTextureRenderTarget2D>(Owner);
	Target->ClearColor = FLinearColor::Black;
	Target->InitCustomFormat(64, 64, PF_B8G8R8A8, true);
	Target->UpdateResourceImmediate(true);
	auto* Camera = NewObject<USceneCaptureComponent2D>(Owner);
	Camera->SetWorldLocation(FVector(-200, 0, 0));
	Camera->ProjectionType = ECameraProjectionMode::Orthographic;
	Camera->OrthoWidth = 200.f;
	Camera->MaxViewDistanceOverride = 3.f * Camera->OrthoWidth;
	Camera->CaptureSource = SCS_DeviceDepth;
	Camera->TextureTarget = Target;
	Camera->bCaptureEveryFrame = false;
	Camera->bCaptureOnMovement = false;
	Camera->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Camera->ShowOnlyComponent(Item);
	Camera->RegisterComponentWithWorld(World);
	Camera->CaptureScene();

	const FString Key(TEXT("depth-cube"));
	if (!TestTrue(TEXT("Register device depth"), FVaCuusTextureRegistry::RegisterTexture(Key, Target, false,
		EVaCuusTextureEncoding::DepthSurface))) return false;
	ON_SCOPE_EXIT { FVaCuusTextureRegistry::UnregisterTexture(Key); };
	auto* Panel = NewObject<UVaCuusWorldComponent>(World->SpawnActor<AActor>());
	Panel->DrawSize = FIntPoint(64, 64);
	Panel->bGenerateMips = false;
	Panel->RegisterComponentWithWorld(World);
	ON_SCOPE_EXIT { Panel->UnregisterComponent(); };
	UVaCuusView* View = Panel->GetView();
	if (!TestNotNull(TEXT("Panel view"), View)) return false;
	View->LoadDocumentFromMemory(
		TEXT("<rml><head><style>body{display:block;width:100%;height:100%;}")
		TEXT("img{display:block;width:64px;height:64px;image-color:#00ff00;opacity:0.5;}")
		TEXT("div{display:block;position:absolute;left:0;top:0;width:8px;height:8px;background-color:white;}")
		TEXT("</style></head><body><img src=\"unreal://depth-cube\"/><div/></body></rml>"));
	if (!TestTrue(TEXT("Render depth and ordinary geometry"), RunFrames(*Thread, 3))) return false;
	FMipReadback Pixels;
	auto* Resource = Panel->GetRenderTarget()->GameThread_GetRenderTargetResource();
	ENQUEUE_RENDER_COMMAND(VaCuusDepthCaptureReadback)([&Pixels, Resource](FRHICommandListImmediate& RHICmdList)
	{
		if (Resource && Resource->GetRenderTargetTexture())
		{
			Pixels = ReadMip(RHICmdList, Resource->GetRenderTargetTexture(), 0);
		}
	});
	FlushRenderingCommands();
	if (!TestTrue(TEXT("Panel pixels"), Pixels.bRead && Pixels.Size == Panel->DrawSize)) return false;
	const FColor Face = Pixels.At(32, 32);
	TestTrue(TEXT("Half-opacity green face"), FMath::Abs(int32(Face.A) - 32) <= 1 &&
		Face.G == Face.A && Face.R == 0 && Face.B == 0);
	TestEqual(TEXT("Empty depth stays clear"), Pixels.At(60, 60), FColor::Transparent);
	TestEqual(TEXT("Ordinary geometry after depth"), Pixels.At(4, 4), FColor::White);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusItemPreviewTest, "VaCuus.Scene.ItemPreview",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusItemPreviewTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusWorldComponentTest;
	using namespace VaCuusWorldMipsGPU;
	if (!SuiteViable(*this)) return true;

	FVaCuusModule& Module = FVaCuusModule::Get();
	FVaCuusUIThread* Thread = Module.GetOrStartUIThread();
	if (!TestNotNull(TEXT("UI thread"), Thread)) return false;
	ON_SCOPE_EXIT { Module.StopUIThread(); };
	FWorldFixture Fixture;
	if (!Fixture.Init(*this)) return false;
	UWorld* World = Fixture.GetWorld();
	AActor* Owner = World->SpawnActor<AActor>();
	auto* Preview = NewObject<UVaCuusScenePreviewComponent>(Owner);
	Owner->SetRootComponent(Preview);
	Preview->RegisterComponentWithWorld(World);
	const FString Key(TEXT("scene-preview-test"));
	const FIntPoint Size(64, 64);
	const int32 OriginalCount = FVaCuusTextureRegistry::GetNumEntries_GameThread();
	Preview->bIsolatedStudio = false; // Existing game-world emitters use the shared mode.
	TestFalse(TEXT("An empty surface is refused"), Preview->StartPreview(Key, FIntPoint(0, 1)));
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("Engine fixture mesh"), Cube)) return false;
	Preview->SetPreviewMesh(Cube);
	if (!TestTrue(TEXT("Start preview"), Preview->StartPreview(Key, Size))) return false;
	TestFalse(TEXT("The same component cannot leak two targets"), Preview->StartPreview(Key, Size));
	TestNull(TEXT("Ordinary previews allocate no displacement texture"), Preview->GetPreviewRefractionTexture());
	TestNull(TEXT("Reject a zero divisor"), Preview->EnablePreviewRefraction(0));
	auto* Peer = NewObject<UVaCuusScenePreviewComponent>(Owner);
	Peer->RegisterComponentWithWorld(World);
	TestFalse(TEXT("A second preview cannot steal an existing key"), Peer->StartPreview(Key, Size));
	const FString StudioKey(TEXT("scene-test-private"));
	for (int32 Cycle = 0; Cycle < 2; ++Cycle)
	{
		if (!TestTrue(TEXT("Create an independent studio"), Peer->StartPreview(StudioKey, Size))) return false;
		UWorld* Room = Peer->GetPreviewRoot()->GetWorld();
		TestTrue(TEXT("Studio owns a world context"), Room != World && GEngine->GetWorldContextFromWorld(Room));
		UClass* EffectType = FindObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraComponent"));
		if (EffectType && EffectType->IsChildOf(UFXSystemComponent::StaticClass()))
		{
			auto* Root = Peer->GetPreviewRoot();
			auto* Particles = NewObject<UFXSystemComponent>(Root->GetOwner(), EffectType);
			Particles->SetAutoActivate(false);
			Particles->SetupAttachment(Root);
			const FVector Start(4, 5, 6);
			Particles->SetRelativeLocation(Start);
			Particles->RegisterComponent();
			TestTrue(TEXT("Studio-owned emitter binds"), Peer->BindPreviewEffect(Particles));
			Particles->SetRelativeLocation(FVector::ZeroVector);
			Peer->UnbindPreviewEffect(Particles);
			TestTrue(TEXT("Studio unbind restores the anchor"), Particles->GetRelativeLocation().Equals(Start));
		}
		Peer->StopPreview();
		TestNull(TEXT("Stop releases the preview world context"), GEngine->GetWorldContextFromWorld(Room));
	}
	Peer->DestroyComponent();
	auto* Item = Preview->GetPreviewMeshComponent();
	if (!TestNotNull(TEXT("Owned mesh"), Item)) return false;
	TestTrue(TEXT("The item stays out of the player camera"), !!Item->bVisibleInSceneCaptureOnly);
	TestTrue(TEXT("No collision"), Item->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	TestTrue(TEXT("The item is actually registered"), FVaCuusTextureRegistry::IsRegisteredTexture(Key, Preview->GetPreviewTexture()));
	auto* Camera = Owner->FindComponentByClass<USceneCaptureComponent2D>();
	if (!TestNotNull(TEXT("Owned camera"), Camera)) return false;
	TestTrue(TEXT("Registration preserves the transparent sky settings"),
		!Camera->ShowFlags.Atmosphere && !Camera->ShowFlags.Cloud && !Camera->ShowFlags.Fog);
	TestTrue(TEXT("Only the model is visible to this capture"), Camera->ShowOnlyComponents.Contains(Item) &&
		Camera->PrimitiveRenderMode == ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList);
	auto Tick = [Preview](float Seconds)
	{
		Preview->TickComponent(Seconds, LEVELTICK_All, &Preview->PrimaryComponentTick);
	};
#if WITH_EDITOR
	if (Cube->IsCompiling())
	{
		Tick(.05f);
		TestEqual(TEXT("A pending mesh keeps the first capture available"), Preview->GetCaptureCount(), int64(0));
		FStaticMeshCompilingManager::Get().FinishCompilation({Cube});
	}
#endif
	Tick(.05f);
	Tick(.05f);
	TestEqual(TEXT("A static item captures just once"), Preview->GetCaptureCount(), int64(1));

	auto* Panel = NewObject<UVaCuusWorldComponent>(World->SpawnActor<AActor>());
	Panel->DrawSize = FIntPoint(128, 96);
	Panel->bGenerateMips = false;
	Panel->RegisterComponentWithWorld(World);
	UVaCuusView* View = Panel->GetView();
	if (!TestNotNull(TEXT("Real RmlUi view"), View)) return false;
	const auto Load = [Thread, View](int32 Left)
	{
		View->LoadDocumentFromMemory(FString::Printf(
			TEXT("<rml><head><style>body{display:block;width:100%%;height:100%%;}")
			TEXT("img{display:block;position:absolute;left:32px;top:16px;width:64px;height:64px;}")
			TEXT("div{display:block;position:absolute;left:%dpx;top:28px;width:8px;height:8px;}")
			TEXT("</style></head><body><img src=\"unreal://scene-preview-test\" vacuus-measure=\"42\"/>")
			TEXT("<div vacuus-measure=\"43\"/></body></rml>"), Left));
		if (!RunFrames(*Thread, 3)) return false;
		View->PollStatus();
		return true;
	};
	if (!TestTrue(TEXT("Image and anchor loaded"), Load(76))) return false;
	if (FApp::CanEverRender() && !GUsingNullRHI)
	{
		FMipReadback Pixels;
		FTextureRenderTargetResource* Resource = Panel->GetRenderTarget()->GameThread_GetRenderTargetResource();
		ENQUEUE_RENDER_COMMAND(VaCuusItemPreviewReadback)([&Pixels, Resource](FRHICommandListImmediate& RHICmdList)
		{
			if (Resource && Resource->GetRenderTargetTexture())
			{
				Pixels = ReadMip(RHICmdList, Resource->GetRenderTargetTexture(), 0);
			}
		});
		FlushRenderingCommands();
		if (!TestTrue(TEXT("UI surface readback"), Pixels.bRead)) return false;
		TArray<FFloat16Color> SourcePixels;
		auto* Source = Preview->GetPreviewTexture()->GameThread_GetRenderTargetResource();
		if (!TestTrue(TEXT("Capture surface readback"), Source->ReadFloat16Pixels(SourcePixels))) return false;
		const float Center = SourcePixels[32 * 64 + 32].A.GetFloat();
		const float Edge = SourcePixels[2 * 64 + 2].A.GetFloat();
		TestTrue(TEXT("The model fills the center of the inverse-opacity capture"), Center < .05f);
		TestTrue(TEXT("The empty sky stays clear in the inverse-opacity capture"), Edge > .98f);
		TestTrue(TEXT("Captured opaque item survives UI blending"), Pixels.At(64, 48).A > 240);
		TestTrue(TEXT("Capture background is transparent inside the image"), Pixels.At(34, 18).A < 8);
	}
	else
	{
		AddInfo(TEXT("Item opacity readback requires a real RHI."));
	}

	Preview->BindPreviewImage(View, 42, TEXT("inspect"));
	// The external texture gate coalesces all UI pulses within one game frame
	// (VaCuusRecordingRenderInterface.cpp:1879-1883). Drain the rebind separately.
	++GFrameCounter;
	Tick(.05f);
	TestTrue(TEXT("Drain image bind"), RunFrames(*Thread, 3));
	const uint64 Before = View->GetFramesPublished();
	++GFrameCounter;
	Preview->RotatePreview(31, -15);
	Tick(1.f / 144.f);
	TestEqual(TEXT("An active preview follows high refresh ticks by default"), Preview->GetCaptureCount(), int64(3));
	Preview->MaxFramesPerSecond = 30;
	Preview->RefreshPreview();
	Tick(.001f);
	TestEqual(TEXT("Short ticks respect an explicit capture cap"), Preview->GetCaptureCount(), int64(3));
	Tick(.05f);
	TestTrue(TEXT("Manual rotation reaches the model"), Item->GetRelativeRotation().Equals(FRotator(-15, 31, 0)));
	TestTrue(TEXT("Paint changed item"), RunFrames(*Thread, 3));
	TestTrue(TEXT("A capture dirties the otherwise static document"), View->GetFramesPublished() > Before);
	Preview->DegreesPerSecond = 60;
	Tick(.5f);
	TestTrue(TEXT("Automatic rotation integrates seconds"), FMath::IsNearlyEqual(Preview->ItemRotation.Yaw, 61.0, .001));
	TArray<FVaCuusJsKeyValue> Payload;
	Payload.AddDefaulted_GetRef().Key = TEXT("yaw");
	Payload.Last().Value = FVaCuusJsValue::MakeNumber(23);
	Payload.AddDefaulted_GetRef().Key = TEXT("spin");
	Payload.Last().Value = FVaCuusJsValue::MakeNumber(0);
	View->OnJsEvent.Broadcast(TEXT("other"), Payload);
	TestEqual(TEXT("An unrelated event cannot change playback"), Preview->DegreesPerSecond, 60.f);
	View->OnJsEvent.Broadcast(TEXT("inspect"), Payload);
	TestEqual(TEXT("UI can stop the turntable"), Preview->DegreesPerSecond, 0.f);
	TestTrue(TEXT("UI yaw is a delta in degrees"), FMath::IsNearlyEqual(Preview->ItemRotation.Yaw, 84.0, .001));

	// Use a real component if the project loads Niagara, without acquiring a module dependency.
	UClass* NiagaraClass = FindObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraComponent"));
	if (NiagaraClass && NiagaraClass->IsChildOf(UFXSystemComponent::StaticClass()))
	{
		auto* FX = NewObject<UFXSystemComponent>(Owner, NiagaraClass);
		FX->SetAutoActivate(false);
		FX->SetupAttachment(Preview);
		const FVector Original(3, 5, 7);
		FX->SetRelativeLocation(Original);
		FX->RegisterComponentWithWorld(World);
		auto* Field = Preview->EnablePreviewRefraction();
		if (!TestNotNull(TEXT("Enable the background field"), Field)) return false;
		TestTrue(TEXT("Quarter resolution, linear floating point"), Field->SizeX == 16 && Field->SizeY == 16 &&
			Field->GetFormat() == PF_FloatRGBA && Field->bForceLinearGamma);
		TestTrue(TEXT("Materials retain the same texture"), Field == Preview->EnablePreviewRefraction());
		TestNull(TEXT("Changing the divisor cannot replace an in-use texture"), Preview->EnablePreviewRefraction(2));
		TestFalse(TEXT("Unbound emitters cannot contribute"), Preview->SetPreviewEffectRefraction(FX));
		if (!TestTrue(TEXT("Native Niagara child accepted"), Preview->BindPreviewEffect(FX, 43))) return false;

		USceneCaptureComponent2D* Vectors = nullptr;
		for (auto* Capture : TInlineComponentArray<USceneCaptureComponent2D*>(Owner))
		{
			if (Capture->TextureTarget == Field) Vectors = Capture;
		}
		if (!TestNotNull(TEXT("Found the effect camera"), Vectors)) return false;
		TestTrue(TEXT("No independent capture clock"), !Vectors->bCaptureEveryFrame && !Vectors->bCaptureOnMovement);
		Tick(.1f);
		TestTrue(TEXT("Ordinary effects are excluded by default"), Vectors->ShowOnlyComponents.IsEmpty());
		TestTrue(TEXT("Select one compatible effect"), Preview->SetPreviewEffectRefraction(FX));
		Tick(.1f);
		if (FApp::CanEverRender())
		{
			TestTrue(TEXT("The field draws only the selected effect"), Vectors->ShowOnlyComponents.Num() == 1 &&
				Vectors->ShowOnlyComponents.Contains(FX));
		}
		TestTrue(TEXT("Emitter follows the anchor in the offset image"), FX->GetRelativeLocation().Equals(FVector(0, 50, 50)));
		TestTrue(TEXT("The effect enters only this capture list"), Camera->ShowOnlyComponents.Contains(FX) && FX->bVisibleInSceneCaptureOnly);
		if (!TestTrue(TEXT("Anchor moved"), Load(44))) return false;
		Tick(.1f);
		TestTrue(TEXT("Niagara follows a new layout"), FX->GetRelativeLocation().Equals(FVector(0, -50, 50)));
		Preview->SetPreviewCamera(2.f, FVector2D(8, 20));
		Tick(.1f);
		TestTrue(TEXT("Effects stay anchored after zoom and pan"), FX->GetRelativeLocation().Equals(FVector(0, -17, 45)));
		if (FApp::CanEverRender())
		{
			TestTrue(TEXT("Field follows pan and zoom"), Vectors->GetComponentTransform().Equals(Camera->GetComponentTransform()) &&
				Vectors->FOVAngle == Camera->FOVAngle);
		}
		Preview->BindPreviewEffect(FX, 99);
		Tick(.1f);
		TestFalse(TEXT("A missing anchor clears the old effect"), Camera->ShowOnlyComponents.Contains(FX));
		TestTrue(TEXT("A missing anchor also clears the field list"), Vectors->ShowOnlyComponents.IsEmpty());
		Preview->UnbindPreviewEffect(FX);
		Preview->BindPreviewEffect(FX, 43);
		Tick(.1f);
		TestTrue(TEXT("Rebinding starts with ordinary colour only"), Vectors->ShowOnlyComponents.IsEmpty());
		Preview->UnbindPreviewEffect(FX);
		TestTrue(TEXT("Unbinding restores game state"), FX->GetRelativeLocation().Equals(Original) && !FX->bVisibleInSceneCaptureOnly);
		FX->DestroyComponent();
	}
	else
	{
		AddInfo(TEXT("Niagara component checks skipped because this project did not load Niagara."));
	}

	const int64 PriorCaptures = Preview->GetCaptureCount();
	Preview->BindPreviewImage(View, 404);
	Preview->RefreshPreview();
	Tick(.1f);
	TestEqual(TEXT("An absent image stops capture work"), Preview->GetCaptureCount(), PriorCaptures);
	Panel->UnregisterComponent();
	Preview->StopPreview();
	TestNull(TEXT("Stopping releases the field"), Preview->GetPreviewRefractionTexture());
	TestNull(TEXT("A stopped preview refuses a new field"), Preview->EnablePreviewRefraction());
	TestEqual(TEXT("The preview releases its key"), FVaCuusTextureRegistry::GetNumEntries_GameThread(), OriginalCount);
	TestTrue(TEXT("Can start again"), Preview->StartPreview(Key, Size));
	auto* Replacement = NewObject<UTextureRenderTarget2D>(Owner);
	Replacement->InitCustomFormat(64, 64, PF_B8G8R8A8, true);
	TestTrue(TEXT("Registry permits a deliberate owner change"), FVaCuusTextureRegistry::RegisterTexture(Key, Replacement));
	Preview->UnregisterComponent();
	TestTrue(TEXT("The old producer cannot remove a new owner's key"), FVaCuusTextureRegistry::IsRegisteredTexture(Key, Replacement));
	FVaCuusTextureRegistry::UnregisterTexture(Key);
	TestTrue(TEXT("Teardown"), RunFrames(*Thread, 2));
	FlushRenderingCommands();
	return true;
}

#if WITH_EDITOR
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusSceneCharacterTest, "VaCuus.Scene.Character",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusSceneCharacterTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusWorldComponentTest;
	if (!SuiteViable(*this)) return true;
	FWorldFixture Fixture;
	if (!Fixture.Init(*this)) return false;
	UWorld* World = Fixture.GetWorld();
	const TCHAR* BodyPath = TEXT("/Engine/Tutorial/SubEditors/TutorialAssets/Character/TutorialTPP.TutorialTPP");
	const TCHAR* ClipPath = TEXT("/Engine/Tutorial/SubEditors/TutorialAssets/Character/Tutorial_Walk_Fwd.Tutorial_Walk_Fwd");
	USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, BodyPath);
	UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, ClipPath);
	auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (!TestNotNull(TEXT("Engine tutorial skeletal mesh"), Body) || !TestNotNull(TEXT("Walk clip"), Clip) ||
		!TestNotNull(TEXT("First equipment"), Cube) || !TestNotNull(TEXT("Second equipment"), Sphere)) return false;
	UObject* Inputs[] = {Body, Clip, Cube, Sphere};
	FAssetCompilingManager::Get().FinishCompilationForObjects(Inputs);

	AActor* Owner = World->SpawnActor<AActor>();
	auto* Preview = NewObject<UVaCuusScenePreviewComponent>(Owner);
	Owner->SetRootComponent(Preview);
	Preview->RegisterComponent();
	const float Duration = Clip->GetPlayLength();
	const FString Key(TEXT("character-automation"));
	TestTrue(TEXT("Character can be configured before starting"), Preview->SetPreviewCharacter(Body, Clip, true, 1));
	if (!TestTrue(TEXT("Start a live portrait"), Preview->StartPreview(Key, FIntPoint(128, 128)))) return false;
	ON_SCOPE_EXIT
	{
		Preview->UnregisterComponent();
		FlushRenderingCommands();
	};
	auto* Subject = Preview->GetPreviewCharacterComponent();
	auto* Camera = Preview->GetPreviewCameraComponent();
	if (!TestNotNull(TEXT("Registered skinned component"), Subject) || !TestNotNull(TEXT("Portrait camera"), Camera)) return false;
	Preview->MaxFramesPerSecond = 0;
	auto Tick = [Preview](float Seconds)
	{
		Preview->TickComponent(Seconds, LEVELTICK_All, &Preview->PrimaryComponentTick);
	};
	Tick(0);
	TestTrue(TEXT("Animation is sampled by the preview clock"), Preview->IsPreviewAnimationPlaying() &&
		!Subject->IsComponentTickEnabled() && Subject->GetSingleNodeInstance() &&
		Subject->GetSingleNodeInstance()->GetCurrentAsset() == Clip);
#if !UE_VERSION_OLDER_THAN(5, 8, 0)
	TestTrue(TEXT("The preview suppresses gameplay notify dispatch"), Subject->bSuppressNotifyEventDispatch);
#endif
	TestTrue(TEXT("Character cannot interfere with the game camera or collisions"),
		Subject->bVisibleInSceneCaptureOnly && Subject->GetCollisionEnabled() == ECollisionEnabled::NoCollision &&
		Camera->ShowOnlyComponents.Contains(Subject));
	const FName Slot(TEXT("badge"));
	const FName Hand(TEXT("hand_r"));
	const FTransform Fit(FQuat::Identity, FVector(0, 0, 2), FVector(.1));
	if (!TestTrue(TEXT("Equipment attaches to an actual bone"), Preview->SetPreviewEquipment(Slot, Cube, Hand, Fit))) return false;
	auto* Badge = Preview->GetPreviewEquipment(Slot);
	if (!TestNotNull(TEXT("Equipped object"), Badge)) return false;
	TestTrue(TEXT("The subject owns the attachment transform"), Badge->GetAttachParent() == Subject &&
		Badge->GetAttachSocketName() == Hand && Badge->GetRelativeTransform().Equals(Fit) &&
		Camera->ShowOnlyComponents.Contains(Badge) && Badge->bVisibleInSceneCaptureOnly);
	const FTransform StartHand = Subject->GetSocketTransform(Hand);
	const FTransform StartBadge = Badge->GetComponentTransform();
	Tick(Duration * .33f);
	TestFalse(TEXT("The sampled pose changes the actual hand bone"), Subject->GetSocketTransform(Hand).Equals(StartHand, .001f));
	TestFalse(TEXT("The accessory follows the animated hand"), StartBadge.Equals(Badge->GetComponentTransform(), .001f));
	TestTrue(TEXT("Playback advances at the requested rate"), FMath::IsNearlyEqual(Subject->GetPosition(), Duration * .33f, .001f));
	TestFalse(TEXT("A missing socket is refused"), Preview->SetPreviewEquipment(Slot, Sphere, TEXT("absent-socket"), Fit));
	TestTrue(TEXT("A failed swap preserves the old item"), Preview->GetPreviewEquipment(Slot) == Badge);
	TestTrue(TEXT("Replace by slot"), Preview->SetPreviewEquipment(Slot, Sphere, Hand, Fit));
	TestTrue(TEXT("Only the replacement survives"), Preview->GetPreviewEquipment(Slot)->GetStaticMesh() == Sphere &&
		!IsValid(Badge) && Camera->ShowOnlyComponents.Num() == 3);

	Preview->SetPreviewAnimationPaused(true);
	Preview->SeekPreviewAnimation(Duration * .7f);
	Tick(.1f);
	TestTrue(TEXT("Seek applies while paused"), FMath::IsNearlyEqual(Subject->GetPosition(), Duration * .7f, .001f));
	const auto PausedCaptures = Preview->GetCaptureCount();
	Tick(.25f);
	TestEqual(TEXT("An idle pose needs no new capture"), Preview->GetCaptureCount(), PausedCaptures);
	Preview->SetPreviewAnimationPaused(false);
	Tick(Duration * .55f);
	TestTrue(TEXT("Loop preserves the remainder"), FMath::IsNearlyEqual(Subject->GetPosition(), Duration * .25f, .001f));
	TestTrue(TEXT("Change to one-shot playback"), Preview->PlayPreviewAnimation(Clip, false, 2.f));
	Tick(Duration * .6f);
	TestTrue(TEXT("One-shot holds its last frame"), !Preview->IsPreviewAnimationPlaying() &&
		FMath::IsNearlyEqual(Preview->GetPreviewAnimationTime(), Duration, .001f));
	TestFalse(TEXT("Invalid playback rate rejected"), Preview->PlayPreviewAnimation(Clip, false, -1));
	TestFalse(TEXT("A missing character cannot replace the subject"), Preview->SetPreviewCharacter(nullptr));
	TestTrue(TEXT("An invalid swap preserves the current subject"), Preview->GetPreviewCharacterComponent() == Subject);
	TestTrue(TEXT("A null animation requests the reference pose"), Preview->PlayPreviewAnimation(nullptr));
	Tick(.05f);
	TestTrue(TEXT("The reference pose keeps its equipment and has no clip"),
		!Preview->IsPreviewAnimationPlaying() && Subject->GetSingleNodeInstance() &&
		!Subject->GetSingleNodeInstance()->GetCurrentAsset() &&
		Preview->GetPreviewEquipment(Slot) != nullptr);
	TestTrue(TEXT("The player can explicitly clear a slot"),
		Preview->SetPreviewEquipment(Slot, nullptr, NAME_None, FTransform::Identity) &&
		!Preview->GetPreviewEquipment(Slot) && Camera->ShowOnlyComponents.Num() == 2);
	TestTrue(TEXT("Another item can attach at the subject root"),
		Preview->SetPreviewEquipment(Slot, Cube, NAME_None, Fit));
	Preview->SetPreviewCamera(2.f, FVector2D(8, 24));
	Preview->RotatePreview(20, 10);
	Tick(.1f);
	TestTrue(TEXT("Zoom changes the real projection and pan moves the camera"), Camera->FOVAngle < 20 &&
		Camera->GetRelativeLocation().Equals(FVector(-300, 8, 24)));
	TestTrue(TEXT("Rotation applies to the character too"), Subject->GetRelativeRotation().Equals(FRotator(10, 20, 0)));
	Preview->SetPreviewMesh(Cube);
	TestTrue(TEXT("A static item retires the character and the entire loadout"), !Preview->GetPreviewCharacterComponent() &&
		!Preview->GetPreviewEquipment(Slot) && Camera->ShowOnlyComponents.Num() == 1 && !IsValid(Subject));
	TestTrue(TEXT("The image key stays stable across a character switch"),
		FVaCuusTextureRegistry::IsRegisteredTexture(Key, Preview->GetPreviewTexture()));
	return true;
}
#endif

#if !UE_BUILD_SHIPPING
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusVaultTest, "VaCuus.Scene.Vault",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusVaultTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusWorldComponentTest;
	if (!SuiteViable(*this)) return true;
	FVaCuusModule& Module = FVaCuusModule::Get();
	auto* Thread = Module.GetOrStartUIThread();
	if (!TestNotNull(TEXT("UI thread"), Thread)) return false;
	ON_SCOPE_EXIT { Module.StopUIThread(); };
	FWorldFixture Fixture;
	if (!Fixture.Init(*this)) return false;
	UWorld* World = Fixture.GetWorld();
	auto* Panel = NewObject<UVaCuusWorldComponent>(World->SpawnActor<AActor>());
	Panel->DrawSize = FIntPoint(800, 450);
	Panel->bGenerateMips = false;
	Panel->RegisterComponentWithWorld(World);
	UVaCuusView* View = Panel->GetView();
	if (!TestNotNull(TEXT("View"), View)) return false;
	AActor* Owner = UVaCuusVaultPreview::Spawn(World, View);
	if (!TestNotNull(TEXT("Built the chest from the shipped model data"), Owner)) return false;
	ON_SCOPE_EXIT
	{
		Owner->Destroy();
		Panel->UnregisterComponent();
		RunFrames(*Thread, 2);
		FlushRenderingCommands();
	};
	auto* Vault = Owner->FindComponentByClass<UVaCuusVaultPreview>();
	if (!TestNotNull(TEXT("Live vault"), Vault)) return false;
	auto* Camera = Vault->GetPreviewCameraComponent();
	if (!TestNotNull(TEXT("Studio camera"), Camera)) return false;
	TestTrue(TEXT("Studio has a private world"), Camera->GetWorld() != World && Camera->GetWorld()->IsPreviewWorld());
	TestTrue(TEXT("Only the preview advances its world"), !Camera->GetWorld()->ShouldTick());
	auto* Lid = Vault->GetPreviewEquipment(TEXT("lid"));
	auto* Prize = Vault->GetPreviewEquipment(TEXT("prize"));
	auto* Glass = Vault->GetPreviewEquipment(TEXT("glass"));
	if (!TestNotNull(TEXT("Hinged lid"), Lid) || !TestNotNull(TEXT("Relic"), Prize) ||
		!TestNotNull(TEXT("Glass shell"), Glass)) return false;
	const bool bRender = FApp::CanEverRender() && !GUsingNullRHI;
	if (bRender)
	{
		Lid->GetMaterial(0)->EnsureIsComplete();
		Glass->GetMaterial(0)->EnsureIsComplete();
	}
	View->LoadDocument(TEXT("Features/vault.rml"));
	if (!TestTrue(TEXT("Reward screen layout"), RunFrames(*Thread, 3))) return false;
	View->PollStatus();
	const auto Tick = [&](float Seconds)
	{
		++GFrameCounter;
		if (Vault->IsComponentTickEnabled()) Vault->TickComponent(Seconds, LEVELTICK_All, &Vault->PrimaryComponentTick);
		return RunFrames(*Thread, 2);
	};
	const auto Send = [View](const FString& Key, bool bValue)
	{
		TArray<FVaCuusJsKeyValue> Payload;
		auto& Field = Payload.AddDefaulted_GetRef();
		Field.Key = Key;
		Field.Value = FVaCuusJsValue::MakeBool(bValue);
		View->OnJsEvent.Broadcast(TEXT("vault"), Payload);
	};
	Tick(.6f);
	const int64 Rest = Vault->GetCaptureCount();
	if (!TestTrue(TEXT("Measured preview captured"), Rest > 0)) return false;
	Tick(.1f);
	TestEqual(TEXT("Closed chest sleeps"), Vault->GetCaptureCount(), Rest);
	TestFalse(TEXT("Prize initially hidden"), Prize->IsVisible());
#if WITH_EDITOR
	if (bRender)
	{
		auto* Body = Vault->GetPreviewEquipment(TEXT("chest"));
		if (!TestNotNull(TEXT("Studio body"), Body)) return false;
		TestTrue(TEXT("Housing and lid use Default Lit"), Body->GetMaterial(0)->GetShadingModels().HasShadingModel(MSM_DefaultLit) &&
			Lid->GetMaterial(0)->GetShadingModels().HasShadingModel(MSM_DefaultLit));
		auto* Target = Vault->GetPreviewTexture()->GameThread_GetRenderTargetResource();
		TArray<FFloat16Color> Base, Sample;
		if (!TestTrue(TEXT("Read the closed studio"), Target->ReadFloat16Pixels(Base) && Base.Num() > 0)) return false;
		auto* LampOwner = World->SpawnActor<AActor>();
		auto* Lamp = NewObject<UPointLightComponent>(LampOwner);
		LampOwner->SetRootComponent(Lamp);
		Lamp->SetMobility(EComponentMobility::Movable);
		Lamp->SetCastShadows(false);
		Lamp->SetWorldLocation(Camera->GetComponentLocation() + FVector(80, 0, 180));
		Lamp->SetAttenuationRadius(3500);
		Lamp->SetLightColor(FLinearColor(1.f, .025f, .005f), false);
		Lamp->SetIntensityUnits(ELightUnits::Candelas);
		Lamp->SetIntensity(8500.f);
		Lamp->RegisterComponent();
		World->SendAllEndOfFrameUpdates();
		Vault->RefreshPreview();
		Tick(.016f);
		TestEqual(TEXT("Forced a fresh exposure under the game light"), Vault->GetCaptureCount(), Rest + 1);
		if (!Target->ReadFloat16Pixels(Sample) || Sample.Num() != Base.Num()) return false;
		auto CountChanges = [&]()
		{
			int32 Count = 0;
			for (int32 I = 0; I < Base.Num(); ++I)
			{
				if (FMemory::Memcmp(&Base[I], &Sample[I], sizeof(FFloat16Color))) ++Count;
			}
			return Count;
		};
		const int32 FromWorld = CountChanges();
		TestEqual(TEXT("Game light changes zero pixels on the studio target"), FromWorld, 0);
		LampOwner->Destroy();
		const auto Original = Vault->StudioLighting;
		auto Warm = Original;
		Warm.KeyColor = FLinearColor(1.f, .12f, .02f);
		Warm.KeyRotation = FRotator(-10, -5, 0);
		Warm.KeyIntensity = 9.f;
		Vault->SetStudioLighting(Warm);
		Tick(.016f);
		if (!Target->ReadFloat16Pixels(Sample) || Sample.Num() != Base.Num()) return false;
		const int32 FromStudio = CountChanges();
		TestTrue(TEXT("A studio light relights the PBR surfaces"), FromStudio > 10000);
		AddInfo(FString::Printf(TEXT("Changed HDR pixels: game light %d, studio light %d"), FromWorld, FromStudio));
		Vault->SetStudioLighting(Original);
		Tick(.016f);
	}
#endif
	auto SelectLight = [View](int32 Index)
	{
		TArray<FVaCuusJsKeyValue> Payload;
		auto& Field = Payload.AddDefaulted_GetRef();
		Field.Key = TEXT("light");
		Field.Value = FVaCuusJsValue::MakeNumber(Index);
		View->OnJsEvent.Broadcast(TEXT("vault"), Payload);
	};
	const auto Neutral = Vault->StudioLighting.KeyColor;
	SelectLight(1);
	Tick(.2f);
	const auto During = Vault->StudioLighting.KeyColor;
	TestTrue(TEXT("Amber fades in on a closed chest"), During.G < Neutral.G && During.G > .32f);
	SelectLight(2);
	TestTrue(TEXT("Interrupted fade starts at the displayed light"), Vault->StudioLighting.KeyColor.Equals(During));
	Tick(.85f);
	TestEqual(TEXT("Second choice wins"), Vault->StudioLighting.KeyColor.R, .16f);
	const auto Settled = Vault->GetCaptureCount();
	Tick(.1f);
	TestEqual(TEXT("Settled lighting returns to idle"), Vault->GetCaptureCount(), Settled);
	Send(TEXT("inspect"), true);
	Tick(.55f);
	TestFalse(TEXT("Lid swings about the back edge"), Lid->GetRelativeTransform().Equals(FTransform::Identity));
	Tick(.5f);
	Tick(.3f);
	TestTrue(TEXT("Prize emerges under glass"), Prize->IsVisible() && Glass->IsVisible() && Prize->GetRelativeLocation().Z > 20);
	TInlineComponentArray<UFXSystemComponent*> Systems(Camera->GetOwner());
	if (FindObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraComponent")) &&
		FPackageName::DoesPackageExist(TEXT("/Niagara/DefaultAssets/Templates/Systems/SimpleExplosion")))
	{
		TestTrue(TEXT("Niagara runs in the studio"), !Systems.IsEmpty() && Systems[0]->GetWorld() == Camera->GetWorld());
	}
	for (auto* System : Systems)
	{
		TestTrue(TEXT("Particle system only draws in the preview"), System->bVisibleInSceneCaptureOnly &&
			Camera->ShowOnlyComponents.Contains(System));
	}
	const int64 Held = Vault->GetCaptureCount();
	Tick(.25f);
	TestEqual(TEXT("Inspection holds a single capture"), Vault->GetCaptureCount(), Held);
	SelectLight(0);
	Tick(.15f);
	TestTrue(TEXT("Lighting fades even on a held burst"), Vault->StudioLighting.KeyColor.R > .16f &&
		Vault->StudioLighting.KeyColor.R < Neutral.R);
	Send(TEXT("hide"), true);
	const int64 PausedLight = Vault->GetCaptureCount();
	Tick(.8f);
	TestEqual(TEXT("Hidden inspection pauses the lighting transition"), Vault->GetCaptureCount(), PausedLight);
	Send(TEXT("hide"), false);
	Tick(.8f);
	TestTrue(TEXT("Studio finishes relighting the paused frame"), Vault->StudioLighting.KeyColor.Equals(Neutral));
	TestFalse(TEXT("Inspection goes back to sleep"), Vault->IsComponentTickEnabled());
	// Freeze the same Niagara simulation for a comparison instead of comparing
	// two separately randomized bursts.
	Send(TEXT("fx"), false);
	Tick(.01f);
	for (auto* System : Systems)
	{
		TestFalse(TEXT("Particle comparison hides the paused emitter"), System->IsVisible());
	}
	Send(TEXT("fx"), true);
	Tick(.01f);
	for (auto* System : Systems)
	{
		TestTrue(TEXT("Comparison restores the same emitter"), System->IsVisible());
	}
	const int64 Compared = Vault->GetCaptureCount();
	Tick(.1f);
	TestEqual(TEXT("Comparison returns to idle"), Vault->GetCaptureCount(), Compared);
	Send(TEXT("inspect"), false);
	Tick(1.f / 144.f);
	TestEqual(TEXT("Resume captures on the very next tick"), Vault->GetCaptureCount(), Compared + 1);
	Tick(4.1f);
	const int64 End = Vault->GetCaptureCount();
	Tick(.2f);
	TestEqual(TEXT("Finished effects release the capture"), Vault->GetCaptureCount(), End);
	for (auto* System : Systems)
	{
		TestFalse(TEXT("No expired effect in the capture"), Camera->ShowOnlyComponents.Contains(System));
	}
	Send(TEXT("fx"), false);
	Send(TEXT("plasma"), false);
	Send(TEXT("open"), true);
	Tick(.6f);
	Tick(.5f);
	Tick(.3f);
	for (auto* System : Systems)
	{
		TestFalse(TEXT("Replay respects disabled Niagara"), Camera->ShowOnlyComponents.Contains(System));
	}
	if (bRender)
	{
		TArray<FFloat16Color> Pixels;
		auto* Source = Vault->GetPreviewTexture()->GameThread_GetRenderTargetResource();
		if (!TestTrue(TEXT("Chest readback"), Source->ReadFloat16Pixels(Pixels))) return false;
		int32 Partial = 0;
		for (const auto& Pixel : Pixels)
		{
			const float Transmission = Pixel.A.GetFloat();
			Partial += Transmission > .05f && Transmission < .95f;
		}
		TestTrue(TEXT("Glass has partial opacity even with the burst disabled"), Partial > 1000);
		TestTrue(TEXT("Background remains transparent"), Pixels[0].A.GetFloat() > .99f);
	}
	Send(TEXT("open"), false);
	Tick(.01f);
	TestTrue(TEXT("Close restores the hinge and hides the prize"), Lid->GetRelativeTransform().Equals(FTransform::Identity)
		&& !Prize->IsVisible() && !Glass->IsVisible());
#if WITH_EDITOR
	if (bRender && !Systems.IsEmpty())
	{
		using namespace VaCuusWorldMipsGPU;
		auto* Field = Vault->GetPreviewRefractionTexture();
		if (!TestNotNull(TEXT("Vault supplies its field through the public API"), Field)) return false;
		const auto* Filter = Cast<UMaterialInstanceDynamic>(
			FVaCuusStyleRegistry::GetRegisteredMaterialForTest_GameThread(TEXT("vault-lens")));
		if (!TestNotNull(TEXT("Vault registered a dynamic filter"), Filter)) return false;

		// Reuse the material on an ordinary preview with a different aspect ratio.
		auto* Peer = NewObject<UVaCuusScenePreviewComponent>(Owner);
		Peer->bIsolatedStudio = false;
		Peer->RegisterComponent();
		if (!TestTrue(TEXT("Start a second preview"), Peer->StartPreview(TEXT("field-peer"), {121, 80}))) return false;
		auto* Other = Peer->EnablePreviewRefraction();
		if (!TestNotNull(TEXT("Second preview has its own field"), Other)) return false;
		TestTrue(TEXT("Round up each dimension"), Other->SizeX == 31 && Other->SizeY == 20 && Field != Other);
		TestNull(TEXT("A missing input cannot claim a key"), Peer->RegisterPreviewRefractionFilter(
			TEXT("field-filter"), Filter->Parent, TEXT("MissingTexture")));
		auto* Material = Peer->RegisterPreviewRefractionFilter(TEXT("field-filter"), Filter->Parent);
		if (!TestNotNull(TEXT("Register the same graph with a different field"), Material)) return false;
		UTexture* Bound = nullptr;
		const FHashedMaterialParameterInfo Slot(FName(TEXT("NiagaraOffsets")));
		TestTrue(TEXT("The sibling samples its own field"), Material->GetTextureParameterValue(Slot, Bound) && Bound == Other);
		TestTrue(TEXT("Vault retains its own field"), Filter->GetTextureParameterValue(Slot, Bound) && Bound == Field);
		Peer->StopPreview();
		TestNull(TEXT("Stop removes just this key"), FVaCuusStyleRegistry::GetRegisteredMaterialForTest_GameThread(TEXT("field-filter")));
		Peer->DestroyComponent();

		// Isolate the same UI filter from the moving conveyor and foreground
		// chest. A displaced edge must come from the RML layer itself.
		const FString Callbacks = Thread->HasScriptHost() ? TEXT("<script>vacuus.vaultReady=function(){};"
			"vacuus.showRelic=function(){};</script>") : TEXT("");
		View->LoadDocumentFromMemory(FString::Printf(TEXT("<rml><head>%s<style>body{display:block;width:800px;height:450px;}"
			"div{display:block;width:800px;height:450px;filter:material(vault-lens);"
			"decorator:repeating-linear-gradient(90deg,#112244 0px,#112244 12px,#ffffff 12px,#ffffff 24px);}"
			"</style></head><body><div vacuus-measure=\"47\"/></body></rml>"), *Callbacks));
		if (!RunFrames(*Thread, 3)) return false;
		View->PollStatus();
		Send(TEXT("inspect"), true);
		// Niagara's looping wave lives for one second. Step the reveal at game
		// cadence so its first particle is still alive at the inspection pose.
		for (int32 Frame = 0; Frame < 80; ++Frame) Tick(1.f / 60.f);
		auto ReadLayer = [&]()
		{
			Tick(.01f);
			FMipReadback Pixels;
			auto* Resource = Panel->GetRenderTarget()->GameThread_GetRenderTargetResource();
			ENQUEUE_RENDER_COMMAND(VaCuusVaultLayerReadback)([&Pixels, Resource](FRHICommandListImmediate& RHICmdList)
			{
				Pixels = ReadMip(RHICmdList, Resource->GetRenderTargetTexture(), 0);
			});
			FlushRenderingCommands();
			return Pixels;
		};
		const int64 Paused = Vault->GetCaptureCount();
		auto CountOffsets = [Field]()
		{
			TArray<FFloat16Color> Data;
			if (!Field->GameThread_GetRenderTargetResource()->ReadFloat16Pixels(Data)) return -1;
			int32 Count = 0;
			for (const auto& Pixel : Data)
			{
				if (FMath::Abs(Pixel.R.GetFloat() - Pixel.B.GetFloat()) > .001f ||
					FMath::Abs(Pixel.G.GetFloat() - Pixel.B.GetFloat()) > .001f) ++Count;
			}
			return Count;
		};
		const auto Bent = ReadLayer();
		const int32 Written = CountOffsets();
		AddInfo(FString::Printf(TEXT("Niagara wrote %d displacement texels"), Written));
		TestTrue(TEXT("The field contains particle displacements"), Written > 0);
		Send(TEXT("refraction"), false);
		const auto Straight = ReadLayer();
		if (!TestTrue(TEXT("Read both UI layers"), Bent.bRead && Straight.bRead && Bent.Size == Panel->DrawSize &&
			Straight.Size == Panel->DrawSize)) return false;
		int32 Changed = 0, Outside = 0;
		for (int32 Y = 0; Y < 450; ++Y)
		{
			for (int32 X = 0; X < 800; ++X)
			{
				if (FMath::Abs(int32(Bent.At(X,Y).R) - int32(Straight.At(X,Y).R)) < 32) continue;
				if (X < 335) ++Outside;
				else ++Changed;
			}
		}
		TestTrue(TEXT("Niagara displaces the background under the shard"), Changed > 1000);
		TestEqual(TEXT("Distant controls are untouched"), Outside, 0);
		TestEqual(TEXT("One redraw updates native refraction on a held frame"), Vault->GetCaptureCount(), Paused + 1);
		// The paused Niagara simulation must still refract the lid when only
		// its external UI contribution is removed.
		Send(TEXT("refraction"), true);
		ReadLayer();
		for (auto* System : Systems)
		{
			TestTrue(TEXT("Deselect an active emitter"), Vault->SetPreviewEffectRefraction(System, false));
		}
		Vault->SetComponentTickEnabled(true);
		const auto Deselected = ReadLayer();
		if (!TestTrue(TEXT("Read layer after removing emitters"), Deselected.bRead && Deselected.Size == Straight.Size)) return false;
		TestTrue(TEXT("Per-effect exclusion preserves native refraction"), Camera->ShowFlags.Refraction);
		TestEqual(TEXT("Cleared the field after the last opt-out"), CountOffsets(), 0);
		TestTrue(TEXT("No stale displacement after last opt-out"), Deselected.Pixels == Straight.Pixels);
		for (auto* System : Systems)
		{
			TestTrue(TEXT("Select the held emitter again"), Vault->SetPreviewEffectRefraction(System));
		}
		Vault->SetComponentTickEnabled(true);
		const auto Restored = ReadLayer();
		TestTrue(TEXT("Re-selecting restores distortion"), Restored.bRead && Restored.Pixels != Straight.Pixels);
		// Leave both effect switches on. Suppress the actual Niagara renderers
		// so an independent screen-space distortion would fail this check.
		for (auto* System : Systems) System->SetVisibility(false);
		Vault->SetComponentTickEnabled(true);
		const auto WithoutParticles = ReadLayer();
		if (!TestTrue(TEXT("Read layer with no particles"), WithoutParticles.bRead && WithoutParticles.Size == Straight.Size)) return false;
		int32 Residual = 0;
		for (int32 Y = 0; Y < 450; ++Y)
		{
			for (int32 X = 0; X < 800; ++X)
			{
				if (FMath::Abs(int32(WithoutParticles.At(X,Y).R) - int32(Straight.At(X,Y).R)) >= 32) ++Residual;
			}
		}
		AddInfo(FString::Printf(TEXT("Niagara displaced %d stripe pixels, %d without particles"), Changed, Residual));
		TestEqual(TEXT("No independent lens survives disabling Niagara"), Residual, 0);
	}
#endif
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusSceneScoutTest, "VaCuus.Scene.Basecamp",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusSceneScoutTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusWorldComponentTest;
	using namespace VaCuusWorldMipsGPU;
	if (!SuiteViable(*this)) return true;
	FVaCuusModule& Module = FVaCuusModule::Get();
	auto* Thread = Module.GetOrStartUIThread();
	if (!TestNotNull(TEXT("UI thread"), Thread)) return false;
	ON_SCOPE_EXIT { Module.StopUIThread(); };
	FWorldFixture Fixture;
	if (!Fixture.Init(*this)) return false;
	UWorld* World = Fixture.GetWorld();
	auto* Panel = NewObject<UVaCuusWorldComponent>(World->SpawnActor<AActor>());
	Panel->DrawSize = FIntPoint(128, 128);
	Panel->bGenerateMips = false;
	Panel->RegisterComponentWithWorld(World);
	UVaCuusView* View = Panel->GetView();
	if (!TestNotNull(TEXT("View"), View)) return false;
	AActor* Owner = VaCuusBasecamp::SpawnHero(World, View);
	if (!TestNotNull(TEXT("Built the scout from the shipped model data"), Owner)) return false;
	ON_SCOPE_EXIT
	{
		Owner->Destroy();
		Panel->UnregisterComponent();
		RunFrames(*Thread, 2);
		FlushRenderingCommands();
	};
	auto* Hero = Owner->FindComponentByClass<UVaCuusBasecampHero>();
	if (!TestNotNull(TEXT("Live scout"), Hero)) return false;
	if (FApp::CanEverRender() && !GUsingNullRHI)
	{
		auto* Jacket = Hero->GetPreviewEquipment(TEXT("torso"));
		UMaterialInterface* Material = Jacket ? Jacket->GetMaterial(0) : nullptr;
		if (!TestNotNull(TEXT("Baked color material"), Material)) return false;
		// In this synchronous fixture no editor tick can finish an on-demand
		// shader before the readback (MaterialInterface.cpp:2637-2650).
		Material->EnsureIsComplete();
	}
	// Match the live command. The first draw must see an already registered texture.
	const FString Ready = Thread->HasScriptHost() ? TEXT("<script>vacuus.basecampReady=function(){};</script>") : TEXT("");
	View->LoadDocumentFromMemory(FString::Printf(TEXT("<rml><head>%s<style>body,img{display:block;width:128px;height:128px;}")
		TEXT("</style></head><body><img vacuus-measure=\"73\" src=\"unreal://vacuus-scout\"/></body></rml>"), *Ready));
	if (!TestTrue(TEXT("Initial layout"), RunFrames(*Thread, 3))) return false;
	View->PollStatus();
	const auto Tick = [&](float Seconds)
	{
		++GFrameCounter;
		Hero->TickComponent(Seconds, LEVELTICK_All, &Hero->PrimaryComponentTick);
		return RunFrames(*Thread, 2);
	};
	if (!TestTrue(TEXT("First capture"), Tick(.1f))) return false;
	const FName Head(TEXT("head"));
	const FName Pack(TEXT("pack"));
	const FName Goggles(TEXT("goggles"));
	if (!TestNotNull(TEXT("Head mesh"), Hero->GetPreviewEquipment(Head)) ||
		!TestNotNull(TEXT("Pack mesh"), Hero->GetPreviewEquipment(Pack)) ||
		!TestNotNull(TEXT("Goggles mesh"), Hero->GetPreviewEquipment(Goggles))) return false;
	const FTransform Rest = Hero->GetPreviewEquipment(Head)->GetRelativeTransform();
	Tick(.48f);
	TestFalse(TEXT("The head moves independently of the feet"), Rest.Equals(
		Hero->GetPreviewEquipment(Head)->GetRelativeTransform(), .001f));
	TestTrue(TEXT("No skating"), Hero->GetPreviewEquipment(TEXT("boots"))->GetRelativeTransform().Equals(FTransform::Identity));
	UStaticMesh* InitialPack = Hero->GetPreviewEquipment(Pack)->GetStaticMesh();
	UStaticMesh* InitialGoggles = Hero->GetPreviewEquipment(Goggles)->GetStaticMesh();
	TestTrue(TEXT("Render-only gear opts out of triangle collision cooking"), InitialPack &&
		InitialPack->GetBodySetup() && InitialPack->GetBodySetup()->bNeverNeedsCookedCollisionData);
	auto Send = [View](FName Name, const FString& Key, double Number)
	{
		TArray<FVaCuusJsKeyValue> Payload;
		auto& Field = Payload.AddDefaulted_GetRef();
		Field.Key = Key;
		Field.Value = FVaCuusJsValue::MakeNumber(Number);
		View->OnJsEvent.Broadcast(Name, Payload);
	};
	const auto Read = [&]()
	{
		FMipReadback Pixels;
		if (FApp::CanEverRender() && !GUsingNullRHI)
		{
			auto* Resource = Panel->GetRenderTarget()->GameThread_GetRenderTargetResource();
			ENQUEUE_RENDER_COMMAND(VaCuusScoutPixels)([&Pixels, Resource](FRHICommandListImmediate& RHICmdList)
			{
				if (Resource && Resource->GetRenderTargetTexture())
				{
					Pixels = ReadMip(RHICmdList, Resource->GetRenderTargetTexture(), 0);
				}
			});
			FlushRenderingCommands();
		}
		return Pixels;
	};
	const FMipReadback Orange = Read();
	const auto FirstPublished = View->GetFramesPublished();
	Send(TEXT("outfit"), TEXT("index"), 1);
	TestEqual(TEXT("The inventory event selects Icebreaker"), Hero->GetOutfitIndex(), 1);
	Tick(.1f);
	TestTrue(TEXT("Backpack and goggles both changed"), Hero->GetPreviewEquipment(Pack)->GetStaticMesh() != InitialPack &&
		Hero->GetPreviewEquipment(Goggles)->GetStaticMesh() != InitialGoggles);
	TestTrue(TEXT("New outfit reaches the UI thread"), View->GetFramesPublished() > FirstPublished);
	const FMipReadback Blue = Read();
	if (FApp::CanEverRender() && !GUsingNullRHI)
	{
		if (!TestTrue(TEXT("Read both UI surfaces"), Orange.bRead && Blue.bRead)) return false;
		int32 Sunburst = 0, Icebreaker = 0, Changed = 0, Opaque = 0;
		int32 FineCoverage = 0;
		for (int32 I = 0; I < Orange.Pixels.Num(); ++I)
		{
			const FColor A = Orange.Pixels[I], B = Blue.Pixels[I];
			const bool bWarm = A.A > 240 && A.R > A.B + 40;
			const bool bCold = B.A > 240 && B.B > B.R + 40;
			Sunburst += bWarm;
			Icebreaker += bCold;
			Changed += bWarm && bCold;
			Opaque += B.A > 240;
			// At exactly 8:1 a single bilinear sample of this opaque mesh can
			// only cover 0, 1/4, 1/2, 3/4 or all of a pixel. Look for an actual
			// intermediate edge coverage after the scene downsample.
			const int32 Remainder = A.A % 64;
			FineCoverage += Remainder > 8 && Remainder < 56;
		}
		AddInfo(FString::Printf(TEXT("Scout coverage %d, opaque %d, orange %d, blue %d, orange to blue %d, chest %s to %s"),
			FineCoverage, Opaque, Sunburst, Icebreaker, Changed,
			*Orange.At(61, 59).ToString(), *Blue.At(61, 59).ToString()));
		TestTrue(TEXT("An outfit swap recolors the actual jacket in UI pixels"), Changed > 100);
		TestTrue(TEXT("Capture keeps the portrait corners clear"), Blue.At(1,1).A < 8);
		TestTrue(TEXT("Reduced portrait retains subpixel silhouette coverage"), FineCoverage > 24);
	}
	Send(TEXT("outfit"), TEXT("index"), 2);
	TestEqual(TEXT("Afterglow is available"), Hero->GetOutfitIndex(), 2);
	Send(TEXT("outfit"), TEXT("index"), 0.5);
	TestEqual(TEXT("Fractional indexes cannot select an outfit"), Hero->GetOutfitIndex(), 2);
	Send(TEXT("inspect"), TEXT("yaw"), -42);
	TestTrue(TEXT("Inspection rotates the full outfit"), FMath::IsNearlyEqual(Hero->GetPreviewMeshComponent()->GetRelativeRotation().Yaw, -54., .001));
	Send(TEXT("inspect"), TEXT("zoom"), 1.6);
	Send(TEXT("inspect"), TEXT("panY"), 32);
	TestTrue(TEXT("Independent inspect messages preserve the previous field"),
		FMath::IsNearlyEqual(Hero->CameraZoom, 1.6f) && Hero->CameraOffset.Equals(FVector2D(0, 32)));
	Send(TEXT("outfit"), TEXT("index"), 0);
	TestTrue(TEXT("Returning to the first outfit reuses its mesh"), Hero->GetPreviewEquipment(Pack)->GetStaticMesh() == InitialPack);
	if (Thread->HasScriptHost())
	{
		auto* UI = Fixture.GameInstance->GetSubsystem<UVaCuusSubsystem>();
		if (!TestNotNull(TEXT("Game instance UI"), UI)) return false;
		View->LoadDocumentFromMemory(TEXT("<rml><head><script>"
			"vacuus.basecampReady=function(){vacuus.emit('outfit',{index:1});};"
			"</script></head><body/></rml>"));
		if (!TestTrue(TEXT("New Basecamp document loaded"), RunFrames(*Thread, 3))) return false;
		View->PollStatus();
		TestTrue(TEXT("Reload resets the turntable to the document's Front angle"),
			FMath::IsNearlyEqual(Hero->GetPreviewMeshComponent()->GetRelativeRotation().Yaw, -12., .001));
		UI->PumpUIFrame();
		if (!TestTrue(TEXT("Ready callback reached JS"), RunFrames(*Thread, 3))) return false;
		UI->Tick(.016f);
		TestEqual(TEXT("An outfit request returned from JS through the game event queue"), Hero->GetOutfitIndex(), 1);
	}
	return true;
}
#endif

#endif	// WITH_DEV_AUTOMATION_TESTS
