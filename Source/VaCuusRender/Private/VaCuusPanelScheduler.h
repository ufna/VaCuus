// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "ConvexVolume.h"
#include "Subsystems/WorldSubsystem.h"

#include <atomic>

#include "VaCuusPanelScheduler.generated.h"

class UVaCuusWorldComponent;
struct FVaCuusPanelUpdatePolicy;

/** Shared between the game and UI threads. Only the UI thread touches the clock. */
struct FVaCuusPanelBudget
{
	std::atomic<int32> Rate{0};
	std::atomic<int32> BoostFrames{0};
	std::atomic<int64> Skipped{0};

	/** Stagger distant panels registered together across their first interval. */
	explicit FVaCuusPanelBudget(uint32 Seed)
		: Phase(double((Seed * 2654435761u) >> 16) / 65536.0)
	{
	}

	bool IsDue(double Now, bool bRequired);

private:
	double Phase;
	double NextTime = 0;
	int32 LastRate = 0;
};

struct FVaCuusPanelCamera
{
	FVector Origin;
	FConvexVolume Frustum;
};

/** A world shares each local camera projection across all opted-in panels. */
UCLASS()
class UVaCuusPanelScheduler final : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual bool IsTickable() const override { return !Panels.IsEmpty(); }
	virtual TStatId GetStatId() const override;
	virtual void Tick(float DeltaTime) override;

	void Configure(UVaCuusWorldComponent* Panel, bool bEnabled);
	static int32 SelectRate(const FVaCuusPanelUpdatePolicy& Policy, bool bVisible,
		const FBoxSphereBounds& Bounds, TConstArrayView<FVaCuusPanelCamera> Cameras);

private:
	TArray<TWeakObjectPtr<UVaCuusWorldComponent>> Panels;
};
