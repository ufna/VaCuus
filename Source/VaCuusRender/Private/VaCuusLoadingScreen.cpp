// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusLoadingScreen.h"

#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StreamableManager.h"
#include "Framework/Application/SlateApplication.h"
#include "MoviePlayer.h"
#include "Styling/CoreStyle.h"
#include "VaCuusUMGWidget.h"
#include "VaCuusView.h"
#include "Widgets/Images/SThrobber.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(VaCuusLoadingScreen)

namespace VaCuusLoading
{
static const TCHAR* Document = TEXT(R"(<rml>
<head><style>
body { display: block; width: 100%; height: 100%; font-family: LatoLatin; font-size: 20dp; color: #f3f6fc; }
div { display: block; }
#curtain { width: 100%; height: 100%; background-color: #091422; }
#panel { position: absolute; left: 20%; width: 60%; bottom: 14%; }
#label { margin-right: 72dp; word-break: break-word; }
#number { position: absolute; right: 0; top: 0; color: #74edd2; }
#track { width: 100%; height: 6dp; margin-top: 16dp; background-color: #24374a; }
#fill { height: 100%; background-color: #74edd2; }
</style></head>
<body data-model="loading">
<div id="curtain" data-style-opacity="Opacity">
	<div id="panel">
		<div id="label">{{Label}}</div><div id="number">{{Percent}}%</div>
		<div id="track"><div id="fill" data-style-width="Percent + '%'"/></div>
	</div>
</div>
</body></rml>)");

static FText ResolveLabel(const FText& Label)
{
	return Label.IsEmpty() ? NSLOCTEXT("VaCuusLoading", "Loading", "Loading") : Label;
}

static float Duration(float Seconds)
{
	return FMath::IsFinite(Seconds) ? FMath::Max(0.f, Seconds) : 0.f;
}
}

bool UVaCuusLoadingScreen::ShowLoadingScreen(const FVaCuusLoadingOptions& Options)
{
	check(IsInGameThread());
	UGameInstance* Game = GetGameInstance();
	UGameViewportClient* Client = Game ? Game->GetGameViewportClient() : nullptr;
	if (Widget || !IsValid(Client) || !FSlateApplication::IsInitialized() || !Client->GetWindow().IsValid())
	{
		return false;
	}

	Widget = NewObject<UVaCuusWidget>(Game);
	Widget->bAutoLoadDocument = false;
	Widget->bTakesKeyboardFocus = false;
	Widget->SetVisibility(ESlateVisibility::HitTestInvisible);
	Overlay = Widget->TakeWidget();
	UVaCuusView* View = Widget->GetView();
	Settings = Options;
	Settings.FadeInSeconds = VaCuusLoading::Duration(Options.FadeInSeconds);
	Settings.FadeOutSeconds = VaCuusLoading::Duration(Options.FadeOutSeconds);
	Settings.MinimumSeconds = FMath::Max(Settings.FadeInSeconds, VaCuusLoading::Duration(Options.MinimumSeconds));
	Elapsed = ExitElapsed = 0.f;
	State = {};
	State.Label = VaCuusLoading::ResolveLabel(Options.Label);
	State.Opacity = Settings.FadeInSeconds > 0.f ? 0.f : 1.f;
	if (!View || !View->BindOrUpdateModel(TEXT("loading"), FVaCuusLoadingState::StaticStruct(), &State))
	{
		HideLoadingScreen();
		return false;
	}

	FVector2D Size = FVector2D::ZeroVector;
	Client->GetViewportSize(Size);
	View->Resize(FIntPoint(FMath::RoundToInt(Size.X), FMath::RoundToInt(Size.Y)));
	View->OnLoadCompleted.AddUObject(this, &UVaCuusLoadingScreen::OnDocumentLoaded);
	if (Settings.DocumentPath.IsEmpty())
	{
		View->LoadDocumentFromMemory(VaCuusLoading::Document);
	}
	else
	{
		View->LoadDocument(Settings.DocumentPath);
	}

	Viewport = Client;
	Client->AddViewportWidgetContent(Overlay.ToSharedRef(), Settings.ZOrder);
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UVaCuusLoadingScreen::TickLoading));
	return true;
}

void UVaCuusLoadingScreen::OnDocumentLoaded(UVaCuusView* View, bool bSuccess)
{
	check(IsInGameThread());
	if (!bSuccess && View == GetLoadingView() && View->IsViewValid() && !Settings.DocumentPath.IsEmpty())
	{
		Settings.DocumentPath.Reset();
		View->LoadDocumentFromMemory(VaCuusLoading::Document);
	}
}

bool UVaCuusLoadingScreen::ShowForHandle(const TSharedPtr<FStreamableHandle>& Handle, const FVaCuusLoadingOptions& Options)
{
	check(IsInGameThread());
	if (!Handle || !Handle->IsActive() || !ShowLoadingScreen(Options))
	{
		return false;
	}
	Request = Handle;
	SampleRequest();
	PublishState();
	return true;
}

