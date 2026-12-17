// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusGASBinding.h"

#include "Abilities/GameplayAbility.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "GameplayAbilitySpec.h"
#include "GameplayEffect.h"
#include "GameplayEffectTypes.h"
#include "TimerManager.h"
#include "UObject/UnrealType.h"
#include "VaCuusView.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(VaCuusGASBinding)

namespace
{
bool IsSetAttribute(const FGameplayAttribute& Attribute)
{
	const FProperty* Field = Attribute.GetUProperty();
	// GAS casts the direct owner to UClass (AttributeSet.h:99-104). An array
	// element or function parameter also has an enclosing class but would assert.
	const UClass* Owner = Field ? Field->GetOwner<UClass>() : nullptr;
	if (!Owner || !Owner->IsChildOf(UAttributeSet::StaticClass()) || Field->ArrayDim != 1)
	{
		return false;
	}
	// UE 5.6 lacks FGameplayAttribute::IsSupportedProperty. Match its later
	// validation before asking GAS to interpret the storage (AttributeSet.cpp:224-229).
	const FNumericProperty* Numeric = CastField<FNumericProperty>(Field);
	return (Numeric && Numeric->IsFloatingPoint()) || FGameplayAttribute::IsGameplayAttributeDataProperty(Field);
}

void SampleAttribute(const UAbilitySystemComponent& Component, const FGameplayAttribute& Attribute, FVaCuusGASAttribute& Row)
{
	// An attribute set can disappear independently of the ASC. Reading its base
	// unconditionally would trigger an ensure (GameplayEffect.cpp:3981-3989).
	Row.Available = Component.HasAttributeSetForAttribute(Attribute);
	Row.Base = Row.Available ? Component.GetNumericAttributeBase(Attribute) : 0.f;
	Row.Current = Row.Available ? Component.GetNumericAttribute(Attribute) : 0.f;
}
}

bool UVaCuusGASBinding::ReadAbilitySystem(UAbilitySystemComponent* AbilitySystem,
	const TArray<FGameplayAttribute>& Attributes, FVaCuusGASModel& OutModel)
{
	check(IsInGameThread());
	const UWorld* World = IsValid(AbilitySystem) ? AbilitySystem->GetWorld() : nullptr;
	if (!IsValid(World) || Attributes.ContainsByPredicate([](const FGameplayAttribute& Attribute) { return !IsSetAttribute(Attribute); }))
	{
		return false;
	}

	OutModel.Attributes.SetNum(Attributes.Num());
	for (int32 Index = 0; Index < Attributes.Num(); ++Index)
	{
		const FGameplayAttribute& Attribute = Attributes[Index];
		FVaCuusGASAttribute& Row = OutModel.Attributes[Index];
		Row.AttributeSet = Attribute.GetAttributeSetClass()->GetName();
		Row.Attribute = Attribute.GetName();
		SampleAttribute(*AbilitySystem, Attribute, Row);
	}

	const float Now = static_cast<float>(World->GetTimeSeconds());
	OutModel.Effects.Reset();
	for (auto It = AbilitySystem->GetActiveGameplayEffects().CreateConstIterator(); It; ++It)
	{
		const FActiveGameplayEffect& Effect = *It;
		if (!IsValid(Effect.Spec.Def.Get())) continue;
		FVaCuusGASEffect& Row = OutModel.Effects.AddDefaulted_GetRef();
		Row.Handle = Effect.Handle.ToString();
		Row.EffectClass = Effect.Spec.Def->GetClass()->GetName();
		Row.Level = Effect.Spec.GetLevel();
		Row.Stacks = Effect.Spec.GetStackCount();
		Row.Duration = Effect.GetDuration();
		Row.Remaining = Row.Duration < 0.f ? -1.f : FMath::Max(0.f, Effect.GetTimeRemaining(Now));
		Row.Inhibited = Effect.bIsInhibited;
	}

	OutModel.Abilities.Reset();
	for (const FGameplayAbilitySpec& Spec : AbilitySystem->GetActivatableAbilities())
	{
		if (Spec.PendingRemove || !IsValid(Spec.Ability.Get())) continue;
		FVaCuusGASAbility& Row = OutModel.Abilities.AddDefaulted_GetRef();
		Row.Handle = Spec.Handle.ToString();
		Row.AbilityClass = Spec.Ability->GetClass()->GetName();
		Row.Level = Spec.Level;
		Row.InputId = Spec.InputID;
		Row.Active = Spec.IsActive();
	}
	return true;
}

