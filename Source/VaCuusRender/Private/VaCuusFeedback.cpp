// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusFeedback.h"

#include "Engine/GameInstance.h"
#include "GameFramework/ForceFeedbackEffect.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "VaCuusView.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(VaCuusFeedback)

bool UVaCuusFeedback::BindToView(UVaCuusView* View, APlayerController* LocalPlayer)
{
	check(IsInGameThread());
	Unbind();
	if (!IsValid(View) || !View->IsViewValid() ||
		(LocalPlayer && (!IsValid(LocalPlayer) || !LocalPlayer->IsLocalController() ||
			LocalPlayer->GetGameInstance() != View->GetTypedOuter<UGameInstance>())))
	{
		return false;
	}

	BoundView = View;
	Player = LocalPlayer;
	View->OnJsEvent.AddDynamic(this, &UVaCuusFeedback::HandleCue);
	return true;
}

void UVaCuusFeedback::Unbind()
{
	check(IsInGameThread());
	if (UVaCuusView* View = BoundView.Get())
	{
		View->OnJsEvent.RemoveDynamic(this, &UVaCuusFeedback::HandleCue);
	}
	if (PulseHandle && Player.IsValid())
	{
		Player->PlayDynamicForceFeedback(0.f, 0.f, true, true, true, true, EDynamicForceFeedbackAction::Stop, PulseHandle);
	}
	PulseHandle = 0;
	BoundView.Reset();
	Player.Reset();
	LastPlayed.Reset();
}

void UVaCuusFeedback::HandleCue(FName Name, const TArray<FVaCuusJsKeyValue>& Payload)
{
	check(IsInGameThread());
	static const FName CueEvent(TEXT("cue"));
	if (Name != CueEvent || Payload.Num() != 1 || !Payload[0].Key.Equals(TEXT("name")) ||
		Payload[0].Value.Kind != EVaCuusJsValueKind::String)
	{
		return;
	}

	// Every configured cue already has a name. Never intern arbitrary strings from the document.
	const FString& Key = Payload[0].Value.String;
	if (!Key.IsEmpty() && Key.Len() < NAME_SIZE && Key.Len() == FCString::Strlen(*Key))
	{
		PlayCue(FName(*Key, FNAME_Find));
	}
}

bool UVaCuusFeedback::PlayCue(FName CueName)
{
	check(IsInGameThread());
	UVaCuusView* View = BoundView.Get();
	const FVaCuusFeedbackCue* Entry = Cues.Find(CueName);
	if (!View || !View->IsViewValid() || CueName.IsNone() || !Entry)
	{
		return false;
	}

	const double Now = FPlatformTime::Seconds();
	const double* Previous = LastPlayed.Find(CueName);
	if (Previous && Now - *Previous < Entry->CooldownSeconds)
	{
		return false;
	}
	LastPlayed.Add(CueName, Now);

	UGameInstance* Game = View->GetTypedOuter<UGameInstance>();
	APlayerController* Controller = Player.Get();
	if (bAudioEnabled && IsValid(Entry->Sound) && Game && Game->GetWorld() &&
		FMath::IsFinite(Entry->Volume) && Entry->Volume > 0.f)
	{
		UGameplayStatics::PlaySound2D(Game, Entry->Sound, FMath::Min(Entry->Volume, 1.f), 1.f, 0.f, nullptr, Controller, true);
	}
	if (bHapticsEnabled && Controller && Controller->IsLocalController() && Controller->GetGameInstance() == Game)
	{
		// During pause the controller advances only explicitly opted-in effects
		// (PlayerController.cpp:4751-4774). A dynamic pulse would play late on resume.
		if (IsValid(Entry->ForceFeedback))
		{
			FForceFeedbackParameters Params;
			Params.bPlayWhilePaused = true;
			Params.bIgnoreTimeDilation = true;
			Controller->ClientPlayForceFeedback(Entry->ForceFeedback, Params);
		}
		else if (FMath::IsFinite(Entry->PulseStrength) && Entry->PulseStrength > 0.f &&
			FMath::IsFinite(Entry->PulseSeconds) && Entry->PulseSeconds > 0.f && !UGameplayStatics::IsGamePaused(Controller))
		{
			PulseHandle = Controller->PlayDynamicForceFeedback(FMath::Min(1.f, Entry->PulseStrength),
				FMath::Min(1.f, Entry->PulseSeconds), true, true, true, true, EDynamicForceFeedbackAction::Start, PulseHandle);
		}
	}
	OnCue.Broadcast(CueName);
	return true;
}
