// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "SVaCuusWidget.h"
#include "VaCuus.h"
#include "VaCuusInteractiveSnapshot.h"
#include "VaCuusPlayerScreen.h"
#include "VaCuusUIThread.h"
#include "VaCuusUMGWidget.h"
#include "VaCuusView.h"
#include "VaCuusWorldComponent.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Framework/Application/NavigationConfig.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProcess.h"
#include "Input/Events.h"
#include "Layout/WidgetPath.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Input/IVirtualKeyboardEntry.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"

namespace VaCuusMultiplayerInputTest
{
static const TCHAR* Document = TEXT(R"(<rml><head><style>
body { display:block; width:100%; height:100%; nav:auto; font-family:LatoLatin; font-size:16px; }
input { display:block; position:absolute; left:20px; top:20px; width:150px; height:36px; nav:auto; }
button { display:block; position:absolute; left:20px; top:100px; width:150px; height:36px; tab-index:auto; nav:auto; }
</style></head><body><input id="field" type="text"/><button id="button"/></body></rml>)");

struct FSession
{
	TStrongObjectPtr<UGameInstance> Instance;
	FVaCuusUIThread* Thread = nullptr;
	UWorld* World = nullptr;

	bool Init(FAutomationTestBase& Test)
	{
		Thread = FVaCuusModule::Get().GetOrStartUIThread();
		if (!Test.TestNotNull(TEXT("UI thread"), Thread))
		{
			return false;
		}
		Instance.Reset(NewObject<UGameInstance>(GEngine));
		Instance->InitializeStandalone();
		World = Instance->GetWorld();
		return Test.TestNotNull(TEXT("Standalone world"), World);
	}

	~FSession()
	{
		if (Instance)
		{
			Instance->Shutdown();
			if (World)
			{
				GEngine->DestroyWorldContext(World);
				World->DestroyWorld(false);
			}
		}
		if (Thread)
		{
			FVaCuusModule::Get().StopUIThread();
		}
	}

	bool Pulse(FAutomationTestBase& Test, UVaCuusView* First, UVaCuusView* Second = nullptr) const
	{
		for (int32 Frame = 0; Frame < 3; ++Frame)
		{
			const uint64 Target = Thread->GetFrameCount() + 1;
			Thread->Trigger();
			if (!Test.TestTrue(TEXT("UI thread processed the pulse"), Thread->WaitForFrameCount(Target, 5.0)))
			{
				return false;
			}
		}
		First->PollStatus();
		if (Second)
		{
			Second->PollStatus();
		}
		return true;
	}
};

// Use UMG's real owning-player lookup and real Slate focus paths. No hardware, live
// viewport, player login or default user's focus is needed for either pane.
struct FPane
{
	TSharedPtr<FSlateVirtualUserHandle> Handle;
	TSharedPtr<FSlateUser> User;
	TStrongObjectPtr<ULocalPlayer> Player;
	TStrongObjectPtr<UVaCuusPlayerScreen> Screen;
	TSharedPtr<SVaCuusWidget> Widget;
	UVaCuusView* View = nullptr;
	uint32 Id = 0;
	FWidgetPath Path;
	FVector2D Point = FVector2D::ZeroVector;

	bool Init(FAutomationTestBase& Test, UWorld* World, int32 VirtualUser)
	{
		FSlateApplication& Slate = FSlateApplication::Get();
		Handle = Slate.FindOrCreateVirtualUser(VirtualUser);
		Id = Handle->GetUserIndex();
		User = Slate.GetUser(int32(Id));
		Player.Reset(NewObject<ULocalPlayer>(GEngine));
		Player->SetControllerId(Id);
		APlayerController* Controller = World->SpawnActor<APlayerController>();
		if (!Test.TestNotNull(TEXT("Player controller"), Controller) || !Test.TestValid(TEXT("Slate user"), User))
		{
			return false;
		}
		Controller->Player = Player.Get();
		Player->PlayerController = Controller;
		World->AddController(Controller);
		Screen.Reset(CreateWidget<UVaCuusPlayerScreen>(Controller));
		if (!Screen || !Test.TestNotNull(TEXT("Player screen surface"), Screen->GetSurface()))
		{
			return false;
		}
		UVaCuusWidget* Surface = Screen->GetSurface();
		if (!Test.TestTrue(TEXT("UMG resolves the supplied controller's player"),
			Surface->GetOwningLocalPlayer() == Player.Get()))
		{
			return false;
		}
		const auto Leaf = Surface->TakeWidget();
		View = Surface->GetView();
		if (!Test.TestNotNull(TEXT("Live player view"), View))
		{
			return false;
		}
		Widget = StaticCastSharedRef<SVaCuusWidget>(Leaf);
		View->LoadDocumentFromMemory(Document);
		return true;
	}

