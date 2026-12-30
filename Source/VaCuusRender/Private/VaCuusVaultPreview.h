// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "VaCuusScenePreviewComponent.h"

#include "VaCuusVaultPreview.generated.h"

enum class EVaCuusVaultMode : uint8 { Cards, Live, Fjord };

/** The reward screen shares one capture and one depth buffer across the chest, prize and burst. */
UCLASS()
class UVaCuusVaultPreview final : public UVaCuusScenePreviewComponent
{
	GENERATED_BODY()

public:
	static AActor* Spawn(UWorld* World, UVaCuusView* View, EVaCuusVaultMode Mode = EVaCuusVaultMode::Cards);
	virtual void OnUnregister() override;

protected:
	virtual bool AdvancePreviewPose(float Seconds) override;
	virtual void CaptureEffectOutputs() override;

private:
	void OnDocumentLoaded(UVaCuusView* View, bool bLoaded);
	void ResetChest();
	void StopBurst();
	void SetHeld(bool bHeld);
	void UpdatePlasma();
	void ChooseLight(int32 Index, bool bImmediate = false);
	void FadeLight(float Seconds);

	FVaCuusStudioLighting LightFrom;
	FVaCuusStudioLighting LightTo;
	float LightBlend = 1.f;

	UPROPERTY(Transient)
	TObjectPtr<class UPointLightComponent> Glint;

	UPROPERTY(Transient)
	TObjectPtr<class UVaCuusStyleSet> LensStyle;

	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> Lens;

	UPROPERTY(Transient)
	TObjectPtr<class USceneCaptureComponent2D> ParticleField;

	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> Shell;

	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> Ripple;

	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> Mist;

	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> Embers;

	UFUNCTION()
	void OnVaultEvent(FName Name, const TArray<FVaCuusJsKeyValue>& Payload);

	TWeakObjectPtr<class AVaCuusFjord> Fjord;
	TSharedPtr<class SVaCuusVaultStrip> Strip;
	bool bOverWorld = false;
	TWeakObjectPtr<UVaCuusView> VaultView;
	TWeakObjectPtr<UFXSystemComponent> Wave;
	TWeakObjectPtr<UFXSystemComponent> Burst;
	TWeakObjectPtr<UFXSystemComponent> Sparks;
	TWeakObjectPtr<UFXSystemComponent> Fountain;
	FVector Hinge = FVector::ZeroVector;
	float Age = 0.f;
	bool bOpen = false;
	bool bEffects = true;
	bool bInspect = false;
	bool bRefraction = true;
	bool bPlasma = true;
	bool bHideScene = false;
	float Entrance = 0.f;
};
