// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "CoreMinimal.h"
#include "AttributeSet.h"
#include "Engine/TimerHandle.h"
#include "UObject/Object.h"

#include "VaCuusGASBinding.generated.h"

class UAbilitySystemComponent;
class UVaCuusView;
class UWorld;
struct FOnAttributeChangeData;

/** Rows keep their requested positions even while a replicated attribute set is absent. */
USTRUCT(BlueprintType)
struct VACUUSGAS_API FVaCuusGASAttribute
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|GAS")
	FString AttributeSet;
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|GAS")
	FString Attribute;
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|GAS")
	bool Available = false;
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|GAS")
	float Base = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|GAS")
	float Current = 0.f;
};

USTRUCT(BlueprintType)
struct VACUUSGAS_API FVaCuusGASEffect
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|GAS")
	FString Handle;
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|GAS")
	FString EffectClass;
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|GAS")
	float Level = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|GAS")
	int32 Stacks = 0;
	/** Seconds. Infinite effects have Duration and Remaining set to -1. */
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|GAS")
	float Duration = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|GAS")
	float Remaining = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|GAS")
	bool Inhibited = false;
};

USTRUCT(BlueprintType)
struct VACUUSGAS_API FVaCuusGASAbility
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|GAS")
	FString Handle;
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|GAS")
	FString AbilityClass;
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|GAS")
	int32 Level = 0;
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|GAS")
	int32 InputId = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|GAS")
	bool Active = false;
};

/** A local snapshot. All fields are values the document may read. */
USTRUCT(BlueprintType)
struct VACUUSGAS_API FVaCuusGASModel
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|GAS")
	TArray<FVaCuusGASAttribute> Attributes;
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|GAS")
	TArray<FVaCuusGASEffect> Effects;
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|GAS")
	TArray<FVaCuusGASAbility> Abilities;
};

/** Retain the returned binding in a UPROPERTY. Neither the view nor the ASC is kept alive. */
UCLASS(BlueprintType, Transient)
class VACUUSGAS_API UVaCuusGASBinding : public UObject
{
	GENERATED_BODY()

public:
	/**
	 * Bind before document load. Attribute notifications update the model immediately.
	 * RefreshSeconds controls the world timer for the full snapshot. Zero selects manual refresh.
	 */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|GAS",
		meta = (DisplayName = "Watch VaCuus Ability System", AutoCreateRefTerm = "Attributes", AdvancedDisplay = "RefreshSeconds"))
	static UVaCuusGASBinding* WatchAbilitySystem(UVaCuusView* View, UAbilitySystemComponent* AbilitySystem,
		const TArray<FGameplayAttribute>& Attributes, const FString& ModelName = TEXT("gas"), float RefreshSeconds = 0.1f);

	/** Take one sample without subscribing, for a custom HUD model or an explicit update loop. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|GAS",
		meta = (DisplayName = "Read VaCuus Ability System", AutoCreateRefTerm = "Attributes"))
	static bool ReadAbilitySystem(UAbilitySystemComponent* AbilitySystem, const TArray<FGameplayAttribute>& Attributes,
		FVaCuusGASModel& OutModel);

	UPROPERTY(BlueprintReadOnly, Transient, Category = "VaCuus|GAS")
	FVaCuusGASModel Snapshot;

	/** Re-read all three lists now, for example immediately after granting an ability. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|GAS")
	bool Refresh();

	/** Detach the timer and delegate subscriptions. The view retains its last sample. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|GAS")
	void Stop();

	virtual void BeginDestroy() override;

private:
	void OnAttributeChanged(const FOnAttributeChangeData& Change, int32 Index);
	void OnTimer();
	bool Publish();

	UPROPERTY(Transient)
	TArray<FGameplayAttribute> Selection;

	FString BoundName;
	TWeakObjectPtr<UVaCuusView> OwnerView;
	TWeakObjectPtr<UAbilitySystemComponent> Source;
	TWeakObjectPtr<UWorld> TimerWorld;
	FTimerHandle RefreshTimer;
};
