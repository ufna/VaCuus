// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Tests/VaCuusMVVMTestTypes.h"

#include "Misc/AutomationTest.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(VaCuusMVVMTestTypes)

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "VaCuusMVVMBinding.h"
#include "Engine/GameInstance.h"
#include "HAL/PlatformProcess.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"
#include "VaCuus.h"
#include "VaCuusDocumentHost.h"
#include "VaCuusEngine.h"
#include "VaCuusInteractiveSnapshot.h"
#include "VaCuusSlateView.h"
#include "VaCuusSubsystem.h"
#include "VaCuusUIThread.h"
#include "VaCuusView.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusMVVMBindingTest, "VaCuus.MVVM.FieldNotifyModel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusMVVMBindingTest::RunTest(const FString& Parameters)
{
	if (!FPlatformProcess::SupportsMultithreading())
	{
		AddInfo(TEXT("Skipped because the binding fixture needs a worker thread"));
		return true;
	}
	if (!TestFalse(TEXT("No existing RmlUi owner"), FVaCuusEngine::Get().IsInitialized())) return false;
	FVaCuusModule& Module = FVaCuusModule::Get();
	FVaCuusUIThread* Thread = Module.GetOrStartUIThread();
	if (!TestNotNull(TEXT("UI thread"), Thread)) return false;
	ON_SCOPE_EXIT { Module.StopUIThread(); };

	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>());
	TStrongObjectPtr<UVaCuusSubsystem> Subsystem(NewObject<UVaCuusSubsystem>(Instance.Get()));
	const auto Element = VaCuusSlateView::MakeElement();
	UVaCuusView* View = Subsystem->CreateView(VaCuusSlateView::MakeDocumentHost(Element), FIntPoint(400, 300));
	if (!TestNotNull(TEXT("View"), View)) return false;
	ON_SCOPE_EXIT { if (View->IsViewValid()) Subsystem->DestroyView(View); };

	auto Pump = [this, Thread, View]()
	{
		View->PublishModelUpdates();
		for (int32 Index = 0; Index < 2; ++Index)
		{
			const uint64 Next = Thread->GetFrameCount() + 1;
			Thread->Trigger();
			if (!TestTrue(TEXT("Worker completed a frame"), Thread->WaitForFrameCount(Next, 5.0))) return false;
		}
		View->PollStatus();
		return true;
	};
	auto Measured = [View](int32 Key)
	{
		return View->GetSnapshot().MeasuredRects.ContainsByPredicate(
			[Key](const FVaCuusMeasuredRect& Box) { return Box.Key == Key; });
	};

	TStrongObjectPtr<UVaCuusMVVMTestSource> Source(NewObject<UVaCuusMVVMTestSource>());
	using FBinding = UVaCuusMVVMBinding;
	TestNull(TEXT("Missing field rejected"), FBinding::WatchViewModel(View, Source.Get(), TEXT("Missing")));
	TestNull(TEXT("Struct without FieldNotify rejected"), FBinding::WatchViewModel(View, Source.Get(), TEXT("Silent")));
	TestNull(TEXT("Scalar cannot be a whole model"), FBinding::WatchViewModel(View, Source.Get(), TEXT("Score")));
	TestNull(TEXT("A mismatched type rejects the entire projection"), FBinding::WatchViewModelFields(
		View, Source.Get(), FInstancedStruct::Make<FVaCuusMVVMTestMismatch>()));
	TestFalse(TEXT("Refusals bind nothing"), View->HasModel(TEXT("vm")));
	TestTrue(TEXT("No delegate survived a failed projection"), Source->GetNotificationDelegateView().IsEmpty());

	auto* Panel = FBinding::WatchViewModel(View, Source.Get(), TEXT("Panel"));
	auto* Fields = FBinding::WatchViewModelFields(View, Source.Get(), FInstancedStruct::Make<FVaCuusMVVMTestPanel>(), TEXT("stats"));
	if (!TestNotNull(TEXT("Struct subscription"), Panel) || !TestNotNull(TEXT("Field subscriptions"), Fields)) return false;
	ON_SCOPE_EXIT { Panel->Stop(); Fields->Stop(); };
	TestNull(TEXT("Exact document spelling required"), FBinding::WatchViewModel(View, Source.Get(), TEXT("Panel"), TEXT("Vm")));
	TestEqual(TEXT("One delegate for each selected field"), Source->GetNotificationDelegateView().Num(), 3);
	TestEqual(TEXT("Getter read once for initial sample"), Source->GetterReads, 1);

	if (!Pump()) return false;
	View->LoadDocumentFromMemory(TEXT(
		"<rml><head><style>body{display:block;width:100%;height:100%;}div{display:block;width:16px;height:16px;}"
		"</style></head><body>"
		"<div data-model=\"vm\"><div data-attr-vacuus-measure=\"Score\"/></div>"
		"<div data-model=\"stats\"><div data-attr-vacuus-measure=\"Score\"/><div data-attr-vacuus-measure=\"Bonus\"/></div>"
		"</body></rml>"));
	if (!Pump()) return false;
	TestTrue(TEXT("Struct, scalar and getter reach separate RML subtrees"), Measured(11) && Measured(20) && Measured(40));

	Source->SetPanelScore(13);
	Source->SetScore(23);
	Source->SetScore(23);
	TestEqual(TEXT("Unrelated and equal assignments skip the getter"), Source->GetterReads, 2);
	if (!Pump()) return false;
	TestTrue(TEXT("Field notifications update the document without polling"), Measured(13) && Measured(23) && Measured(46));

	Panel->Stop();
	Panel->Stop();
	TestEqual(TEXT("Stopping one binding preserves its neighbor"), Source->GetNotificationDelegateView().Num(), 2);
	Source->SetPanelScore(15);
	Source->SetScore(27);
	if (!Pump()) return false;
	TestTrue(TEXT("Stopped model freezes while the second stays live"), Measured(13) && !Measured(15) && Measured(27) && Measured(54));
	TestFalse(TEXT("Stopped model cannot refresh"), Panel->Refresh());

	Source->Score = 30;
	TestTrue(TEXT("Explicit refresh after a silent change"), Fields->Refresh());
	if (!Pump()) return false;
	TestTrue(TEXT("Refresh re-reads both projected fields"), Measured(30) && Measured(60));

	Subsystem->DestroyView(View);
	Source->SetScore(31);
	TestFalse(TEXT("Retired view disconnects"), Fields->Refresh());
	TestTrue(TEXT("All field delegates detached"), Source->GetNotificationDelegateView().IsEmpty());
	return true;
}
#endif
