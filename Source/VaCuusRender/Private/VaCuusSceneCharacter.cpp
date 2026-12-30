// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusScenePreviewComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Misc/EngineVersionComparison.h"

namespace VaCuusScene
{
static bool CanPlay(USkeletalMesh* Mesh, UAnimSequence* Clip, float Rate)
{
	return IsValid(Mesh) && Mesh->GetSkeleton() && FMath::IsFinite(Rate) && Rate >= 0.01f && Rate <= 8.f &&
		(!Clip || (IsValid(Clip) && !Clip->IsValidAdditive() && Clip->GetSkeleton() == Mesh->GetSkeleton() &&
			Clip->GetPlayLength() > 0.f));
}

static void ConfigureSubject(UMeshComponent* Component)
{
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetGenerateOverlapEvents(false);
	Component->SetCanEverAffectNavigation(false);
	Component->SetCastShadow(false);
	Component->SetAffectDistanceFieldLighting(false);
	Component->SetAffectDynamicIndirectLighting(false);
	Component->SetVisibleInRayTracing(false);
	Component->SetVisibleInSceneCaptureOnly(true);
}
}

void UVaCuusScenePreviewComponent::SetPreviewCamera(float Zoom, FVector2D Offset)
{
	check(IsInGameThread());
	if (bSharedCamera || !FMath::IsFinite(Zoom) || Offset.ContainsNaN())
	{
		return;
	}
	CameraZoom = FMath::Clamp(Zoom, .25f, 4.f);
	CameraOffset = Offset.ClampAxes(-200, 200);
	if (Camera)
	{
		Camera->SetRelativeLocation(FVector(-1.5 * PlaneSize.X, CameraOffset.X, CameraOffset.Y));
		Camera->FOVAngle = FMath::RadiansToDegrees(2.f * FMath::Atan(1.f / (3.f * CameraZoom)));
	}
	RefreshPreview();
}

bool UVaCuusScenePreviewComponent::SetPreviewCharacter(USkeletalMesh* Mesh, UAnimSequence* Sequence, bool bLoop, float Rate)
{
	check(IsInGameThread());
	if (!VaCuusScene::CanPlay(Mesh, Sequence, Rate))
	{
		return false;
	}
	ClearPreviewEquipment();
	ReleaseCharacter();
	Item = nullptr;
	CharacterMesh = Mesh;
	if (Camera)
	{
		ItemComponent->SetStaticMesh(nullptr);
		CharacterComponent = NewObject<USkeletalMeshComponent>(GetPreviewRoot()->GetOwner(), NAME_None, RF_Transient);
		CharacterComponent->SetupAttachment(GetPreviewRoot());
		VaCuusScene::ConfigureSubject(CharacterComponent);
		CharacterComponent->SetDisablePostProcessBlueprint(true);
#if !UE_VERSION_OLDER_THAN(5, 8, 0)
		// Even a zero-rate single-node player ticks its asset and may queue a
		// notify state (AnimSingleNodeInstanceProxy.cpp:577-614). Keep gameplay
		// callbacks out of menu poses (SkeletalMeshComponent.cpp:1727,5187).
		CharacterComponent->bSuppressNotifyEventDispatch = true;
#endif
		CharacterComponent->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		CharacterComponent->SetSkeletalMeshAsset(Mesh);
		CharacterComponent->RegisterComponent();
		// The capture samples an explicit pose. This avoids a second animation clock
		// and keeps an offscreen portrait from running animation work every game tick.
		CharacterComponent->SetComponentTickEnabled(false);
		CharacterComponent->SuspendClothingSimulation();
		Camera->ShowOnlyComponent(CharacterComponent);
		UpdateItemTransform();
	}
	return PlayPreviewAnimation(Sequence, bLoop, Rate);
}

bool UVaCuusScenePreviewComponent::PlayPreviewAnimation(UAnimSequence* Sequence, bool bLoop, float Rate)
{
	check(IsInGameThread());
	if (!VaCuusScene::CanPlay(CharacterMesh, Sequence, Rate))
	{
		return false;
	}
	CharacterAnimation = Sequence;
	bLoopAnimation = bLoop;
	AnimationRate = Rate;
	AnimationTime = 0.f;
	bAnimationPaused = false;
	bAnimationNeedsSetup = true;
	RefreshPreview();
	return true;
}

