// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "Components/ActorComponent.h"

#include "VaCuusMediaSurface.generated.h"

class UMediaPlayer;
class UMediaSource;
class UMediaTexture;

UENUM(BlueprintType)
enum class EVaCuusMediaState : uint8
{
	Closed,
	Opening,
	Playing,
	Paused,
	Ended,
	Failed
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FVaCuusMediaStateChanged, EVaCuusMediaState, State);

/** One Media Framework player on an unreal:// image. No decoder or audio device dependency. */
UCLASS(ClassGroup="UserInterface", meta=(BlueprintSpawnableComponent, DisplayName="VaCuus Media Surface"))
class VACUUSRENDER_API UVaCuusMediaSurface : public UActorComponent
{
	GENERATED_BODY()

public:
	UVaCuusMediaSurface();

	UPROPERTY(BlueprintAssignable, Category="VaCuus|Media")
	FVaCuusMediaStateChanged OnMediaStateChanged;

	/** Asynchronous. A successful request can still end in Failed. Close before reusing this surface. */
	UFUNCTION(BlueprintCallable, Category="VaCuus|Media")
	bool OpenMedia(UMediaSource* Source, const FString& TextureKey, bool bLoop = true, bool bStartPlaying = true);

	/** Use an external player. Either supply its New Style Output texture or let the component create one. */
	UFUNCTION(BlueprintCallable, Category="VaCuus|Media")
	bool BindMediaPlayer(UMediaPlayer* ExistingPlayer, const FString& TextureKey, UMediaTexture* ExistingTexture = nullptr);

	UFUNCTION(BlueprintCallable, Category="VaCuus|Media")
	bool SetMediaPlaying(bool bPlay);

	UFUNCTION(BlueprintCallable, Category="VaCuus|Media")
	bool SeekMedia(float Seconds);

	UFUNCTION(BlueprintCallable, Category="VaCuus|Media")
	void CloseMedia();

	UFUNCTION(BlueprintPure, Category="VaCuus|Media")
	EVaCuusMediaState GetMediaState() const { return State; }

	/** True after decoded video has replaced the initial clear texture. */
	UFUNCTION(BlueprintPure, Category="VaCuus|Media")
	bool HasVideoFrame() const { return bHasFrame; }

	UFUNCTION(BlueprintPure, Category="VaCuus|Media")
	UMediaPlayer* GetMediaPlayer() const { return Player; }

	UFUNCTION(BlueprintPure, Category="VaCuus|Media")
	UMediaTexture* GetMediaTexture() const { return Texture; }

	virtual void OnUnregister() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

private:
	bool Bind(UMediaPlayer* Media, const FString& TextureKey, UMediaTexture* External, bool bOwnPlayer);
	void SetState(EVaCuusMediaState NewState);
	void Release();

	UFUNCTION()
	void OpenFailed(FString Url);

	UFUNCTION()
	void EndReached();

	UPROPERTY(Transient)
	TObjectPtr<UMediaPlayer> Player;

	UPROPERTY(Transient)
	TObjectPtr<UMediaTexture> Texture;

	EVaCuusMediaState State = EVaCuusMediaState::Closed;
	FString Key;
	FTimespan LastTime = FTimespan::Zero();
	bool bOwnsPlayer = false;
	bool bOwnsTexture = false;
	bool bHasFrame = false;
	bool bFailed = false;
	bool bEnded = false;
};
