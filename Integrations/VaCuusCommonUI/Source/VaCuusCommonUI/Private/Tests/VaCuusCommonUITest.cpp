// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/WidgetTree.h"
#include "CommonInputModeTypes.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformProcess.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"
#include "VaCuus.h"
#include "VaCuusActivatableScreen.h"
#include "VaCuusEngine.h"
#include "VaCuusInputEvent.h"
#include "VaCuusUIThread.h"
#include "VaCuusUMGWidget.h"
#include "VaCuusView.h"
#include "Widgets/CommonActivatableWidgetContainer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusCommonUIStackTest, "VaCuus.CommonUI.ActivatableStack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusCommonUIStackTest::RunTest(const FString& Parameters)
{
	if (!FPlatformProcess::SupportsMultithreading() || !FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("Skipped because the stack test requires Slate and a worker thread"));
		return true;
	}
	if (!TestNotNull(TEXT("Engine"), GEngine) ||
		!TestFalse(TEXT("No existing RmlUi owner"), FVaCuusEngine::Get().IsInitialized()))
	{
		return false;
	}

	FVaCuusModule& Module = FVaCuusModule::Get();
	FVaCuusUIThread* Thread = Module.GetOrStartUIThread();
	if (!TestNotNull(TEXT("UI thread"), Thread))
	{
		return false;
	}
	ON_SCOPE_EXIT { Module.StopUIThread(); };

	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
	Instance->InitializeStandalone();
	ON_SCOPE_EXIT
	{
		UWorld* World = Instance->GetWorld();
		Instance->Shutdown();
		if (World)
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};

	auto Pump = [this, Thread]()
	{
		for (int32 Index = 0; Index < 2; ++Index)
		{
			const uint64 Next = Thread->GetFrameCount() + 1;
			Thread->Trigger();
			if (!TestTrue(TEXT("Worker completed a frame"), Thread->WaitForFrameCount(Next, 5.0)))
			{
				return false;
			}
		}
		return true;
	};

	TStrongObjectPtr<UUserWidget> Root(CreateWidget<UCommonActivatableWidget>(Instance.Get()));
	if (!TestNotNull(TEXT("Root widget"), Root.Get()))
	{
		return false;
	}
	UCommonActivatableWidgetStack* Stack = Root->WidgetTree->ConstructWidget<UCommonActivatableWidgetStack>();
	Root->WidgetTree->RootWidget = Stack;
	Stack->SetTransitionDuration(0.f);

	const FString Document(TEXT("Tests/idle_gate_reload.rml"));
	TestNull(TEXT("Push before construction creates no orphan entry"), UVaCuusActivatableScreen::PushDocument(Stack, Document));
	TSharedPtr<SWidget> SlateRoot = Root->TakeWidget();
	TestNull(TEXT("Empty document rejected"), UVaCuusActivatableScreen::PushDocument(Stack, FString()));
	TestEqual(TEXT("Stack remains empty"), Stack->GetNumWidgets(), 0);

	UVaCuusActivatableScreen* First = UVaCuusActivatableScreen::PushDocument(Stack, Document);
	if (!TestNotNull(TEXT("First screen"), First) || !TestNotNull(TEXT("First view"), First->GetVaCuusView()))
	{
		return false;
	}
	TestNull(TEXT("Standalone test has no local player"), First->GetOwningLocalPlayer());
	UVaCuusView* FirstView = First->GetVaCuusView();
	UVaCuusWidget* Surface = Cast<UVaCuusWidget>(First->GetDesiredFocusTarget());
	if (!TestNotNull(TEXT("The document is the desired focus target"), Surface) ||
		!TestTrue(TEXT("Keyboard focusable Slate surface"), Surface->GetCachedWidget() && Surface->GetCachedWidget()->SupportsKeyboardFocus()))
	{
		return false;
	}
	const TOptional<FUIInputConfig> Config = First->GetDesiredInputConfig();
	TestTrue(TEXT("Menu input mode requested from CommonUI"), Config.IsSet() && Config->GetInputMode() == ECommonInputMode::Menu);
	TestTrue(TEXT("First screen displayed"), Stack->GetActiveWidget() == First && First->IsActivated());
	TestEqual(TEXT("Push loads its document"), FirstView->GetDocumentPath(), Document);
	FirstView->Resize(FIntPoint(320, 180));
	if (!Pump())
	{
		return false;
	}
	TestEqual(TEXT("One initial load completed"), FirstView->GetLastCompletedLoadSerial(), uint64(1));

	// An unfocused VaCuus surface would already bubble Back. Establish real RmlUi
	// focus before testing both the Slate reply and the worker's input queue.
	FirstView->LoadDocumentFromMemory(TEXT(
		"<rml><head><style>body {display:block;width:100%;height:100%;}"
		"div {display:block;position:absolute;left:8px;top:8px;width:96px;height:40px;tab-index:auto;}"
		"</style></head><body><div id=\"target\"/></body></rml>"));
	if (!Pump())
	{
		return false;
	}
	const FIntPoint Point(24, 24);
	FirstView->SendInput(FVaCuusInputEvent::MouseMove(Point, {}));
	FirstView->SendInput(FVaCuusInputEvent::MouseButton(true, Point, EKeys::LeftMouseButton, {}));
	FirstView->SendInput(FVaCuusInputEvent::MouseButton(false, Point, EKeys::LeftMouseButton, {}));
	if (!Pump())
	{
		return false;
	}
	FirstView->PollStatus();
	if (!TestTrue(TEXT("A real document element owns focus"), FirstView->GetSnapshot().bWantsKeyboardFocus))
	{
		return false;
	}

	const FGeometry Geometry = FGeometry::MakeRoot(FVector2f(320, 180), FSlateLayoutTransform());
	const uint64 Queued = FirstView->GetNumInputEventsQueued();
	for (const FKey& Key : {EKeys::Gamepad_FaceButton_Right, EKeys::Escape})
	{
		const FKeyEvent Event(Key, FModifierKeysState(), 0, false, 0, 0);
		TestFalse(TEXT("Back press bubbles to the viewport"), Surface->GetCachedWidget()->OnKeyDown(Geometry, Event).IsEventHandled());
		TestFalse(TEXT("Back release bubbles to the viewport"), Surface->GetCachedWidget()->OnKeyUp(Geometry, Event).IsEventHandled());
	}
	TestEqual(TEXT("No duplicate Back queued to RmlUi"), FirstView->GetNumInputEventsQueued(), Queued);

	const uint64 BeforeCover = FirstView->GetLastRequestedLoadSerial();
	UVaCuusActivatableScreen* Top = UVaCuusActivatableScreen::PushDocument(Stack, Document);
	if (!TestNotNull(TEXT("Second screen"), Top) || !TestNotNull(TEXT("Second view"), Top->GetVaCuusView()) || !Pump())
	{
		return false;
	}
	UVaCuusView* TopView = Top->GetVaCuusView();
	TestTrue(TEXT("Separate views"), TopView != FirstView && Thread->GetNumViews() == 2);
	TestTrue(TEXT("Only the top screen is activated"), Top->IsActivated() && !First->IsActivated());
	TestNull(TEXT("Covered screen cannot receive activation focus"), First->GetDesiredFocusTarget());
	TestFalse(TEXT("Covered screen disabled"), Surface->GetIsEnabled());
	TestTrue(TEXT("Covered screen ignores pointer input"), Surface->GetVisibility() == ESlateVisibility::HitTestInvisible);
	FirstView->PollStatus();
	TestTrue(TEXT("Hidden document lost its hit regions"), FirstView->GetSnapshot().InteractiveRects.IsEmpty());
	TestFalse(TEXT("A late Back from the covered document is ignored"), First->RequestBack());
	TestTrue(TEXT("The top screen is still displayed"), Stack->GetActiveWidget() == Top);

	TestTrue(TEXT("CommonUI default Back deactivates the top"), Top->RequestBack());
	TestTrue(TEXT("The stack reveals its predecessor"), Stack->GetActiveWidget() == First && Stack->GetNumWidgets() == 1);
	TestTrue(TEXT("Original focus target enabled"), First->GetDesiredFocusTarget() == Surface && Surface->GetIsEnabled());
	TestTrue(TEXT("Original view retained"), First->GetVaCuusView() == FirstView && FirstView->IsViewValid());
	TestEqual(TEXT("Uncover does not reload the document"), FirstView->GetLastRequestedLoadSerial(), BeforeCover);
	if (!Pump())
	{
		return false;
	}
	FirstView->PollStatus();
	TestFalse(TEXT("Restored document receives pointer input"), FirstView->GetSnapshot().InteractiveRects.IsEmpty());

	UVaCuusActivatableScreen* Next = UVaCuusActivatableScreen::PushDocument(Stack, Document);
	TestTrue(TEXT("Same-frame push isolated from the popped view"), Next && Next != Top && Next->GetVaCuusView() && Next->GetVaCuusView() != TopView);
	UCommonActivatableWidget* Native = Stack->AddWidget(UCommonActivatableWidget::StaticClass());
	if (!TestTrue(TEXT("A stock CommonUI screen can cover a document"), Native && Next && Native->IsActivated() && !Next->IsActivated()))
	{
		return false;
	}
	Native->DeactivateWidget();
	TestTrue(TEXT("Popping a stock screen restores the document"), Next->IsActivated() && Stack->GetActiveWidget() == Next);
	Stack->ClearWidgets();
	SlateRoot.Reset();
	if (!Pump())
	{
		return false;
	}
	TestEqual(TEXT("Stack teardown retired every document"), Thread->GetNumViews(), 0);
	return true;
}

#endif
