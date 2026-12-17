// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusMediaSurface.h"

#include "VaCuusTextureRegistry.h"
#include "MediaPlayer.h"
#include "MediaSource.h"
#include "MediaTexture.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(VaCuusMediaSurface)

UVaCuusMediaSurface::UVaCuusMediaSurface()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bTickEvenWhenPaused = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

bool UVaCuusMediaSurface::Bind(UMediaPlayer* Media, const FString& TextureKey, UMediaTexture* External, bool bOwnPlayer)
{
	check(IsInGameThread());
	if (!IsRegistered() || Player || !IsValid(Media) || GetNetMode() == NM_DedicatedServer ||
		TextureKey.TrimStartAndEnd().IsEmpty() ||
		(External && (!IsValid(External) || External->GetMediaPlayer() != Media || !External->NewStyleOutput)))
	{
		return false;
	}
	const auto Snapshot = FVaCuusTextureRegistry::GetSnapshot_GameThread();
	if (Snapshot && Snapshot->KeyToBinding.Contains(TextureKey)) return false;

	UMediaTexture* Output = External;
	if (!Output)
	{
		Output = NewObject<UMediaTexture>(this, NAME_None, RF_Transient);
		// The UI uses a regular Texture2D sampler. The legacy external texture path
		// needs a separate registry and a different shader (MediaTexture.cpp:204-210).
		Output->NewStyleOutput = true;
		Output->AutoClear = true;
		Output->SetMediaPlayer(Media);
		Output->UpdateResource();
	}
	if (!FVaCuusTextureRegistry::RegisterTexture(TextureKey, Output, false,
		EVaCuusTextureEncoding::EncodeFromLinear, EVaCuusTextureAlpha::Opaque))
	{
		if (!External) Output->SetMediaPlayer(nullptr);
		return false;
	}
	Key = TextureKey;
	Player = Media;
	Texture = Output;
	bOwnsPlayer = bOwnPlayer;
	bOwnsTexture = !External;
	Player->OnMediaOpenFailed.AddDynamic(this, &UVaCuusMediaSurface::OpenFailed);
	Player->OnEndReached.AddDynamic(this, &UVaCuusMediaSurface::EndReached);
	SetComponentTickEnabled(true);
	return true;
}

bool UVaCuusMediaSurface::BindMediaPlayer(UMediaPlayer* ExistingPlayer, const FString& TextureKey, UMediaTexture* ExistingTexture)
{
	if (!Bind(ExistingPlayer, TextureKey, ExistingTexture, false)) return false;
	SetState(EVaCuusMediaState::Opening);
	return true;
}

bool UVaCuusMediaSurface::OpenMedia(UMediaSource* Source, const FString& TextureKey, bool bLoop, bool bStartPlaying)
{
	check(IsInGameThread());
	if (!IsRegistered() || Player || !IsValid(Source) || GetNetMode() == NM_DedicatedServer) return false;
	auto* Media = NewObject<UMediaPlayer>(this, NAME_None, RF_Transient);
	if (!Media->CanPlaySource(Source) || !Bind(Media, TextureKey, nullptr, true))
	{
		SetState(EVaCuusMediaState::Failed);
		return false;
	}
	Media->PlayOnOpen = bStartPlaying;
	Media->SetLooping(bLoop);
	if (!Media->OpenSource(Source))
	{
		Release();
		SetState(EVaCuusMediaState::Failed);
		return false;
	}
	SetState(EVaCuusMediaState::Opening);
	return true;
}

void UVaCuusMediaSurface::SetState(EVaCuusMediaState NewState)
{
	if (NewState == State) return;
	State = NewState;
	OnMediaStateChanged.Broadcast(State);
}

void UVaCuusMediaSurface::OpenFailed(FString Url)
{
	bFailed = true;
}

void UVaCuusMediaSurface::EndReached()
{
	bEnded = Player && !Player->IsLooping();
}

bool UVaCuusMediaSurface::SetMediaPlaying(bool bPlay)
{
	check(IsInGameThread());
	if (!Player) return false;
	if (bOwnsPlayer && !Player->IsReady())
	{
		Player->PlayOnOpen = bPlay;
		return !bFailed;
	}
	if (!Player->IsReady()) return false;
	if (bPlay && bEnded && !Player->Rewind()) return false;
	if (!(bPlay ? Player->Play() : Player->Pause())) return false;
	bEnded = false;
	return true;
}

bool UVaCuusMediaSurface::SeekMedia(float Seconds)
{
	check(IsInGameThread());
	if (!Player || !Player->IsReady() || !FMath::IsFinite(Seconds) || Seconds < 0 ||
		Seconds > Player->GetDuration().GetTotalSeconds() || !Player->SupportsSeeking()) return false;
	if (!Player->Seek(FTimespan::FromSeconds(Seconds))) return false;
	bEnded = false;
	FVaCuusTextureRegistry::MarkTextureDirty(Key);
	return true;
}

void UVaCuusMediaSurface::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (!Player) return;
	if (bFailed || Player->HasError() || !FVaCuusTextureRegistry::IsRegisteredTexture(Key, Texture) ||
		Texture->GetMediaPlayer() != Player)
	{
		Release();
		SetState(EVaCuusMediaState::Failed);
		return;
	}

	const FTimespan Time = Player->GetTime();
	const bool bVideo = Player->IsReady() && Texture->GetWidth() > 2 && Texture->GetHeight() > 2;
	const bool bPlaying = Player->IsPlaying();
	if (bVideo != bHasFrame || bPlaying || Time != LastTime || State == EVaCuusMediaState::Playing)
		FVaCuusTextureRegistry::MarkTextureDirty(Key);
	bHasFrame = bVideo;
	LastTime = Time;
	if (bPlaying) bEnded = false;
	SetState(bEnded ? EVaCuusMediaState::Ended : bPlaying ? EVaCuusMediaState::Playing :
		Player->IsReady() ? EVaCuusMediaState::Paused : EVaCuusMediaState::Opening);
}

void UVaCuusMediaSurface::Release()
{
	SetComponentTickEnabled(false);
	if (Player)
	{
		Player->OnMediaOpenFailed.RemoveDynamic(this, &UVaCuusMediaSurface::OpenFailed);
		Player->OnEndReached.RemoveDynamic(this, &UVaCuusMediaSurface::EndReached);
		if (bOwnsPlayer) Player->Close();
	}
	if (Texture)
	{
		if (FVaCuusTextureRegistry::IsRegisteredTexture(Key, Texture))
			FVaCuusTextureRegistry::UnregisterTexture(Key);
		if (bOwnsTexture) Texture->SetMediaPlayer(nullptr);
	}
	Texture = nullptr;
	Player = nullptr;
	Key.Reset();
	LastTime = FTimespan::Zero();
	bHasFrame = bFailed = bEnded = bOwnsPlayer = bOwnsTexture = false;
}

void UVaCuusMediaSurface::CloseMedia()
{
	check(IsInGameThread());
	Release();
	SetState(EVaCuusMediaState::Closed);
}

void UVaCuusMediaSurface::OnUnregister()
{
	Release();
	State = EVaCuusMediaState::Closed;
	Super::OnUnregister();
}
