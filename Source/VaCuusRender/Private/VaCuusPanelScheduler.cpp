// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusPanelScheduler.h"

#include "VaCuusWorldComponent.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "SceneView.h"
#include "UnrealClient.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(VaCuusPanelScheduler)

bool FVaCuusPanelBudget::IsDue(double Now, bool bRequired)
{
	const int32 Current = Rate.load(std::memory_order_relaxed);
	const bool bChanged = Current != LastRate;
	LastRate = Current;
	if (Current == 0)
	{
		return true;
	}

	int32 Boost = BoostFrames.load(std::memory_order_relaxed);
	if (Boost > 0)
	{
		BoostFrames.compare_exchange_strong(Boost, Boost - 1, std::memory_order_relaxed);
	}
	if (Current > 0 && (bChanged || bRequired || Boost > 0 || Now >= NextTime))
	{
		NextTime = Now + (bChanged ? 0.1 + 0.9 * Phase : 1.0) / Current;
		return true;
	}
	if (bRequired)
	{
		return true;
	}
	Skipped.fetch_add(1, std::memory_order_relaxed);
	return false;
}

bool UVaCuusPanelScheduler::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

TStatId UVaCuusPanelScheduler::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UVaCuusPanelScheduler, STATGROUP_Tickables);
}

void UVaCuusPanelScheduler::Configure(UVaCuusWorldComponent* Panel, bool bEnabled)
{
	check(IsInGameThread());
	if (bEnabled)
	{
		Panels.AddUnique(Panel);
	}
	else
	{
		Panels.RemoveSwap(Panel);
	}
}

int32 UVaCuusPanelScheduler::SelectRate(const FVaCuusPanelUpdatePolicy& Policy, bool bVisible,
	const FBoxSphereBounds& Bounds, TConstArrayView<FVaCuusPanelCamera> Cameras)
{
	if (!Policy.bEnabled)
	{
		return 0;
	}
	if (Policy.bPaused || !bVisible)
	{
		return -1;
	}

	// Empty views include startup, headless worlds and stereo fallback. A missing
	// projection should never freeze a panel that another viewport might show.
	bool bSeen = false;
	for (const FVaCuusPanelCamera& Camera : Cameras)
	{
		if (Policy.bPauseOutsideFrustum && !Camera.Frustum.IntersectBox(Bounds.Origin, Bounds.BoxExtent))
		{
			continue;
		}
		bSeen = true;
		if (Policy.FarDistance <= 0 ||
			Bounds.GetBox().ComputeSquaredDistanceToPoint(Camera.Origin) <= FMath::Square(double(Policy.FarDistance)))
		{
			return FMath::Clamp(Policy.NearFramesPerSecond, 0, 240);
		}
	}
	if (Cameras.IsEmpty())
	{
		return FMath::Clamp(Policy.NearFramesPerSecond, 0, 240);
	}
	return bSeen ? FMath::Clamp(Policy.FarFramesPerSecond, 0, 240) : -1;
}

void UVaCuusPanelScheduler::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	check(IsInGameThread());
	TArray<FVaCuusPanelCamera, TInlineAllocator<2>> Cameras;
	const UGameInstance* Game = GetWorld()->GetGameInstance();
	if (Game)
	{
		for (const ULocalPlayer* Player : Game->GetLocalPlayers())
		{
			FViewport* Viewport = Player && Player->ViewportClient ? Player->ViewportClient->Viewport : nullptr;
			FSceneViewProjectionData Projection;
			if (!Viewport || (GEngine && GEngine->IsStereoscopic3D(Viewport)) || !Player->GetProjectionData(Viewport, Projection))
			{
				Cameras.Reset();
				break;
			}
			FVaCuusPanelCamera& Camera = Cameras.AddDefaulted_GetRef();
			Camera.Origin = Projection.ViewOrigin;
			GetViewFrustumBounds(Camera.Frustum, Projection.ComputeViewProjectionMatrix(), true);
		}
	}
	for (int32 Index = Panels.Num() - 1; Index >= 0; --Index)
	{
		UVaCuusWorldComponent* Panel = Panels[Index].Get();
		if (!Panel || !Panel->PanelBudget)
		{
			Panels.RemoveAtSwap(Index);
			continue;
		}
		const bool bVisible = Panel->IsVisible() && !Panel->bHiddenInGame &&
			(!Panel->GetOwner() || !Panel->GetOwner()->IsHidden());
		const int32 Rate = SelectRate(Panel->UpdatePolicy, bVisible, Panel->Bounds, Cameras);
		Panel->PanelBudget->Rate.store(Rate, std::memory_order_relaxed);
	}
}
