// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "CoreMinimal.h"
#include "FieldNotificationId.h"
#include "StructUtils/InstancedStruct.h"
#include "UObject/Object.h"

#include "VaCuusMVVMBinding.generated.h"

class UMVVMViewModelBase;
class UVaCuusView;

/** One game-thread FieldNotify subscription per selected field. Retain the binding and ViewModel in UPROPERTYs. */
UCLASS(BlueprintType, Transient)
class VACUUSMVVM_API UVaCuusMVVMBinding : public UObject
{
	GENERATED_BODY()

public:
	/**
	 * Use a single FieldNotify struct property or parameterless pure struct getter as the model.
	 * The struct members appear directly under ModelName in RML.
	 */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|MVVM", meta = (DisplayName = "Watch VaCuus ViewModel"))
	static UVaCuusMVVMBinding* WatchViewModel(UVaCuusView* View, UMVVMViewModelBase* ViewModel,
		FName StructField, const FString& ModelName = TEXT("vm"));

	/**
	 * Project existing FieldNotify properties and pure getters onto a model. Each exposed
	 * top-level member of ModelTemplate must match by authored name and reflected type.
	 * Only the struct type is used. Use Make Instanced Struct to supply it in Blueprints.
	 */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|MVVM", meta = (DisplayName = "Watch VaCuus ViewModel Fields"))
	static UVaCuusMVVMBinding* WatchViewModelFields(UVaCuusView* View, UMVVMViewModelBase* ViewModel,
		const FInstancedStruct& ModelTemplate, const FString& ModelName = TEXT("vm"));

	/** Re-read every selected field, for example after a language change. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|MVVM")
	bool Refresh();

	/** Remove this binding's subscriptions. The view retains its last sample. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|MVVM")
	void Stop();

	virtual void BeginDestroy() override;

private:
	bool Start(UVaCuusView* View, UMVVMViewModelBase* ViewModel, const UScriptStruct* Type, const FString& ModelName);
	void OnFieldChanged(UObject* Object, UE::FieldNotification::FFieldId Field);
	bool Update(FName ChangedField);
	bool ReadField(UMVVMViewModelBase& ViewModel, FName Field, FName Member);

	UPROPERTY(Transient)
	FInstancedStruct Snapshot;

	// Names survive a Blueprint recompile without holding stale FProperty pointers.
	// NAME_None as destination means the field supplies the entire struct.
	TMap<FName, FName> Members;
	FString BoundName;
	TWeakObjectPtr<UVaCuusView> OwnerView;
	TWeakObjectPtr<UMVVMViewModelBase> Source;
	bool bUpdating = false;
};
