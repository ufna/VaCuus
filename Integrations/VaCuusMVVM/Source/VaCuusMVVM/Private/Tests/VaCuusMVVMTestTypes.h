// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "CoreMinimal.h"
#include "MVVMViewModelBase.h"

#include "VaCuusMVVMTestTypes.generated.h"

USTRUCT(BlueprintType)
struct FVaCuusMVVMTestPanel
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Test")
	int32 Score = 11;
	UPROPERTY(BlueprintReadOnly, Category = "Test")
	int32 Bonus = 12;
};

USTRUCT()
struct FVaCuusMVVMTestMismatch
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Test")
	FString Score;
};

UCLASS(Transient, Hidden, HideDropdown)
class UVaCuusMVVMTestSource : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Test")
	FVaCuusMVVMTestPanel Panel;

	UPROPERTY(BlueprintReadOnly, Category = "Test")
	FVaCuusMVVMTestPanel Silent;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Test")
	int32 Score = 20;

	UFUNCTION(BlueprintPure, FieldNotify, Category = "Test")
	int32 Bonus() const
	{
		++GetterReads;
		return Score * 2;
	}

	void SetScore(int32 Value)
	{
		if (UE_MVVM_SET_PROPERTY_VALUE(Score, Value))
		{
			UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Bonus);
		}
	}

	void SetPanelScore(int32 Value)
	{
		Panel.Score = Value;
		UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Panel);
	}

	mutable int32 GetterReads = 0;
};
