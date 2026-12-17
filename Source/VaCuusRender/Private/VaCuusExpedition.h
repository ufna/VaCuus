// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "Components/ActorComponent.h"
#include "GameFramework/SaveGame.h"
#include "VaCuusJsValue.h"

#include "VaCuusExpedition.generated.h"

class UVaCuusFeedback;
class UVaCuusGameSettings;
class UVaCuusMediaSurface;
class UVaCuusPartyPreviewComponent;
class UVaCuusView;

UCLASS()
class UVaCuusExpeditionSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY(SaveGame)
	FString Data;

	static bool IsValidPayload(const FString& Value);
};

/** Development-only controller for the playable Expedition document. */
UCLASS()
class UVaCuusExpedition final : public UActorComponent
{
	GENERATED_BODY()

public:
	UVaCuusExpedition();
	static AActor* Spawn(UWorld* World, UVaCuusView* View);
	virtual void OnUnregister() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

private:
	void Attach(UVaCuusView* View, UVaCuusPartyPreviewComponent* Preview);
	void DocumentLoaded(UVaCuusView* View, bool bLoaded);

	UFUNCTION()
	void OnRequest(FName Event, const TArray<FVaCuusJsKeyValue>& Payload);

	UFUNCTION()
	void OptionsChanged();

	void ReplySettings(bool bSuccess);
	void ReplySlot(int32 Slot, FString Data, bool bSuccess);
	void SendReady();
	bool ArrangeParty();
	void UpdateMotion();

	UPROPERTY(Transient)
	TObjectPtr<UVaCuusFeedback> Feedback;

	UPROPERTY(Transient)
	TObjectPtr<UVaCuusGameSettings> Settings;

	UPROPERTY(Transient)
	TObjectPtr<UVaCuusPartyPreviewComponent> Party;

	UPROPERTY(Transient)
	TObjectPtr<UVaCuusMediaSurface> Sky;

	TWeakObjectPtr<UVaCuusView> Document;
	int32 Skins[3] = {0, 1, 2};
	int32 Size = 3;
	int32 Leader = 0;
	int32 Lighting = 0;
	bool bSceneReady = false;
	bool bLastVideo = false;
	bool bLoadedDocument = false;
	bool bSkyRequested = true;
};
