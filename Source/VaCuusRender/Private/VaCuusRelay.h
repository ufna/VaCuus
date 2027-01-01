// Copyright 2027 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "GameFramework/Actor.h"
#include "VaCuusJsValue.h"

#include "VaCuusRelay.generated.h"

class AVaCuusFjord;
class UVaCuusView;
class UVaCuusWorldComponent;
class UFXSystemComponent;

/** In-level version of Gear Relay. Only instructions and status use the screen view. */
UCLASS(Transient, NotBlueprintable)
class AVaCuusRelay final : public AActor
{
	GENERATED_BODY()
public:
	AVaCuusRelay();
	static AActor* Spawn(UWorld* World, UVaCuusView* Overlay);
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float Seconds) override;

private:
	void Loaded(UVaCuusView* View, bool bLoaded);
	void Sync(UVaCuusView* View);
	void UpdateLayout();
	void Tour(float Seconds);
	bool Press(int32 MeasureId);

	UFUNCTION()
	void OnCommand(FName Name, const TArray<FVaCuusJsKeyValue>& Payload);

	TWeakObjectPtr<AVaCuusFjord> Fjord;
	TWeakObjectPtr<UVaCuusView> HUD;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UVaCuusWorldComponent>> Panels;
	TWeakObjectPtr<UFXSystemComponent> Sparks;
	int32 Current = 0;
	int32 Equipped = 0;
	int32 Shot = 0;
	int32 Beat = 0;
	float Clock = 0;
	float TourTime = 0;
	float Separation = 0;
	bool bOpen = false;
	bool bQuiet = false;
	bool bTour = false;
	bool bRecord = false;
	bool bAwaitingBurst = false;
};
