// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "VaCuusScenePreviewComponent.h"

#include "VaCuusVaultPreview.generated.h"

/** The reward screen shares one capture and one depth buffer across the chest, prize and burst. */
UCLASS()
class UVaCuusVaultPreview final : public UVaCuusScenePreviewComponent
{
	GENERATED_BODY()

public:
	static AActor* Spawn(UWorld* World, UVaCuusView* View);
	virtual void OnUnregister() override;

protected:
	virtual bool AdvancePreviewPose(float Seconds) override;

private:
	void OnDocumentLoaded(UVaCuusView* View, bool bLoaded);
	void ResetChest();
	void StopBurst();
	void SetHeld(bool bHeld);

	UFUNCTION()
	void OnVaultEvent(FName Name, const TArray<FVaCuusJsKeyValue>& Payload);

	TWeakObjectPtr<UVaCuusView> VaultView;
	TWeakObjectPtr<UFXSystemComponent> Burst;
	TWeakObjectPtr<UFXSystemComponent> Sparks;
	FVector Hinge = FVector::ZeroVector;
	float Age = 0.f;
	bool bOpen = false;
	bool bEffects = true;
	bool bInspect = false;
	float Entrance = 0.f;
};
