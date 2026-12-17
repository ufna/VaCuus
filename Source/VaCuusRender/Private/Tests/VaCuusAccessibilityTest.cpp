// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_ACCESSIBILITY

#include "SVaCuusWidget.h"
#include "VaCuus.h"
#include "VaCuusEngine.h"
#include "VaCuusInputEvent.h"
#include "VaCuusInteractiveSnapshot.h"
#include "VaCuusRmlDocumentHost.h"
#include "VaCuusSlateElement.h"
#include "VaCuusSubsystem.h"
#include "VaCuusUIThread.h"
#include "VaCuusView.h"
#include "Engine/GameInstance.h"
#include "HAL/PlatformProcess.h"
#include "Layout/ArrangedChildren.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Accessibility/SlateCoreAccessibleWidgets.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusAccessibilityTest, "VaCuus.Input.Accessibility",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusAccessibilityTest::RunTest(const FString& Parameters)
{
	if (!FPlatformProcess::SupportsMultithreading()) return true;
	if (!TestFalse(TEXT("RmlUi is down before the test"), FVaCuusEngine::Get().IsInitialized())) return false;
	FVaCuusModule& Module = FVaCuusModule::Get();
	auto* Thread = Module.GetOrStartUIThread();
	if (!TestNotNull(TEXT("UI thread"), Thread)) return false;
	ON_SCOPE_EXIT { Module.StopUIThread(); };

	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
	TStrongObjectPtr<UVaCuusSubsystem> Subsystem(NewObject<UVaCuusSubsystem>(Instance.Get()));
	const auto Element = MakeShared<FVaCuusSlateElement>();
	auto* View = Subsystem->CreateView(MakeUnique<FVaCuusRmlDocumentHost>(Element), FIntPoint(500, 300));
	if (!TestNotNull(TEXT("View"), View)) return false;
	const auto Widget = SNew(SVaCuusWidget, View, Element, false);
	ON_SCOPE_EXIT
	{
		Widget->DetachView();
		Subsystem->DestroyView(View);
	};
	const auto Pulse = [&](int32 Frames)
	{
		for (int32 I = 0; I < Frames; ++I)
		{
			const uint64 Before = Thread->GetFrameCount();
			Thread->Trigger();
			if (!TestTrue(TEXT("UI pulse"), Thread->WaitForFrameCount(Before + 1, 5.0))) return false;
		}
		View->PollStatus();
		return true;
	};

	const TCHAR* Source = TEXT(R"(<rml><head><style>
body {display:block;width:500px;height:300px;font-family:LatoLatin;font-size:16px;}
div, button, input, label {display:block;width:200px;height:28px;}
</style></head><body>
<div>Options</div>
<button aria-label="Apply changes"><span>Apply</span></button>
<label for="audio">Sound</label><input id="audio" type="checkbox"/>
<input type="password" aria-label="PIN" value="DoNotRead"/>
<button disabled="disabled">Locked</button>
<div aria-hidden="true"><button>Hidden</button></div>
<div style="display:none;">Invisible</div>
</body></rml>)");
	View->LoadDocumentFromMemory(Source);
	if (!Pulse(8)) return false;
	TestTrue(TEXT("Inactive bridge collects no semantics"), View->GetSnapshot().AccessibleNodes.IsEmpty());
	Widget->SyncAccessibilityForTesting(true);
	if (!Pulse(2)) return false;
	Widget->SyncAccessibilityForTesting(true);
	FChildren* Children = Widget->GetChildren();
	const auto& Nodes = View->GetSnapshot().AccessibleNodes;
	for (const auto& Node : Nodes)
	{
		TestFalse(TEXT("No password in semantic payload"), Node.Name.Contains(TEXT("DoNotRead")) || Node.Value.Contains(TEXT("DoNotRead")));
		TestFalse(TEXT("No hidden content"), Node.Name == TEXT("Hidden") || Node.Name == TEXT("Invisible"));
	}
	if (!TestEqual(TEXT("One node per visible label or control"), Children->Num(), 5) ||
		!TestEqual(TEXT("UI and Slate tree agree"), Nodes.Num(), 5)) return false;
	const auto Title = Children->GetChildAt(0)->CreateAccessibleWidget();
	const auto Button = Children->GetChildAt(1)->CreateAccessibleWidget();
	const auto Check = Children->GetChildAt(2)->CreateAccessibleWidget();
	const auto Password = Children->GetChildAt(3)->CreateAccessibleWidget();
	const auto Locked = Children->GetChildAt(4)->CreateAccessibleWidget();
	TestTrue(TEXT("Static text exposed"), Title->AsText() && Title->AsText()->GetText() == TEXT("Options"));
	TestTrue(TEXT("Explicit label overrides nested text"), Button->GetWidgetType() == EAccessibleWidgetType::Button &&
		Button->GetWidgetName() == TEXT("Apply changes"));
	TestTrue(TEXT("Native password property is empty"), Password->AsProperty() && Password->AsProperty()->IsPassword() &&
		Password->AsProperty()->GetValue().IsEmpty());
	TestFalse(TEXT("Disabled state reaches Slate"), Locked->IsEnabled());
	TestTrue(TEXT("Proxy does not intercept pointer input"), !Children->GetChildAt(1)->GetVisibility().IsHitTestVisible());
	FArrangedChildren Arranged(EVisibility::Visible);
	Widget->OnArrangeChildren(FGeometry::MakeRoot(FVector2f(250, 150), FSlateLayoutTransform()), Arranged);
	TestTrue(TEXT("Slate geometry scales with the viewport"), Arranged.Num() == 5 &&
		FMath::IsNearlyEqual(float(Arranged[2].Geometry.GetLocalSize().X), 100.f));

	auto* Action = Check->AsActivatable();
	if (!TestTrue(TEXT("Label connected to checkbox"), Check->GetWidgetName() == TEXT("Sound") &&
		Check->AsProperty() && Action && Action->IsCheckable() && !Action->GetCheckedState())) return false;
	const auto Old = Nodes[2];
	Action->Activate();
	if (!Pulse(2)) return false;
	Widget->SyncAccessibilityForTesting(true);
	TestTrue(TEXT("Native activation updates same accessible checkbox"), Action->GetCheckedState());

	// Reuse both the markup id and geometry. An old action must not toggle the new control.
	View->LoadDocumentFromMemory(Source);
	if (!Pulse(2)) return false;
	View->SendInput(FVaCuusInputEvent::AccessibleActivate(Old.Rect.Min + Old.Rect.Size() / 2, Old.Id));
	if (!Pulse(2)) return false;
	const auto& Fresh = View->GetSnapshot().AccessibleNodes;
	TestTrue(TEXT("Stale activation rejected across reload"), Fresh.Num() == 5 && Fresh[2].Id != Old.Id && !Fresh[2].bChecked);
	Widget->SyncAccessibilityForTesting(false);
	if (!Pulse(2)) return false;
	TestTrue(TEXT("Deactivation releases nodes and stops collection"), Children->Num() == 0 &&
		View->GetSnapshot().AccessibleNodes.IsEmpty());
	return true;
}

#endif