void UVaCuusLoadingScreen::SampleRequest()
{
	// A stalled handle has no in-flight streamables yet. Its loaded count can equal
	// the entire list before it even starts (StreamableManager.cpp:743-755,1032-1036,2232-2239).
	State.bFinished = Request->HasLoadCompleted();
	SampleProgress(Request->IsStalled() ? 0.f : Request->GetProgress());
}

void UVaCuusLoadingScreen::SampleProgress(float Fraction)
{
	if (FMath::IsFinite(Fraction))
	{
		State.Progress = FMath::Clamp(Fraction, 0.f, 1.f);
		State.Percent = FMath::FloorToInt(State.Progress * 100.f);
	}
}

void UVaCuusLoadingScreen::SetLoadingProgress(float Fraction)
{
	check(IsInGameThread());
	if (Widget && !Request && !State.bFinished)
	{
		SampleProgress(Fraction);
		PublishState();
	}
}

void UVaCuusLoadingScreen::FinishLoading()
{
	check(IsInGameThread());
	if (Widget && !Request && !State.bFinished)
	{
		State.bFinished = true;
		SampleProgress(1.f);
		PublishState();
	}
}

void UVaCuusLoadingScreen::PublishState()
{
	if (UVaCuusView* View = GetLoadingView())
	{
		static const FName Model(TEXT("loading"));
		View->UpdateModel(Model, FVaCuusLoadingState::StaticStruct(), &State);
	}
}

bool UVaCuusLoadingScreen::TickLoading(float DeltaSeconds)
{
	check(IsInGameThread());
	UVaCuusView* View = GetLoadingView();
	if (!View || !View->IsViewValid() || !Viewport.IsValid() || Viewport.Get() != GetGameInstance()->GetGameViewportClient() ||
		(Request && Request->WasCanceled()))
	{
		HideLoadingScreen();
		return false;
	}

	if (Request && !State.bFinished)
	{
		SampleRequest();
	}

	const float Delta = VaCuusLoading::Duration(DeltaSeconds);
	Elapsed += Delta;
	if (State.bFinished && Elapsed >= Settings.MinimumSeconds)
	{
		ExitElapsed += FMath::Min(Delta, Elapsed - Settings.MinimumSeconds);
		if (ExitElapsed >= Settings.FadeOutSeconds)
		{
			HideLoadingScreen();
			return false;
		}
		State.Opacity = 1.f - ExitElapsed / Settings.FadeOutSeconds;
	}
	else if (Settings.FadeInSeconds > 0.f)
	{
		State.Opacity = FMath::Min(Elapsed / Settings.FadeInSeconds, 1.f);
	}
	PublishState();
	return true;
}

UVaCuusView* UVaCuusLoadingScreen::GetLoadingView() const
{
	check(IsInGameThread());
	return Widget ? Widget->GetView() : nullptr;
}

FVaCuusLoadingState UVaCuusLoadingScreen::GetLoadingState() const
{
	check(IsInGameThread());
	return State;
}

void UVaCuusLoadingScreen::HideLoadingScreen()
{
	check(IsInGameThread());
	FTSTicker::RemoveTicker(Ticker);
	Ticker.Reset();
	if (Viewport.IsValid() && Overlay)
	{
		Viewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
	}
	if (UVaCuusView* View = GetLoadingView())
	{
		View->OnLoadCompleted.RemoveAll(this);
	}
	if (Widget)
	{
		Widget->ReleaseSlateResources(true);
		Widget = nullptr;
	}
	Overlay.Reset();
	Viewport.Reset();
	Request.Reset();
	State = {};
	Settings = {};
}

void UVaCuusLoadingScreen::Deinitialize()
{
	check(IsInGameThread());
	HideLoadingScreen();
	Super::Deinitialize();
}

bool UVaCuusLoadingScreen::PrepareMapLoadingScreen(const FText& Label)
{
	check(IsInGameThread());
	IGameMoviePlayer* Movies = IsMoviePlayerEnabled() ? GetMoviePlayer() : nullptr;
	if (!Movies || !Movies->IsInitialized() || Movies->IsMovieCurrentlyPlaying() ||
		Movies->LoadingScreenIsPrepared() || !FSlateApplication::IsInitialized())
	{
		return false;
	}

	// MoviePlayer moves the widget into its virtual window and starts a Slate loading
	// thread (DefaultGameMoviePlayer.cpp:384-410). No bound attributes, UObjects,
	// streamable handles or VaCuus frame pump may be needed to animate this tree.
	FLoadingScreenAttributes Screen;
	Screen.bAutoCompleteWhenLoadingCompletes = true;
	Screen.bAllowEngineTick = false;
	Screen.WidgetLoadingScreen =
		SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.003f, 0.007f, 0.016f))
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(STextBlock).Text(VaCuusLoading::ResolveLabel(Label))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 20))
				.ColorAndOpacity(FLinearColor::White)
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 16.f, 0.f, 0.f)
			[
				SNew(SThrobber).Animate(SThrobber::VerticalAndOpacity)
			]
		];
	Movies->SetupLoadingScreen(Screen);
	return Movies->LoadingScreenIsPrepared();
}
