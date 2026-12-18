// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"

#include "VaCuus.h"
#include "VaCuusEngine.h"
#include "VaCuusSubsystem.h"
#include "VaCuusTestClock.h"
#include "VaCuusTestDocumentHost.h"
#include "VaCuusTestLogCapture.h"
#include "VaCuusUIThread.h"
#include "VaCuusView.h"
#include "VaCuusViewStatus.h"

#include "VaCuusModelLayoutTestTypes.h"

#include "Engine/GameInstance.h"
#include "HAL/PlatformProcess.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h" // complete UPackage for NewObject(GetTransientPackage())
#include "UObject/StrongObjectPtr.h"

#include <RmlUi/Core.h>

#if WITH_DEV_AUTOMATION_TESTS

/**
 * A DOCUMENT LOAD SEES THE LATEST PUBLISHED MODEL VALUES AT CONSUMPTION.
 *
 * Context::LoadDocument evaluates every data view the moment the document is parented
 * (Context.cpp:312-313), inside the UI frame's DrainCommands -- which runs BEFORE that frame's
 * DataApply. Before the fix, UpdateModel only sampled and the publish waited for the pulse, after
 * whatever else the game did that frame, while the load command is enqueued at once. So a game
 * that writes its model and loads a document in the same tick -- the ordinary order for any
 * screen whose model depends on what the document will show -- built the document against the
 * PREVIOUSLY applied values:
 *
 *  - a plain field drew its old value (here: the default) for one frame;
 *  - an indexed path into an array that only now has the element warned
 *    `was indexed out of bounds` and `Could not get value from data variable`.
 *
 * TWO HALVES, AND THIS TEST FAILS WITHOUT EITHER. UVaCuusView::LoadDocument* publishes pending
 * models before enqueuing the load (remove it, and the UI thread has nothing to apply);
 * FVaCuusUIThread::DrainCommands applies the view's models before running the load (remove it,
 * and the publish is applied after the document already evaluated). Either removal fails the
 * three load-time assertions below and logs the out-of-bounds Warning.
 *
 * THE ORDER BELOW IS THE WHOLE TEST: UpdateModel, then LoadDocumentFromMemory, with NO
 * subsystem tick between them -- a tick would publish, a UI frame would apply, and the load
 * would pass for the old reason. Only RunFrames runs after, and it never ticks the subsystem.
 */
namespace VaCuusModelLoadOrderTest
{
static const TCHAR* GModelName = TEXT("feed");
static const FIntPoint GViewSize(400, 300);

/** One plain field and one indexed path, so a failure says which kind went stale. */
static const TCHAR* GDocument = TEXT(R"(<rml>
<head><style>body { display: block; } div { display: block; }</style></head>
<body data-model="feed">
	<div id="scalar" data-attr-p="Scalar"/>
	<div id="first"  data-attr-p="Numbers[0]"/>
</body>
</rml>)");

/** What the document showed, read twice: at adoption (the load's own evaluation) and per frame. */
struct FObserved
{
	FString Scalar;
	FString First;
};

/**
 * A probe host that reads the DOM inside the load itself. OnDocumentAdopted runs after
 * Context::LoadDocument returned -- so after its data model update -- and before any later
 * Context::Update, which is exactly the evaluation a stale model corrupts.
 *
 * THREAD HAND-OFF: plain members written on the UI thread, read on the test thread only after
 * WaitForFrameCount() saw the frame counter advance, which the UI thread stores with release
 * ordering after RunFrame() returns. The VaCuus.Model.Binding rule.
 */
class FLoadProbeHost final : public FVaCuusTestDocumentHost
{
public:
	FLoadProbeHost()
		: FVaCuusTestDocumentHost(TEXT("vacuus_load_order_view"), "vacuus://load_order.rml", Rml::FocusFlag::Document)
	{
	}

	virtual void SetVisible(bool bVisible) override {}