	bool Arrange(FAutomationTestBase& Test)
	{
		FWidgetPath Found;
		if (!Test.TestTrue(TEXT("Player widget is in the window"),
			FSlateApplication::Get().FindPathToWidget(Widget.ToSharedRef(), Found)))
		{
			return false;
		}
		TArray<FWidgetAndPointer> Entries;
		for (int32 Index = 0; Index < Found.Widgets.Num(); ++Index)
		{
			Entries.Emplace(Found.Widgets[Index]);
		}
		Path = FWidgetPath(Entries);
		Widget->Tick(Geometry(), 0.0, 0.f);
		Point = Widget->ViewPixelsToScreen_Debug(FVector2D(50, 36));
		return true;
	}

	const FGeometry& Geometry() const { return Path.Widgets.Last().Geometry; }

	FPointerEvent Touch(uint32 Sender, uint32 Finger = 0) const
	{
		return FPointerEvent(Sender, Finger, Point, Point, 1.f, true, false, false, FModifierKeysState());
	}

	~FPane()
	{
		if (Screen && Screen->GetSurface())
		{
			Screen->GetSurface()->ReleaseSlateResources(true);
		}
	}
};
}	 // namespace VaCuusMultiplayerInputTest

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusPlayerScreensTest, "VaCuus.Input.Multiplayer.PlayerScreens",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusPlayerScreensTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusMultiplayerInputTest;
	if (!FSlateApplication::IsInitialized() || !FPlatformProcess::SupportsMultithreading() || !GEngine)
	{
		AddInfo(TEXT("Skipped because the test needs Slate and a UI thread"));
		return true;
	}

	FSession Session;
	FPane A, B;
	if (!Session.Init(*this) || !A.Init(*this, Session.World, 71) || !B.Init(*this, Session.World, 72))
	{
		return false;
	}
	TestTrue(TEXT("Two users and two independent contexts"), A.Id != B.Id && A.View->GetViewId() != B.View->GetViewId());

	FSlateApplication& Slate = FSlateApplication::Get();
	const auto Global = Slate.GetNavigationConfig();
	const auto PreviousA = MakeShared<FNavigationConfig>();
	A.User->SetUserNavigationConfig(PreviousA);
	const auto PreviousB = B.User->GetUserNavigationConfig();
	const bool bWasEnabled = Slate.GetHandleDeviceInputWhenApplicationNotActive();
	Slate.SetHandleDeviceInputWhenApplicationNotActive(true);

	const auto Window = SNew(SWindow).ClientSize(FVector2D(800, 300)).Content()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(360.f).HeightOverride(300.f)[A.Widget.ToSharedRef()]
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(440.f).HeightOverride(300.f)[B.Widget.ToSharedRef()]
		]
	];
	Slate.AddWindow(Window, false);
	ON_SCOPE_EXIT
	{
		A.Widget->DetachView();
		B.Widget->DetachView();
		Slate.RequestDestroyWindow(Window);
		Slate.SetHandleDeviceInputWhenApplicationNotActive(bWasEnabled);
	};
	Window->SlatePrepass();
	if (!A.Arrange(*this) || !B.Arrange(*this) || !Session.Pulse(*this, A.View, B.View))
	{
		return false;
	}
	TestTrue(TEXT("Each view follows its own allocated size and origin"),
		A.View->GetSnapshot().ViewSize.X < B.View->GetSnapshot().ViewSize.X && A.Point.X < B.Point.X);
	if (!TestTrue(TEXT("Both views have a live field at the same local pixel"),
		A.View->GetSnapshot().IsTextInputAt({50, 36}) && B.View->GetSnapshot().IsTextInputAt({50, 36})))
	{
		return false;
	}

	Slate.RoutePointerDownEvent(A.Path, A.Touch(A.Id));
	TestTrue(TEXT("A acquired focus and only A changed navigation"),
		A.User->GetFocusedWidget() == A.Widget && A.User->GetUserNavigationConfig() != PreviousA &&
		B.User->GetUserNavigationConfig() == PreviousB && Slate.GetNavigationConfig() == Global);
	Slate.RoutePointerDownEvent(B.Path, B.Touch(B.Id));
	TestTrue(TEXT("Same finger index is captured independently"),
		A.Widget->HasMouseCaptureByUser(A.Id, 0) && B.Widget->HasMouseCaptureByUser(B.Id, 0));
	Slate.RoutePointerUpEvent(A.Path, A.Touch(A.Id));
	TestTrue(TEXT("Ending A's touch preserves B's gesture and keyboard focus"),
		!A.Widget->HasMouseCaptureByUser(A.Id, 0) && B.Widget->HasMouseCaptureByUser(B.Id, 0) &&
		B.User->GetFocusedWidget() == B.Widget && A.User->GetFocusedWidget() == A.Widget);
	Slate.RoutePointerUpEvent(B.Path, B.Touch(B.Id));
	if (!Session.Pulse(*this, A.View, B.View) || !TestTrue(TEXT("Touch reached both RmlUi fields"),
		A.View->GetSnapshot().bTextInputFocused && B.View->GetSnapshot().bTextInputFocused))
	{
		return false;
	}

	const auto BConfig = B.User->GetUserNavigationConfig();
	const auto& Geometry = B.Geometry();
	const uint64 Before = B.View->GetNumInputEventsQueued();
	const TSet<FKey> Buttons{EKeys::LeftMouseButton};
	const FPointerEvent ForeignMouse(A.Id, FSlateApplicationBase::CursorPointerIndex, B.Point,
		B.Point - FVector2D(1, 0), Buttons, EKeys::LeftMouseButton, 1.f, FModifierKeysState());
	const FKeyEvent ForeignKey(EKeys::Gamepad_DPad_Down, FModifierKeysState(), A.Id, false, 0, 0);
	const FAnalogInputEvent ForeignStick(EKeys::Gamepad_LeftX, FModifierKeysState(), A.Id, false, 0, 0, 1.f);
	const FCharacterEvent ForeignChar(TEXT('x'), FModifierKeysState(), A.Id, false);
	B.Widget->OnMouseEnter(Geometry, ForeignMouse);
	B.Widget->OnMouseMove(Geometry, ForeignMouse);
	B.Widget->OnMouseWheel(Geometry, ForeignMouse);
	B.Widget->OnMouseButtonDoubleClick(Geometry, ForeignMouse);
	B.Widget->OnMouseButtonUp(Geometry, ForeignMouse);
	B.Widget->OnMouseLeave(ForeignMouse);
	TestFalse(TEXT("Wrong user cannot take the cursor"), B.Widget->OnCursorQuery(Geometry, ForeignMouse).IsEventHandled());
	TestFalse(TEXT("Wrong user's finger passes through"), B.Widget->OnTouchStarted(Geometry, B.Touch(A.Id)).IsEventHandled());
	B.Widget->OnTouchFirstMove(Geometry, B.Touch(A.Id));
	B.Widget->OnTouchEnded(Geometry, B.Touch(A.Id));
	TestFalse(TEXT("Wrong pad cannot navigate"), B.Widget->OnKeyDown(Geometry, ForeignKey).IsEventHandled());
	B.Widget->OnKeyUp(Geometry, ForeignKey);
	B.Widget->OnKeyChar(Geometry, ForeignChar);
	B.Widget->OnAnalogValueChanged(Geometry, ForeignStick);
	B.Widget->OnFocusLost(FFocusEvent(EFocusCause::SetDirectly, A.Id));
	B.Widget->Tick(Geometry, 1.0, 0.f);
	TestEqual(TEXT("No foreign event entered B's UI queue"), B.View->GetNumInputEventsQueued(), Before);
	TestEqual(TEXT("No foreign stick repeat latched"), B.Widget->GetNumAnalogNavKeys_Debug(), 0);
	TestTrue(TEXT("Foreign focus loss did not restore B's navigation"),
		BConfig && BConfig == B.User->GetUserNavigationConfig() && !BConfig->bAnalogNavigation);
	TestFalse(TEXT("Foreign input left no capture"), B.Widget->IsTrackingMouseCapture_Debug());

	// Include Slate's post-dispatch fallback. Calling OnMouseButtonDown alone cannot exercise it.
	Slate.RoutePointerDownEvent(B.Path, ForeignMouse);
	TestTrue(TEXT("Clicking another pane preserves both focus paths"),
		A.User->GetFocusedWidget() == A.Widget && B.User->GetFocusedWidget() == B.Widget);
	TestEqual(TEXT("Foreign routed press was not forwarded"), B.View->GetNumInputEventsQueued(), Before);

	A.Widget->OnKeyChar(A.Geometry(), FCharacterEvent(TEXT('a'), FModifierKeysState(), A.Id, false));
	B.Widget->OnKeyChar(Geometry, FCharacterEvent(TEXT('b'), FModifierKeysState(), B.Id, false));
	if (!Session.Pulse(*this, A.View, B.View))
	{
		return false;
	}
	TestTrue(TEXT("Each document received only its own character"),
		A.View->GetSnapshot().TextField.Value.Equals(TEXT("a"), ESearchCase::CaseSensitive) &&
		B.View->GetSnapshot().TextField.Value.Equals(TEXT("b"), ESearchCase::CaseSensitive));

	const FAnalogInputEvent Stick(EKeys::Gamepad_LeftY, FModifierKeysState(), B.Id, false, 0, 0, -1.f);
	B.Widget->OnAnalogValueChanged(Geometry, Stick);
	B.Widget->Tick(Geometry, 2.0, 0.f);
	TestEqual(TEXT("B's own stick navigates"), B.Widget->GetNumAnalogNavKeys_Debug(), 1);
	Slate.ClearUserFocus(A.Id, EFocusCause::SetDirectly);
	TestTrue(TEXT("First out restores A's exact config while B retains its own"),
		A.User->GetUserNavigationConfig() == PreviousA && B.User->GetUserNavigationConfig() == BConfig &&
		Slate.GetNavigationConfig() == Global);

	const auto Replacement = MakeShared<FNavigationConfig>();
	B.User->SetUserNavigationConfig(Replacement);
	B.Widget->OnTouchStarted(Geometry, B.Touch(B.Id, 1));
	B.Player->SetControllerId(A.Id);
	B.Widget->Tick(Geometry, 3.0, 0.f);
	TestEqual(TEXT("Remapping drops the previous user's held stick"), B.Widget->GetNumAnalogNavKeys_Debug(), 1);
	TestTrue(TEXT("Remapping cancels the gesture without clobbering a new navigation policy"),
		!B.Widget->IsTrackingMouseCapture_Debug() && !B.User->GetFocusedWidget() &&
		B.User->GetUserNavigationConfig() == Replacement);
	const uint64 AfterRemap = B.View->GetNumInputEventsQueued();
	B.Widget->OnKeyChar(Geometry, FCharacterEvent(TEXT('z'), FModifierKeysState(), B.Id, false));
	TestEqual(TEXT("Previous controller no longer owns B"), B.View->GetNumInputEventsQueued(), AfterRemap);
	B.Widget->OnKeyChar(Geometry, ForeignChar);
	TestEqual(TEXT("Remapped controller now owns B"), B.View->GetNumInputEventsQueued(), AfterRemap + 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusMobilePlayerTest, "VaCuus.Input.Multiplayer.MobileTouchKeyboard",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusMobilePlayerTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusMultiplayerInputTest;
	if (!FSlateApplication::IsInitialized() || !FPlatformProcess::SupportsMultithreading() || !GEngine)
	{
		AddInfo(TEXT("Skipped because the test needs Slate and a UI thread"));
		return true;
	}

	FSession Session;
	FPane Pane;
	if (!Session.Init(*this) || !Pane.Init(*this, Session.World, 73))
	{
		return false;
	}
	IConsoleVariable* AllowKeyboard = IConsoleManager::Get().FindConsoleVariable(TEXT("AllowVirtualKeyboard"));
	if (!TestNotNull(TEXT("Virtual keyboard simulation setting"), AllowKeyboard))
	{
		return false;
	}
	const int32 Original = AllowKeyboard->GetInt();
	const auto Priority = static_cast<EConsoleVariableFlags>(AllowKeyboard->GetFlags() & ECVF_SetByMask);
	AllowKeyboard->Set(1, Priority);

	FSlateApplication& Slate = FSlateApplication::Get();
	const auto Window = SNew(SWindow).ClientSize(FVector2D(400, 300)).Content()
	[
		SNew(SBox).WidthOverride(400.f).HeightOverride(300.f)[Pane.Widget.ToSharedRef()]
	];
	Slate.AddWindow(Window, false);
	ON_SCOPE_EXIT
	{
		Pane.Widget->DetachView();
		Slate.RequestDestroyWindow(Window);
		AllowKeyboard->Set(Original, Priority);
	};
	Window->SlatePrepass();
	if (!Pane.Arrange(*this) || !Session.Pulse(*this, Pane.View))
	{
		return false;
	}

	Slate.RoutePointerDownEvent(Pane.Path, Pane.Touch(Pane.Id));
	Slate.RoutePointerUpEvent(Pane.Path, Pane.Touch(Pane.Id));
	if (!Session.Pulse(*this, Pane.View))
	{
		return false;
	}
	Pane.Widget->Tick(Pane.Geometry(), 1.0, 0.f);
	const auto Entry = Pane.Widget->GetShownVirtualKeyboardEntry_Debug();
	if (!TestValid(TEXT("Owner touch opened the virtual entry"), Entry))
	{
		return false;
	}
	Entry->SetTextFromVirtualKeyboard(FText::FromString(TEXT("Owner")), ETextEntryType::TextEntryAccepted);
	if (!Session.Pulse(*this, Pane.View))
	{
		return false;
	}
	TestTrue(TEXT("Mobile edit reached the owner's document"),
		Pane.View->GetSnapshot().TextField.Value.Equals(TEXT("Owner"), ESearchCase::CaseSensitive));
	Slate.ClearUserFocus(Pane.Id, EFocusCause::SetDirectly);
	Pane.Widget->Tick(Pane.Geometry(), 2.0, 0.f);
	TestTrue(TEXT("RmlUi keeps its caret but a blurred pane cannot reopen the keyboard"),
		Pane.View->GetSnapshot().bTextInputFocused && !Pane.Widget->GetShownVirtualKeyboardEntry_Debug());
	Slate.SetUserFocus(Pane.Id, Pane.Widget);
	Pane.Widget->Tick(Pane.Geometry(), 3.0, 0.f);
	TestTrue(TEXT("Returning focus resumes text entry"), Pane.Widget->GetShownVirtualKeyboardEntry_Debug().IsValid());
	const auto Other = Slate.FindOrCreateVirtualUser(74);
	Pane.Player->SetControllerId(Other->GetUserIndex());
	Pane.Widget->Tick(Pane.Geometry(), 4.0, 0.f);
	Slate.SetUserFocus(Other->GetUserIndex(), Pane.Widget);
	Pane.Widget->Tick(Pane.Geometry(), 5.0, 0.f);
	const auto NewEntry = Pane.Widget->GetShownVirtualKeyboardEntry_Debug();
	if (!TestTrue(TEXT("Remapped user gets a fresh entry for the same field"), NewEntry && NewEntry != Entry))
	{
		return false;
	}
	const uint64 AfterRemap = Pane.View->GetNumInputEventsQueued();
	Entry->SetTextFromVirtualKeyboard(FText::FromString(TEXT("Old user")), ETextEntryType::TextEntryAccepted);
	TestEqual(TEXT("Late commit from the old controller was dropped"), Pane.View->GetNumInputEventsQueued(), AfterRemap);

	Pane.Widget->DetachView();
	const uint64 Before = Pane.View->GetNumInputEventsQueued();
	NewEntry->SetTextFromVirtualKeyboard(FText::FromString(TEXT("Late")), ETextEntryType::TextEntryCanceled);
	TestEqual(TEXT("Late mobile commit cannot edit a detached view"), Pane.View->GetNumInputEventsQueued(), Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusControllerRayTest, "VaCuus.Input.Multiplayer.VRPanelRays",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusControllerRayTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusMultiplayerInputTest;
	using EPhase = EVaCuusRayPhase;
	if (!FSlateApplication::IsInitialized() || !FPlatformProcess::SupportsMultithreading() || !GEngine)
	{
		AddInfo(TEXT("Skipped because the test needs Slate and a UI thread"));
		return true;
	}

	FSession Session;
	if (!Session.Init(*this))
	{
		return false;
	}
	AActor* Owner = Session.World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Panel owner"), Owner))
	{
		return false;
	}
	auto* Panel = NewObject<UVaCuusWorldComponent>(Owner);
	Panel->DrawSize = FIntPoint(400, 300);
	Panel->Pivot = FVector2D(0.25, 0.75);
	Panel->RegisterComponentWithWorld(Session.World);
	ON_SCOPE_EXIT
	{
		Panel->UnregisterComponent();
		Panel->DestroyComponent();
	};
	UVaCuusView* View = Panel->GetView();
	if (!TestNotNull(TEXT("Live panel view"), View))
	{
		return false;
	}
	View->LoadDocumentFromMemory(Document);
	if (!Session.Pulse(*this, View) || !TestTrue(TEXT("Live panel field"), View->GetSnapshot().IsTextInputAt({50, 36})))
	{
		return false;
	}

	const FTransform Pose(FRotator(12, 45, 0), FVector(120, 35, 40), FVector(0.5, 0.75, 0.25));
	Panel->SetWorldTransform(Pose);
	// The panel pivot is (100,225). Local -Y and -Z point along increasing UI X and Y.
	const FVector Field = Pose.TransformPosition(FVector(100, 50, 189));
	const FVector Empty = Pose.TransformPosition(FVector(100, -200, 80));
	const FVector Outside = Pose.TransformPosition(FVector(100, -350, 80));
	const FVector Aim = Pose.TransformVectorNoScale(FVector(-1, 0, 0));
	const FVector Parallel = Pose.TransformVectorNoScale(FVector(0, 1, 0));
	const uint64 Before = View->GetNumInputEventsQueued();
	TestFalse(TEXT("Transparent area passes through"), Panel->SendPanelRay(EPhase::Press, Empty, Aim, 1, 0));
	TestFalse(TEXT("Outside press passes through"), Panel->SendPanelRay(EPhase::Press, Outside, Aim, 1, 0));
	TestFalse(TEXT("Parallel ray rejected"), Panel->SendPanelRay(EPhase::Press, Field, Parallel, 1, 0));
	TestFalse(TEXT("Back face rejected"), Panel->SendPanelRay(EPhase::Press, Field + Aim * 100, -Aim, 1, 0));
	TestEqual(TEXT("Misses left no input"), View->GetNumInputEventsQueued(), Before);

	TestTrue(TEXT("Controller hits transformed field"), Panel->SendPanelRay(EPhase::Press, Field, Aim, 1, 0));
	TestFalse(TEXT("Duplicate press rejected"), Panel->SendPanelRay(EPhase::Press, Field, Aim, 1, 0));
	TestFalse(TEXT("Wrong user cannot release it"), Panel->SendPanelRay(EPhase::Release, Field, Aim, 2, 0));
	TestTrue(TEXT("Matching release ends contact"), Panel->SendPanelRay(EPhase::Release, Field, Aim, 1, 0));
	TestEqual(TEXT("Exactly one contact pair queued"), View->GetNumInputEventsQueued(), Before + 2);
	if (!Session.Pulse(*this, View))
	{
		return false;
	}
	TestTrue(TEXT("Real RmlUi field gained focus from a ray"), View->GetSnapshot().bTextInputFocused);

	TestTrue(TEXT("First hand"), Panel->SendPanelRay(EPhase::Press, Field, Aim, 1, 0));
	TestTrue(TEXT("Other hand"), Panel->SendPanelRay(EPhase::Press, Field, Aim, 1, 1));
	TestTrue(TEXT("Another user, same pointer"), Panel->SendPanelRay(EPhase::Press, Field, Aim, 2, 0));
	TestTrue(TEXT("Outside drag remains captured"), Panel->SendPanelRay(EPhase::Move, Outside, Aim, 1, 0));
	TestFalse(TEXT("Tracking loss cancels one contact"), Panel->SendPanelRay(EPhase::Move, Field, Parallel, 1, 0));
	TestFalse(TEXT("Canceled hand cannot click"), Panel->SendPanelRay(EPhase::Release, Field, Aim, 1, 0));
	TestTrue(TEXT("Explicit cancel ignores the ray"), Panel->SendPanelRay(EPhase::Cancel, Field, Parallel, 1, 1));
	TestTrue(TEXT("Other user remains active"), Panel->SendPanelRay(EPhase::Release, Field, Aim, 2, 0));
	TestTrue(TEXT("Reacquire after cancellation"), Panel->SendPanelRay(EPhase::Press, Field, Aim, 1, 0));
	Panel->Close();
	TestFalse(TEXT("Closing during a press retires it"), Panel->SendPanelRay(EPhase::Release, Field, Aim, 1, 0));
	return Session.Pulse(*this, View);
}

#endif // WITH_DEV_AUTOMATION_TESTS