UVaCuusGASBinding* UVaCuusGASBinding::WatchAbilitySystem(UVaCuusView* View, UAbilitySystemComponent* AbilitySystem,
	const TArray<FGameplayAttribute>& Attributes, const FString& ModelName, float RefreshSeconds)
{
	check(IsInGameThread());
	if (!IsValid(View) || !View->IsViewValid() || !IsValid(AbilitySystem) ||
		!FMath::IsFinite(RefreshSeconds) || RefreshSeconds < 0.f)
	{
		return nullptr;
	}

	UVaCuusGASBinding* Binding = NewObject<UVaCuusGASBinding>();
	Binding->OwnerView = View;
	Binding->BoundName = ModelName;
	if (!ReadAbilitySystem(AbilitySystem, Attributes, Binding->Snapshot) || !Binding->Publish()) return nullptr;

	Binding->Source = AbilitySystem;
	Binding->Selection = Attributes;

	for (int32 Index = 0; Index < Attributes.Num(); ++Index)
	{
		AbilitySystem->GetGameplayAttributeValueChangeDelegate(Attributes[Index]).AddUObject(
			Binding, &ThisClass::OnAttributeChanged, Index);
	}

	// NotifyAbilityActivated runs before the spec's active count changes
	// (GameplayAbility.cpp:998-1013). Sample settled state, including grant/removal
	// and countdowns, at the requested cadence instead of inside that callback.
	if (RefreshSeconds > 0.f)
	{
		UWorld* World = AbilitySystem->GetWorld();
		Binding->TimerWorld = World;
		FTimerManagerTimerParameters Params;
		Params.bLoop = true;
		Params.bMaxOncePerFrame = true;
		World->GetTimerManager().SetTimer(Binding->RefreshTimer, Binding, &ThisClass::OnTimer, RefreshSeconds, Params);
	}
	return Binding;
}

bool UVaCuusGASBinding::Publish()
{
	UVaCuusView* View = OwnerView.Get();
	return View && View->BindOrUpdateModel(BoundName, FVaCuusGASModel::StaticStruct(), &Snapshot);
}

bool UVaCuusGASBinding::Refresh()
{
	check(IsInGameThread());
	UVaCuusView* View = OwnerView.Get();
	if (!View || !View->IsViewValid() || !ReadAbilitySystem(Source.Get(), Selection, Snapshot) || !Publish())
	{
		Stop();
		return false;
	}
	return true;
}

void UVaCuusGASBinding::OnTimer()
{
	Refresh();
}

void UVaCuusGASBinding::OnAttributeChanged(const FOnAttributeChangeData& Change, int32 Index)
{
	check(IsInGameThread());
	const UAbilitySystemComponent* Component = Source.Get();
	const UVaCuusView* View = OwnerView.Get();
	if (!View || !View->IsViewValid() || !Component || !Selection.IsValidIndex(Index) ||
		!Snapshot.Attributes.IsValidIndex(Index) || Selection[Index] != Change.Attribute)
	{
		Stop();
		return;
	}
	SampleAttribute(*Component, Change.Attribute, Snapshot.Attributes[Index]);
	if (!Publish()) Stop();
}

void UVaCuusGASBinding::Stop()
{
	check(IsInGameThread());
	if (UWorld* World = TimerWorld.Get())
	{
		World->GetTimerManager().ClearTimer(RefreshTimer);
	}
	if (UAbilitySystemComponent* Component = Source.Get())
	{
		for (const FGameplayAttribute& Attribute : Selection)
		{
			if (Attribute.IsValid())
			{
				Component->GetGameplayAttributeValueChangeDelegate(Attribute).RemoveAll(this);
			}
		}
	}
	TimerWorld.Reset();
	Source.Reset();
	OwnerView.Reset();
	Selection.Reset();
}

void UVaCuusGASBinding::BeginDestroy()
{
	Stop();
	Super::BeginDestroy();
}
