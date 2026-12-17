// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "VaCuus.h"
#include "VaCuusEngine.h"
#include "VaCuusFeedback.h"
#include "VaCuusLoadingScreen.h"
#include "VaCuusRmlDocumentHost.h"
#include "VaCuusSlateElement.h"
#include "VaCuusSubsystem.h"
#include "VaCuusUIThread.h"
#include "VaCuusView.h"

#include "Engine/Engine.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/ForceFeedbackEffect.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformProcess.h"
#include "Layout/Children.h"
#include "Misc/EngineVersionComparison.h"
#include "Misc/ScopeExit.h"
#include "Slate/SceneViewport.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"

namespace VaCuusFeedbackLoadingTest
{
struct FGame
{
	TStrongObjectPtr<UGameInstance> Instance{NewObject<UGameInstance>(GEngine)};

	FGame()
	{
		Instance->InitializeStandalone();
	}

	~FGame()
	{
		UWorld* World = Instance->GetWorld();
		Instance->GetWorldContext()->GameViewport = nullptr;
		Instance->Shutdown();
		if (World)
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		FVaCuusModule::Get().StopUIThread();
	}

	bool RunFrames(FVaCuusUIThread& Thread) const
	{
		// A coalesced wake can complete a frame already in progress at enqueue time.
		for (int32 Index = 0; Index < 2; ++Index)
		{
			const uint64 Target = Thread.GetFrameCount() + 1;
			Thread.Trigger();
			if (!Thread.WaitForFrameCount(Target, 5.0)) return false;
		}
		return true;
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusFeedbackCueTest, "VaCuus.Game.Feedback.ViewCues",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusFeedbackCueTest::RunTest(const FString& Parameters)
{
	if (!FSlateApplication::IsInitialized() || !FPlatformProcess::SupportsMultithreading())
	{
		AddInfo(TEXT("Skipped, requires Slate and a UI worker"));
		return true;
	}
	if (!TestFalse(TEXT("UI thread starts idle"), FVaCuusEngine::Get().IsInitialized())) return false;
	VaCuusFeedbackLoadingTest::FGame Game;
	UVaCuusSubsystem* UI = Game.Instance->GetSubsystem<UVaCuusSubsystem>();
	FVaCuusUIThread* Thread = FVaCuusModule::Get().GetOrStartUIThread();
	if (!TestNotNull(TEXT("UI subsystem"), UI) || !TestNotNull(TEXT("UI thread"), Thread)) return false;

	auto NewView = [UI]()
	{
		return UI->CreateView(MakeUnique<FVaCuusRmlDocumentHost>(MakeShared<FVaCuusSlateElement>()), FIntPoint(320, 200));
	};
	UVaCuusView* First = NewView();
	UVaCuusView* Second = NewView();
	// Even a local ClientPlayForceFeedback RPC goes through ProcessEvent. The dummy
	// world from InitializeStandalone has not enabled actor calls (Actor.cpp:1523-1538,
	// World.cpp:6023-6025). Use the same initialization as a playable level.
	UWorld* World = Game.Instance->GetWorld();
	World->InitializeActorsForPlay(FURL());
	if (!TestTrue(TEXT("Controller RPCs enabled"), World->AreActorsInitialized())) return false;
	APlayerController* Player = World->SpawnActor<APlayerController>();
	if (!TestTrue(TEXT("Two views and a controller"), First && Second && Player)) return false;
	Player->SetAsLocalPlayerController();

	TArray<FName> Accepted;
	TStrongObjectPtr<UVaCuusFeedback> Feedback(NewObject<UVaCuusFeedback>(Game.Instance.Get()));
	Feedback->OnCue.AddLambda([&Accepted](FName Name) { Accepted.Add(Name); });
	FVaCuusFeedbackCue& Reward = Feedback->Cues.Add(TEXT("reward"));
	Reward.ForceFeedback = NewObject<UForceFeedbackEffect>(Feedback.Get());
	Reward.CooldownSeconds = 60.f;
	Feedback->Cues.Add(TEXT("hover")).CooldownSeconds = 0.f;
	if (!TestTrue(TEXT("Bind to first view"), Feedback->BindToView(First, Player))) return false;
	ON_SCOPE_EXIT { Feedback->Unbind(); };

	FVaCuusJsKeyValue Item;
	Item.Key = TEXT("name");
	Item.Value = FVaCuusJsValue::MakeString(TEXT("reward"));
	Second->OnJsEvent.Broadcast(TEXT("cue"), {Item});
	First->OnJsEvent.Broadcast(TEXT("other"), {Item});
	First->OnJsEvent.Broadcast(TEXT("cue"), {Item, Item});
	Item.Value = FVaCuusJsValue::MakeString(TEXT("unknown"));
	First->OnJsEvent.Broadcast(TEXT("cue"), {Item});
	Item.Value = FVaCuusJsValue::MakeNumber(1.0);
	First->OnJsEvent.Broadcast(TEXT("cue"), {Item});
	TestTrue(TEXT("Unbound, malformed and unknown requests are silent"), Accepted.IsEmpty());

	if (Thread->HasScriptHost())
	{
		First->LoadDocumentFromMemory(TEXT("<rml><head><script>"
			"vacuus.emit('cue',{name:'reward'}); vacuus.emit('cue',{name:'reward'});"
			"vacuus.emit('cue',{name:'hover'});</script></head><body/></rml>"));
		if (!TestTrue(TEXT("Document executed"), Game.RunFrames(*Thread))) return false;
		TestTrue(TEXT("Delivery waits for game-thread drain"), Accepted.IsEmpty());
		UI->Tick(0.016f);
	}
	else
	{
		AddInfo(TEXT("JS disabled, testing delivery from the game-side delegate"));
		Item.Value = FVaCuusJsValue::MakeString(TEXT("reward"));
		First->OnJsEvent.Broadcast(TEXT("cue"), {Item});
		First->OnJsEvent.Broadcast(TEXT("cue"), {Item});
		Item.Value = FVaCuusJsValue::MakeString(TEXT("hover"));
		First->OnJsEvent.Broadcast(TEXT("cue"), {Item});
	}
	TestTrue(TEXT("Cooldown suppresses only the duplicate reward"),
		Accepted == TArray<FName>{TEXT("reward"), TEXT("hover")});
	if (TestEqual(TEXT("One real controller effect"), Player->ActiveForceFeedbackEffects.Num(), 1))
	{
		const auto& Effect = Player->ActiveForceFeedbackEffects[0];
		TestTrue(TEXT("Configured one-shot can play in pause menus"),
			Effect.ForceFeedbackEffect == Feedback->Cues.FindChecked(TEXT("reward")).ForceFeedback &&
			Effect.Parameters.bPlayWhilePaused && !Effect.Parameters.bLooping);
	}
	Feedback->bHapticsEnabled = false;
	TestTrue(TEXT("Rebind"), Feedback->BindToView(Second, Player));
	Accepted.Reset();
	Item.Value = FVaCuusJsValue::MakeString(TEXT("reward"));
	First->OnJsEvent.Broadcast(TEXT("cue"), {Item});
	TestTrue(TEXT("Old view disconnected"), Accepted.IsEmpty());
	Second->OnJsEvent.Broadcast(TEXT("cue"), {Item});
	TestEqual(TEXT("New view starts with no cooldown"), Accepted.Num(), 1);
	TestEqual(TEXT("Haptics disabled, no additional controller effects"), Player->ActiveForceFeedbackEffects.Num(), 1);
	Feedback->Unbind();
	Second->OnJsEvent.Broadcast(TEXT("cue"), {Item});
	TestFalse(TEXT("Unbind disables game calls too"), Feedback->PlayCue(TEXT("hover")));
	TestEqual(TEXT("Unbound cue count unchanged"), Accepted.Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusLoadingScreenTest, "VaCuus.Game.Loading.ProgressAndTeardown",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusLoadingScreenTest::RunTest(const FString& Parameters)
{
	if (!FSlateApplication::IsInitialized() || !FPlatformProcess::SupportsMultithreading())
	{
		AddInfo(TEXT("Skipped, requires Slate and a UI worker"));
		return true;
	}
	if (!TestFalse(TEXT("UI thread starts idle"), FVaCuusEngine::Get().IsInitialized())) return false;
	VaCuusFeedbackLoadingTest::FGame Game;
	UVaCuusLoadingScreen* Screen = Game.Instance->GetSubsystem<UVaCuusLoadingScreen>();
	FVaCuusUIThread* Thread = FVaCuusModule::Get().GetOrStartUIThread();
	if (!TestNotNull(TEXT("Loading subsystem"), Screen) || !TestNotNull(TEXT("UI thread"), Thread)) return false;
	FVaCuusLoadingOptions Options;
	Options.FadeInSeconds = 0.5f;
	Options.MinimumSeconds = 1.f;
	Options.FadeOutSeconds = 0.5f;
	TestFalse(TEXT("No overlay without viewport"), Screen->ShowLoadingScreen(Options));
	TestFalse(TEXT("No MoviePlayer in editor"), Screen->PrepareMapLoadingScreen(FText::GetEmpty()));

	TStrongObjectPtr<UGameViewportClient> Client(NewObject<UGameViewportClient>(GEngine));
	const TSharedRef<SWindow> Window = SNew(SWindow);
	Game.Instance->GetWorldContext()->GameViewport = Client.Get();
#if UE_VERSION_OLDER_THAN(5, 8, 0)
	const TSharedRef<SOverlay> LegacyOverlay = SNew(SOverlay);
	Client->SetViewportOverlayWidget(Window, LegacyOverlay);
#else
	// CreateViewport associates the scene and creates the client's own overlay
	// (GameViewportClient.cpp:485-488,1304-1312). The window need never be shown.
	const TSharedRef<SViewport> ViewportWidget = SNew(SViewport);
	Window->SetContent(ViewportWidget);
	const TSharedRef<FSceneViewport> Scene = Client->CreateViewport(ViewportWidget);
	if (!TestTrue(TEXT("Viewport associated"), Client->GetGameViewport() == &Scene.Get())) return false;
#endif
	ON_SCOPE_EXIT { Screen->HideLoadingScreen(); };

	if (!TestTrue(TEXT("Manual loading starts"), Screen->ShowLoadingScreen(Options))) return false;
	TestFalse(TEXT("A second start cannot replace the first"), Screen->ShowLoadingScreen(Options));
	const TSharedPtr<SWidget> Slots = Screen->Overlay->GetParentWidget();
	if (!TestTrue(TEXT("Inserted in the viewport overlay"), Slots.IsValid())) return false;
	TestEqual(TEXT("Exactly one viewport slot"), Slots->GetChildren()->Num(), 1);
	UVaCuusView* View = Screen->GetLoadingView();
	if (!TestNotNull(TEXT("A VaCuus view backs the overlay"), View)) return false;
	View->Resize(FIntPoint(800, 450));
	Screen->SetLoadingProgress(-1.f);
	TestEqual(TEXT("Progress clamps low"), Screen->GetLoadingState().Percent, 0);
	Screen->SetLoadingProgress(0.5f);
	Screen->TickLoading(0.25f);
	TestEqual(TEXT("Halfway in"), Screen->GetLoadingState().Opacity, 0.5f);
	View->PublishModelUpdates();
	const TSharedRef<FVaCuusElementBoundsQuery> Query = MakeShared<FVaCuusElementBoundsQuery>();
	Query->ElementId = TEXT("fill");
	View->QueryElementBounds(Query);
	if (!TestTrue(TEXT("Progress document updated"), Game.RunFrames(*Thread))) return false;
	TestTrue(TEXT("Half of the 60% track fills 240 view pixels"),
		Query->State.load(std::memory_order_acquire) == FVaCuusElementBoundsQuery::EState::Found &&
		Query->bVisible && FMath::Abs(Query->Rect.Width() - 240) <= 1);
	Screen->SetLoadingProgress(2.f);
	TestEqual(TEXT("Progress clamps high"), Screen->GetLoadingState().Percent, 100);
	TestFalse(TEXT("Manual completion is explicit"), Screen->GetLoadingState().bFinished);
	Screen->FinishLoading();
	Screen->SetLoadingProgress(0.f);
	Screen->TickLoading(0.5f);
	TestEqual(TEXT("Fast load holds full opacity"), Screen->GetLoadingState().Opacity, 1.f);
	TestEqual(TEXT("Late progress ignored"), Screen->GetLoadingState().Percent, 100);
	Screen->TickLoading(0.5f);
	TestEqual(TEXT("Exit consumes only time past the minimum"), Screen->GetLoadingState().Opacity, 0.5f);
	Screen->TickLoading(0.25f);
	TestFalse(TEXT("Fade retires the view"), View->IsViewValid());
	TestEqual(TEXT("Fade removes the viewport slot"), Slots->GetChildren()->Num(), 0);

	FStreamableManager Manager;
	auto Stalled = [&Manager]()
	{
		return Manager.RequestAsyncLoad(FSoftObjectPath(TEXT("/Engine/EngineResources/DefaultTexture.DefaultTexture")),
			FStreamableDelegate(), FStreamableManager::DefaultAsyncLoadPriority, false, true);
	};
	TSharedPtr<FStreamableHandle> Request = Stalled();
	if (!TestTrue(TEXT("Observe a real async load"), Screen->ShowForHandle(Request, Options))) return false;
	Screen->SetLoadingProgress(0.7f);
	Screen->FinishLoading();
	Screen->TickLoading(1.f);
	TestTrue(TEXT("Only the request controls completion"), Request->IsStalled() &&
		!Screen->GetLoadingState().bFinished && Screen->GetLoadingState().Percent == 0);
	Request->StartStalledHandle();
	Request->WaitUntilComplete(5.f);
	if (!TestNotNull(TEXT("Engine texture loaded"), Request->GetLoadedAsset())) return false;
	Screen->TickLoading(0.25f);
	TestTrue(TEXT("Completion reaches 100% and fades"), Screen->GetLoadingState().bFinished &&
		Screen->GetLoadingState().Percent == 100 && Screen->GetLoadingState().Opacity == 0.5f);
	Screen->TickLoading(0.25f);
	TestTrue(TEXT("Game retains its active handle after fade"), Request->IsActive() && Slots->GetChildren()->Num() == 0);
	Request = Stalled();
	if (!TestTrue(TEXT("Observe a second request"), Screen->ShowForHandle(Request, Options))) return false;
	Request->CancelHandle();
	TestFalse(TEXT("Cancellation stops ticker"), Screen->TickLoading(0.01f));
	TestEqual(TEXT("Cancellation removes the slot"), Slots->GetChildren()->Num(), 0);
	TestTrue(TEXT("UI worker processed removals"), Game.RunFrames(*Thread));
	TestEqual(TEXT("No view leaks"), Thread->GetNumViews(), 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