	// Exercise the file command and live reload with the same fixture as the memory
	// path. The source URL must match for state preservation (VaCuusLiveState.cpp:265-282).
	virtual void LoadDocumentFromFile(const FString& VfsPath, uint64 LoadSerial) override
	{
		check(FVaCuusUIThread::IsInUIThread());
		AdoptDocument(Context->LoadDocumentFromMemory(TCHAR_TO_UTF8(GDocument), TCHAR_TO_UTF8(*VfsPath)), LoadSerial);
	}

	virtual void RecordAndPublishFrame() override
	{
		check(FVaCuusUIThread::IsInUIThread());

		Context->Update();
		Latest = Capture();

		Status->FramesRecorded.fetch_add(1, std::memory_order_release);
	}

	/** The DOM as the load's own evaluation left it. */
	FObserved AtLoad;
	FObserved PreviousAtLoad;

	/** The DOM after the last recorded frame. */
	FObserved Latest;

	int32 NumDocumentsLoaded = 0;

protected:
	virtual void OnDocumentAdopted() override
	{
		PreviousAtLoad = AtLoad;
		AtLoad = Capture();
		++NumDocumentsLoaded;
	}

private:
	FString Attribute(const char* ElementId) const
	{
		Rml::Element* Element = RmlDocument != nullptr ? RmlDocument->GetElementById(ElementId) : nullptr;
		return Element != nullptr ? FString(UTF8_TO_TCHAR(Element->GetAttribute<Rml::String>("p", Rml::String()).c_str())) : FString();
	}

