// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusMVVMBinding.h"

#include "INotifyFieldValueChanged.h"
#include "MVVMViewModelBase.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"
#include "VaCuusModelLayout.h"
#include "VaCuusView.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(VaCuusMVVMBinding)

namespace
{
/** Resolved only for the duration of one read. */
struct FViewModelField
{
	const FProperty* Value = nullptr;
	UFunction* Getter = nullptr;

	FViewModelField(UMVVMViewModelBase& ViewModel, FName Name)
	{
		if (const FProperty* Property = ViewModel.GetClass()->FindPropertyByName(Name))
		{
			if (Property->HasAnyPropertyFlags(CPF_BlueprintVisible) &&
				!Property->HasAnyPropertyFlags(CPF_Deprecated | CPF_EditorOnly) && Property->ArrayDim == 1)
			{
				Value = Property;
			}
			return;
		}

		UFunction* Function = ViewModel.FindFunction(Name);
		if (Function && Function->HasAllFunctionFlags(FUNC_BlueprintPure | FUNC_Public) &&
			!Function->HasAnyFunctionFlags(FUNC_Static | FUNC_Net) && Function->NumParms == 1)
		{
			const FProperty* Result = Function->GetReturnProperty();
			if (Result && Result->ArrayDim == 1 && !Result->HasAnyPropertyFlags(CPF_ReferenceParm))
			{
				Getter = Function;
				Value = Result;
			}
		}
	}

	void Read(UMVVMViewModelBase& ViewModel, TFunctionRef<void(const void*)> Consume) const
	{
		if (Getter)
		{
			FStructOnScope Params(Getter);
			ViewModel.ProcessEvent(Getter, Params.GetStructMemory());
			Consume(Value->ContainerPtrToValuePtr<void>(Params.GetStructMemory()));
		}
		else
		{
			// A native accessor can supply a temporary. Copy it before the property
			// destroys that storage (Property.cpp:1427-1451).
			Value->PerformOperationWithGetter(&ViewModel, nullptr, Consume);
		}
	}
};
}

UVaCuusMVVMBinding* UVaCuusMVVMBinding::WatchViewModel(UVaCuusView* View, UMVVMViewModelBase* ViewModel,
	FName StructField, const FString& ModelName)
{
	check(IsInGameThread());
	if (!IsValid(ViewModel) || StructField.IsNone()) return nullptr;

	const FViewModelField Field(*ViewModel, StructField);
	const FStructProperty* Property = CastField<FStructProperty>(Field.Value);
	if (!Property) return nullptr;

	UVaCuusMVVMBinding* Binding = NewObject<UVaCuusMVVMBinding>();
	Binding->Members.Add(StructField, NAME_None);
	return Binding->Start(View, ViewModel, Property->Struct, ModelName) ? Binding : nullptr;
}

UVaCuusMVVMBinding* UVaCuusMVVMBinding::WatchViewModelFields(UVaCuusView* View, UMVVMViewModelBase* ViewModel,
	const FInstancedStruct& ModelTemplate, const FString& ModelName)
{
	check(IsInGameThread());
	if (!IsValid(ViewModel) || !ModelTemplate.IsValid()) return nullptr;

	UVaCuusMVVMBinding* Binding = NewObject<UVaCuusMVVMBinding>();
	const UScriptStruct* Type = ModelTemplate.GetScriptStruct();
	for (TFieldIterator<FProperty> It(Type); It; ++It)
	{
		if (!It->HasAnyPropertyFlags(CPF_BlueprintVisible | CPF_Edit) || It->HasAnyPropertyFlags(CPF_Deprecated | CPF_EditorOnly))
		{
			continue;
		}
		// Blueprint struct members have generated suffixes (VaCuusModelLayout.cpp:776-782).
		const FName Field(*It->GetAuthoredName());
		if (Field.IsNone() || Binding->Members.Contains(Field)) return nullptr;
		Binding->Members.Add(Field, It->GetFName());
	}
	return Binding->Start(View, ViewModel, Type, ModelName) ? Binding : nullptr;
}