void UVaCuusScenePreviewComponent::SetPreviewAnimationPaused(bool bPaused)
{
	check(IsInGameThread());
	bAnimationPaused = bPaused;
	RefreshPreview();
}

void UVaCuusScenePreviewComponent::SeekPreviewAnimation(float Seconds)
{
	check(IsInGameThread());
	if (CharacterAnimation && FMath::IsFinite(Seconds))
	{
		AnimationTime = FMath::Clamp(Seconds, 0.f, CharacterAnimation->GetPlayLength());
		RefreshPreview();
	}
}

void UVaCuusScenePreviewComponent::SampleAnimation(float Seconds)
{
	if (!CharacterComponent)
	{
		return;
	}
	if (bAnimationNeedsSetup)
	{
		CharacterComponent->SetAnimation(CharacterAnimation);
		bAnimationNeedsSetup = false;
	}
	if (CharacterAnimation)
	{
		const float End = CharacterAnimation->GetPlayLength();
		if (!bAnimationPaused && End > 0)
		{
			AnimationTime += Seconds * AnimationRate;
			if (AnimationTime >= End)
			{
				AnimationTime = bLoopAnimation ? FMath::Fmod(AnimationTime, End) : End;
				bAnimationPaused = !bLoopAnimation;
			}
		}
		// SetPositionWithPreviousTime dispatches crossed animation events only
		// when requested (AnimSingleNodeInstance.cpp:371-394).
		CharacterComponent->SetPosition(AnimationTime, false);
	}
	CharacterComponent->TickAnimation(0.f, false);
#if UE_VERSION_OLDER_THAN(5, 8, 0)
	// In 5.6 and 5.7 a zero delta forces immediate evaluation. Discard its
	// events before RefreshBoneTransforms dispatches them (5.6 AnimInstance.cpp:810,856).
	if (UAnimInstance* Instance = CharacterComponent->GetAnimInstance())
	{
		Instance->ClearQueuedAnimEvents(false);
	}
#endif
	CharacterComponent->RefreshBoneTransforms();
}

void UVaCuusScenePreviewComponent::ReleaseCharacter()
{
	if (IsValid(CharacterComponent))
	{
		if (IsValid(Camera))
		{
			Camera->RemoveShowOnlyComponent(CharacterComponent);
		}
		CharacterComponent->DestroyComponent();
	}
	CharacterComponent = nullptr;
	AnimationTime = 0.f;
	bAnimationNeedsSetup = false;
}

UStaticMeshComponent* UVaCuusScenePreviewComponent::GetPreviewEquipment(FName Slot) const
{
	return Equipment.FindRef(Slot);
}

bool UVaCuusScenePreviewComponent::SetPreviewEquipment(FName Slot, UStaticMesh* Mesh, FName Socket, const FTransform& Offset)
{
	check(IsInGameThread());
	UMeshComponent* Subject = CharacterComponent ? static_cast<UMeshComponent*>(CharacterComponent.Get()) : ItemComponent.Get();
	if (!Camera || !Subject || Slot.IsNone() || (Mesh && (!IsValid(Mesh) || !Offset.IsValid() ||
		(!Socket.IsNone() && !Subject->DoesSocketExist(Socket)))))
	{
		return false;
	}
	if (UStaticMeshComponent* Old = GetPreviewEquipment(Slot))
	{
		Camera->RemoveShowOnlyComponent(Old);
		Old->DestroyComponent();
		Equipment.Remove(Slot);
	}
	if (Mesh)
	{
		auto* Gear = NewObject<UStaticMeshComponent>(Subject->GetOwner(), NAME_None, RF_Transient);
		Gear->SetupAttachment(Subject, Socket);
		VaCuusScene::ConfigureSubject(Gear);
		Gear->SetStaticMesh(Mesh);
		Gear->SetRelativeTransform(Offset);
		Gear->RegisterComponent();
		Camera->ShowOnlyComponent(Gear);
		Equipment.Add(Slot, Gear);
	}
	RefreshPreview();
	return true;
}

void UVaCuusScenePreviewComponent::ClearPreviewEquipment()
{
	check(IsInGameThread());
	for (const auto& Pair : Equipment)
	{
		if (IsValid(Pair.Value))
		{
			if (IsValid(Camera))
			{
				Camera->RemoveShowOnlyComponent(Pair.Value);
			}
			Pair.Value->DestroyComponent();
		}
	}
	Equipment.Reset();
	RefreshPreview();
}