	FObserved Capture() const
	{
		FObserved Out;
		Out.Scalar = Attribute("scalar");
		Out.First = Attribute("first");
		return Out;
	}
};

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
}	 // namespace VaCuusModelLoadOrderTest

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusModelLoadOrderTest, "VaCuus.Model.LoadSeesPending",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusModelLoadOrderTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusModelLoadOrderTest;

	if (!FPlatformProcess::SupportsMultithreading())
	{
		AddInfo(TEXT("Skipped: no multithreading support, so there is no UI thread to drive"));
		return true;
	}

	if (!TestFalse(TEXT("RmlUi is down before the test"), FVaCuusEngine::Get().IsInitialized()))
	{
		return false;
	}

	// A normal enqueue wakes the worker (VaCuusUIThread.cpp:1032-1041). Control
	// its pulses so both queued loads are present before either can run.
	VaCuusTestClock::SetPreviewTick(0);
	ON_SCOPE_EXIT { VaCuusTestClock::SetPreviewTick(-1); };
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

	// The game instance is never Init()ed: it exists because UGameInstanceSubsystem declares
	// `Within = GameInstance`, the reason VaCuus.Model.View.Idle gives.
	TStrongObjectPtr<UGameInstance> GameInstance(NewObject<UGameInstance>(GetTransientPackage()));
	TStrongObjectPtr<UVaCuusSubsystem> Subsystem(NewObject<UVaCuusSubsystem>(GameInstance.Get()));

	TUniquePtr<FLoadProbeHost> OwnedHost = MakeUnique<FLoadProbeHost>();
	FLoadProbeHost* Host = OwnedHost.Get();

	UVaCuusView* View = Subsystem->CreateView(MoveTemp(OwnedHost), GViewSize);
	if (!TestNotNull(TEXT("the subsystem created a view"), View))
	{
		return false;
	}

	const UScriptStruct* Type = FVaCuusArrayTestModel::StaticStruct();

	if (!TestTrue(TEXT("BindModel succeeded"), View->BindModel(GModelName, Type)))
	{
		return false;
	}

	// The bind is applied and the model is live with its defaults, and nothing is loaded yet:
	// the state a game is in when it first writes its model.
	if (!TestTrue(TEXT("frames ran"), RunFrames(*UIThread, 2)))
	{
		return false;
	}

	FVaCuusTestLogCapture Log;

	// ---- THE ORDER UNDER TEST: write, then load, same tick, no publish in between. ----

	FVaCuusArrayTestModel Live;
	Live.Scalar = 7;
	Live.Numbers = {10, 20};

	View->UpdateModel(GModelName, Type, &Live);
	View->LoadDocumentFromMemory(GDocument);

	if (!TestTrue(TEXT("frames ran"), RunFrames(*UIThread, 1)))
	{
		return false;
	}

	if (!TestEqual(TEXT("the document loaded"), Host->NumDocumentsLoaded, 1))
	{
		return false;
	}

	TestEqual(TEXT("the load's own evaluation saw the plain field written before it"), Host->AtLoad.Scalar, FString(TEXT("7")));
	TestEqual(TEXT("and the array element written before it"), Host->AtLoad.First, FString(TEXT("10")));
	TestEqual(TEXT("so no indexed path missed"), Log.Count(TEXT("was indexed out of bounds")), 0);

	// ---- The positive control: the pipeline is live after the load, by the ordinary road. ----
	//
	// Without it, a model that never reached the document at all would fail the assertions above
	// for an unrelated reason and this test would read as a load-order failure.
	Live.Scalar = 8;
	View->UpdateModel(GModelName, Type, &Live);
	const uint64 BeforePulse = UIThread->GetFrameCount();
	Subsystem->Tick(0.016f);

	if (!TestTrue(TEXT("Subsystem pulse completed"), UIThread->WaitForFrameCount(BeforePulse + 1, 5.0)))
	{
		return false;
	}

	TestEqual(TEXT("a later write reaches the document as before"), Host->Latest.Scalar, FString(TEXT("8")));
	TestEqual(TEXT("and the untouched element is still there"), Host->Latest.First, FString(TEXT("10")));
	TestEqual(TEXT("and nothing is left outstanding"), View->NumOutstandingModelFields(GModelName), 0);

	// No UI pulse between requests. The commands stay in order, but both read
	// the newest publication (VaCuusModelChannel.cpp:189-202).
	Live.Scalar = 9;
	Live.Numbers = {30};
	View->UpdateModel(GModelName, Type, &Live);
	View->LoadDocumentFromMemory(GDocument);
	Live.Scalar = 10;
	Live.Numbers = {40, 50};
	View->UpdateModel(GModelName, Type, &Live);
	View->LoadDocumentFromMemory(GDocument);
	if (!TestTrue(TEXT("Queued loads ran"), RunFrames(*UIThread, 1))) return false;
	TestEqual(TEXT("Adopted both loads"), Host->NumDocumentsLoaded, 3);
	TestEqual(TEXT("First queued load uses newest scalar"), Host->PreviousAtLoad.Scalar, FString(TEXT("10")));
	TestEqual(TEXT("First queued load uses newest array"), Host->PreviousAtLoad.First, FString(TEXT("40")));
	TestEqual(TEXT("Second queued load, scalar"), Host->AtLoad.Scalar, FString(TEXT("10")));
	TestEqual(TEXT("Second queued load, array"), Host->AtLoad.First, FString(TEXT("40")));

	Live.Scalar = 11;
	View->UpdateModel(GModelName, Type, &Live);
	View->LoadDocument(TEXT("Tests/LoadOrder.rml"));
	if (!TestTrue(TEXT("File command ran"), RunFrames(*UIThread, 1))) return false;
	TestEqual(TEXT("File load saw the pending field"), Host->AtLoad.Scalar, FString(TEXT("11")));

	Live.Numbers = {60};
	View->UpdateModel(GModelName, Type, &Live);
#if WITH_EDITOR
	const bool bReload = FVaCuusUIThread::WithLiveReloadState([View]() { return View->ReloadDocument() ? 1 : 0; }) == 1;
#else
	const bool bReload = View->ReloadDocument();
#endif
	TestTrue(TEXT("Full reload queued"), bReload);
	if (!TestTrue(TEXT("Reload ran"), RunFrames(*UIThread, 1))) return false;
	TestEqual(TEXT("Both file loads adopted"), Host->NumDocumentsLoaded, 5);
	TestEqual(TEXT("Reload saw the resized array"), Host->AtLoad.First, FString(TEXT("60")));
	TestEqual(TEXT("No indexed path missed during replacement"), Log.Count(TEXT("was indexed out of bounds")), 0);

	Subsystem->DestroyView(View);
	RunFrames(*UIThread, 1);

	return true;
}

#endif	  // WITH_DEV_AUTOMATION_TESTS
