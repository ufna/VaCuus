// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusPartyPreviewComponent.h"

#include "Components/PointLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(VaCuusPartyPreviewComponent)

namespace VaCuusParty
{
static bool ValidPose(const FTransform& Pose)
{
	return Pose.IsValid() && Pose.GetScale3D().GetMin() > 0 && Pose.GetScale3D().GetMax() <= 20;
}
}

UVaCuusScenePreviewComponent* UVaCuusPartyPreviewComponent::AddPartyMember(FName Slot, const FTransform& Pose)
{
	return AddSubject(Slot, Pose, UVaCuusScenePreviewComponent::StaticClass());
}

UVaCuusScenePreviewComponent* UVaCuusPartyPreviewComponent::AddSubject(FName Slot, const FTransform& Pose, UClass* SubjectClass)
{
	check(IsInGameThread());
	if (!Target || !Camera || !GetOwner() || Slot.IsNone() || Members.Contains(Slot) || !VaCuusParty::ValidPose(Pose))
		return nullptr;
	auto* Member = NewObject<UVaCuusScenePreviewComponent>(GetPreviewRoot()->GetOwner(), SubjectClass, NAME_None, RF_Transient);
	Member->SetupAttachment(GetPreviewRoot());
	Member->RegisterComponent();
	Member->Camera = Camera;
	Member->SharedOwner = this;
	Member->bSharedCamera = true;
	Member->CreateItemComponent();
	Members.Add(Slot, Member);
	SetPartyPose(Slot, Pose);
	return Member;
}

UVaCuusScenePreviewComponent* UVaCuusPartyPreviewComponent::GetPartyMember(FName Slot) const
{
	auto* Member = Members.FindRef(Slot).Get();
	return IsValid(Member) && Member->bSharedCamera ? Member : nullptr;
}

bool UVaCuusPartyPreviewComponent::SetPartyPose(FName Slot, const FTransform& Pose)
{
	check(IsInGameThread());
	auto* Member = GetPartyMember(Slot);
	if (!Member || !VaCuusParty::ValidPose(Pose)) return false;
	Orientations.Add(Slot, Pose.GetRotation());
	FTransform Placement = Pose;
	Placement.SetRotation(ItemRotation.Quaternion() * Pose.GetRotation());
	Member->SetRelativeTransform(Placement);
	RefreshPreview();
	return true;
}

bool UVaCuusPartyPreviewComponent::RemovePartyMember(FName Slot)
{
	check(IsInGameThread());
	TObjectPtr<UVaCuusScenePreviewComponent> Member;
	if (!Members.RemoveAndCopyValue(Slot, Member)) return false;
	Orientations.Remove(Slot);
	if (IsValid(Member)) Member->DestroyComponent();
	RefreshPreview();
	return true;
}

void UVaCuusPartyPreviewComponent::ClearParty()
{
	check(IsInGameThread());
	TArray<FName> Slots;
	Members.GetKeys(Slots);
	for (FName Slot : Slots) RemovePartyMember(Slot);
}

void UVaCuusPartyPreviewComponent::RefreshLighting(UVaCuusScenePreviewComponent* Member)
{
	const bool bPortrait = !Lights.IsEmpty();
	auto SetChannel = [bPortrait](UPrimitiveComponent* Mesh)
	{
		if (IsValid(Mesh)) Mesh->SetLightingChannels(!bPortrait, false, bPortrait);
	};
	SetChannel(Member->ItemComponent);
	SetChannel(Member->CharacterComponent);
	for (const auto& Pair : Member->Equipment) SetChannel(Pair.Value);
}

bool UVaCuusPartyPreviewComponent::SetPortraitLight(FName Slot, const FVaCuusPortraitLight& Light)
{
	check(IsInGameThread());
	if (!Target || Slot.IsNone() || !FMath::IsFinite(Light.Intensity) || Light.Intensity < 0 ||
		Light.Intensity > 100000 || !FMath::IsFinite(Light.Radius) || Light.Radius < 1 ||
		Light.Radius > 1500 || Light.Position.ContainsNaN() || !FMath::IsFinite(Light.Color.R) ||
		!FMath::IsFinite(Light.Color.G) || !FMath::IsFinite(Light.Color.B) || !FMath::IsFinite(Light.Color.A)) return false;
	UPointLightComponent* Lamp = Lights.FindRef(Slot);
	if (Light.Intensity == 0)
	{
		if (IsValid(Lamp)) Lamp->DestroyComponent();
		Lights.Remove(Slot);
	}
	else
	{
		if (!IsValid(Lamp))
		{
			if (Lights.Num() >= 4) return false;
			Lamp = NewObject<UPointLightComponent>(GetPreviewRoot()->GetOwner(), NAME_None, RF_Transient);
			Lamp->SetupAttachment(GetPreviewRoot());
			Lamp->SetMobility(EComponentMobility::Movable);
			Lamp->SetLightingChannels(false, false, true);
			Lamp->SetCastShadows(false);
			Lamp->SetAffectReflection(false);
			Lamp->SetIndirectLightingIntensity(0);
			Lamp->SetVolumetricScatteringIntensity(0);
			Lights.Add(Slot, Lamp);
		}
		Lamp->SetRelativeLocation(Light.Position);
		Lamp->SetLightColor(Light.Color);
		Lamp->SetIntensity(Light.Intensity);
		Lamp->SetAttenuationRadius(Light.Radius);
		if (!Lamp->IsRegistered()) Lamp->RegisterComponent();
	}
	for (const auto& Entry : Members) if (auto* Member = GetPartyMember(Entry.Key)) RefreshLighting(Member);
	RefreshPreview();
	return true;
}

void UVaCuusPartyPreviewComponent::ClearPortraitLights()
{
	check(IsInGameThread());
	for (const auto& Pair : Lights) if (IsValid(Pair.Value)) Pair.Value->DestroyComponent();
	Lights.Reset();
	for (const auto& Entry : Members) if (auto* Member = GetPartyMember(Entry.Key)) RefreshLighting(Member);
	RefreshPreview();
}

bool UVaCuusPartyPreviewComponent::AdvancePreviewPose(float Seconds)
{
	bool bChanged = false;
	for (const auto& Pair : Members)
	{
		auto* Member = GetPartyMember(Pair.Key);
		if (!Member || !Member->IsVisible() || Member->IsWaitingForMeshes()) continue;
		// A mesh can finish compiling after the group has made its last turn.
		if (bNeedsCapture || Member->bNeedsCapture)
			Member->SetRelativeRotation(ItemRotation.Quaternion() * Orientations.FindChecked(Pair.Key));
		if (!FMath::IsNearlyZero(Member->DegreesPerSecond)) Member->RotatePreview(Member->DegreesPerSecond * Seconds);
		const bool bPose = Member->AdvancePreviewPose(Seconds);
		if (!Member->bNeedsCapture && !Member->IsPreviewAnimationPlaying() && !bPose) continue;
		if (Member->bNeedsCapture)
		{
			Member->UpdateItemTransform();
			RefreshLighting(Member);
		}
		Member->SampleAnimation(Seconds);
		Member->bNeedsCapture = false;
		bChanged = true;
	}
	return bChanged;
}

void UVaCuusPartyPreviewComponent::StopPreview()
{
	ClearParty();
	ClearPortraitLights();
	Super::StopPreview();
}
