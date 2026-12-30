// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "GameFramework/Actor.h"
#include "VaCuusFjord.generated.h"

/** Optional game camera and level for the uncooked vault demo. */
UCLASS(Transient, NotBlueprintable)
class AVaCuusFjord final : public AActor
{
	GENERATED_BODY()

public:
	AVaCuusFjord();
	bool Build();
	void SetNight(bool bNight);
	void SetMoving(bool bMoving);
	virtual void Tick(float Seconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void UpdateScene(float Seconds);

	TWeakObjectPtr<AActor> PreviousTarget;
	TWeakObjectPtr<APlayerController> Player;

	UPROPERTY(Transient)
	TObjectPtr<class UDirectionalLightComponent> Sun;

	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> Surface;

	bool bTravel = true;
	float Time = 0.f;
	float Dusk = 0.f;
	float TargetDusk = 0.f;
};
