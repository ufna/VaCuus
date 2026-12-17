// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "VaCuusScenePreviewComponent.h"
#include "VaCuusPartyPreviewComponent.generated.h"

class UPointLightComponent;

/** Local-space key or fill light. Requires lighting channel 2 reserved for this preview. */
USTRUCT(BlueprintType)
struct VACUUSRENDER_API FVaCuusPortraitLight
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VaCuus|Portrait")
	FVector Position = FVector(-130, -120, 110);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VaCuus|Portrait")
	FLinearColor Color = FLinearColor(1.f, .78f, .52f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VaCuus|Portrait", meta=(ClampMin="0", ClampMax="100000"))
	float Intensity = 36.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VaCuus|Portrait", meta=(ClampMin="1", ClampMax="1500"))
	float Radius = 500.f;
};

/** Multiple inspectable models, one capture, one texture key. */
UCLASS(ClassGroup="UserInterface", meta=(BlueprintSpawnableComponent, DisplayName="VaCuus Party Preview"))
class VACUUSRENDER_API UVaCuusPartyPreviewComponent : public UVaCuusScenePreviewComponent
{
	GENERATED_BODY()

public:
	/** Create a slot on a running group. Use the returned subject for mesh, animation and equipment. */
	UFUNCTION(BlueprintCallable, Category="VaCuus|Party")
	UVaCuusScenePreviewComponent* AddPartyMember(FName Slot, const FTransform& Pose);

	UFUNCTION(BlueprintPure, Category="VaCuus|Party")
	UVaCuusScenePreviewComponent* GetPartyMember(FName Slot) const;

	/** The pose controls placement in capture space. Each member still rotates around its own center. */
	UFUNCTION(BlueprintCallable, Category="VaCuus|Party")
	bool SetPartyPose(FName Slot, const FTransform& Pose);

	UFUNCTION(BlueprintCallable, Category="VaCuus|Party")
	bool RemovePartyMember(FName Slot);

	UFUNCTION(BlueprintCallable, Category="VaCuus|Party")
	void ClearParty();

	/** Up to four named, movable point lights for lit materials. Zero intensity removes a light. */
	UFUNCTION(BlueprintCallable, Category="VaCuus|Party")
	bool SetPortraitLight(FName Slot, const FVaCuusPortraitLight& Light);

	UFUNCTION(BlueprintCallable, Category="VaCuus|Party")
	void ClearPortraitLights();

	virtual void StopPreview() override;

protected:
	virtual bool HasPreviewSubjects() const override { return !Members.IsEmpty() || Super::HasPreviewSubjects(); }
	virtual bool AdvancePreviewPose(float Seconds) override;

private:
	friend class UVaCuusExpedition;
	UVaCuusScenePreviewComponent* AddSubject(FName Slot, const FTransform& Pose, UClass* SubjectClass);
	void RefreshLighting(UVaCuusScenePreviewComponent* Member);

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UVaCuusScenePreviewComponent>> Members;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UPointLightComponent>> Lights;

	TMap<FName, FQuat> Orientations;
};