bool UVaCuusMVVMBinding::Start(UVaCuusView* View, UMVVMViewModelBase* ViewModel, const UScriptStruct* Type,
	const FString& ModelName)
{
	if (!IsValid(View) || !View->IsViewValid() || !Type || Members.IsEmpty()) return false;
	const FVaCuusModelLayout Layout(Type);
	if (Layout.GetFields().IsEmpty() || Layout.GetNumRefused() != 0) return false;

	OwnerView = View;
	Source = ViewModel;
	BoundName = ModelName;
	Snapshot.InitializeAs(Type);
	for (const auto& Pair : Members)
	{
		const auto Field = ViewModel->GetFieldNotificationDescriptor().GetField(ViewModel->GetClass(), Pair.Key);
		if (!Field.IsValid() || !ViewModel->AddFieldValueChangedDelegate(Field,
			INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateUObject(this, &ThisClass::OnFieldChanged)).IsValid())
		{
			Stop();
			return false;
		}
	}
	return Refresh();
}

bool UVaCuusMVVMBinding::ReadField(UMVVMViewModelBase& ViewModel, FName Field, FName Member)
{
	const FViewModelField Input(ViewModel, Field);
	if (!Input.Value) return false;
	const UScriptStruct* Type = Snapshot.GetScriptStruct();
	if (Member.IsNone())
	{
		const FStructProperty* Struct = CastField<FStructProperty>(Input.Value);
		if (!Struct || Struct->Struct != Type) return false;
		Input.Read(ViewModel, [&](const void* Data) { Type->CopyScriptStruct(Snapshot.GetMutableMemory(), Data); });
		return true;
	}

	const FProperty* Output = Type->FindPropertyByName(Member);
	if (!Output || Output->ArrayDim != 1 || !Output->SameType(Input.Value)) return false;
	void* Dest = Output->ContainerPtrToValuePtr<void>(Snapshot.GetMutableMemory());
	Input.Read(ViewModel, [&](const void* Data)
	{
		if (const FBoolProperty* Flag = CastField<FBoolProperty>(Output))
		{
			// The ViewModel and struct can pack this bit at different offsets
			// (UnrealType.h:2698-2703,2720-2725).
			Flag->SetPropertyValue(Dest, CastFieldChecked<FBoolProperty>(Input.Value)->GetPropertyValue(Data));
		}
		else
		{
			Output->CopyCompleteValue(Dest, Data);
		}
	});
	return true;
}

bool UVaCuusMVVMBinding::Update(FName ChangedField)
{
	check(IsInGameThread());
	if (bUpdating) return false;
	TGuardValue<bool> Guard(bUpdating, true);
	UVaCuusView* View = OwnerView.Get();
	UMVVMViewModelBase* ViewModel = Source.Get();
	if (!View || !View->IsViewValid() || !ViewModel || !Snapshot.IsValid()) return false;

	for (const auto& Pair : Members)
	{
		if ((ChangedField.IsNone() || ChangedField == Pair.Key) && !ReadField(*ViewModel, Pair.Key, Pair.Value))
		{
			return false;
		}
	}

	return OwnerView.IsValid() && Source.IsValid() &&
		View->BindOrUpdateModel(BoundName, Snapshot.GetScriptStruct(), Snapshot.GetMemory());
}

void UVaCuusMVVMBinding::OnFieldChanged(UObject* Object, UE::FieldNotification::FFieldId Field)
{
	check(IsInGameThread());
	if (!bUpdating && Object == Source.Get() && !Update(Field.GetName())) Stop();
}

bool UVaCuusMVVMBinding::Refresh()
{
	check(IsInGameThread());
	if (bUpdating) return false;
	if (Update(NAME_None)) return true;
	Stop();
	return false;
}

void UVaCuusMVVMBinding::Stop()
{
	check(IsInGameThread());
	if (UMVVMViewModelBase* ViewModel = Source.Get())
	{
		ViewModel->RemoveAllFieldValueChangedDelegates(this);
	}
	Source.Reset();
	OwnerView.Reset();
}

void UVaCuusMVVMBinding::BeginDestroy()
{
	Stop();
	Super::BeginDestroy();
}
