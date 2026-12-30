// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "VaCuusScenePreviewComponent.h"

#include "VaCuusBasecampHero.generated.h"

USTRUCT()
struct FVaCuusScoutOutfit
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UStaticMesh>> Pieces;

	TMap<FName, FVector> Pivots;
	int32 Light = INDEX_NONE;
};

namespace VaCuusBasecamp
{
enum class EMeshProfile : uint8 { Scout, Vault };
bool LoadParts(const FString& Path, const TSet<FName>& Joints, int32 Light, FVaCuusScoutOutfit& Out,
	EMeshProfile Profile = EMeshProfile::Scout);
}

/** A development sample of articulated subjects made from ordinary rigid equipment slots. */
UCLASS()
class UVaCuusBasecampHero final : public UVaCuusScenePreviewComponent
{
	GENERATED_BODY()

public:
	bool InitializeScout(UVaCuusView* View);
	bool SelectOutfit(int32 Index, int32 Light = INDEX_NONE);
	void SetIdleMotion(bool bEnabled) { bIdleMotion = bEnabled; RefreshPreview(); }
	void SetIdlePhase(float Seconds) { Time = Seconds; }
	int32 GetOutfitIndex() const { return Current; }
	virtual void OnUnregister() override;

protected:
	virtual bool AdvancePreviewPose(float Seconds) override;

private:
	void OnDocumentLoaded(UVaCuusView* View, bool bLoaded);

	UFUNCTION()
	void OnScoutEvent(FName Name, const TArray<FVaCuusJsKeyValue>& Payload);

	UPROPERTY(Transient)
	TArray<FVaCuusScoutOutfit> Outfits;

	TWeakObjectPtr<UVaCuusView> ScoutView;
	int32 Current = INDEX_NONE;
	double Time = 0;
	bool bIdleMotion = true;
};
