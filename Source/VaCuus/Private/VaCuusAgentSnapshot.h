// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
#pragma once

#include "VaCuusModelLayout.h"
#include "VaCuusWriteRouter.h"
#include "Dom/JsonObject.h"
#include "UObject/UnrealType.h"

namespace VaCuusAgent
{
// The snapshot is a Preview data file, not a string dump. In particular, "false"
// and false have different truth values in JS. Walk only the applied UI shadow,
// using the same leaf conversion as model.get and restoring flattened structs.
struct FSnapshot
{
	int32 RemainingNodes = 100000;
	int32 RemainingChars = 2 * 1024 * 1024;

	TSharedPtr<FJsonValue> Leaf(EVaCuusFieldKind Kind, const FProperty* Property, const void* Address)
	{
		FVaCuusJsValue Value;
		if (--RemainingNodes < 0 || !FVaCuusWriteRouter::ReadScalarValue(Kind, Property, Address, Value))
			return {};
		switch (Value.Kind)
		{
			case EVaCuusJsValueKind::Bool: return MakeShared<FJsonValueBoolean>(Value.bBool);
			case EVaCuusJsValueKind::Number:
				if (FMath::IsFinite(Value.Number)) return MakeShared<FJsonValueNumber>(Value.Number);
				break;
			case EVaCuusJsValueKind::String:
				RemainingChars -= Value.String.Len();
				if (RemainingChars >= 0) return MakeShared<FJsonValueString>(Value.String);
				break;
			case EVaCuusJsValueKind::Null: break;
		}
		return {};
	}

	bool Read(const FVaCuusModelLayout& Layout, const void* Base, TSharedRef<FJsonObject> Root)
	{
		if (!Base || --RemainingNodes < 0) return false;
		for (const auto& Entry : Layout.GetFields())
		{
			if ((RemainingChars -= Entry.WireName.Len()) < 0) return false;
			TSharedRef<FJsonObject> Owner = Root;
			FString Key = Entry.WireName;
			FString Head, Tail;
			while (Key.Split(TEXT("."), &Head, &Tail))
			{
				if (!Owner->HasField(Head)) Owner->SetObjectField(Head, MakeShared<FJsonObject>());
				const TSharedPtr<FJsonObject>* Child = nullptr;
				if (!Owner->TryGetObjectField(Head, Child)) return false;
				Owner = Child->ToSharedRef();
				Key = Tail;
			}
			const void* Address = Entry.Property->ContainerPtrToValuePtr<void>(Entry.ContainerPtr(Base));
			if (!Entry.ArrayDesc)
			{
				auto Value = Leaf(Entry.Kind, Entry.Property, Address);
				if (!Value) return false;
				Owner->SetField(Key, Value);
				continue;
			}
			const auto& Desc = *Entry.ArrayDesc;
			FScriptArrayHelper Array(Desc.ArrayProperty, Address);
			if (Array.Num() > RemainingNodes) return false;
			TArray<TSharedPtr<FJsonValue>> Items;
			Items.Reserve(Array.Num());
			for (int32 Index = 0; Index < Array.Num(); ++Index)
			{
				const void* Item = Array.GetRawPtr(Index);
				if (Desc.IsStructElement())
				{
					auto Row = MakeShared<FJsonObject>();
					if (!Read(*Desc.ElementLayout, Item, Row)) return false;
					Items.Add(MakeShared<FJsonValueObject>(Row));
				}
				else
				{
					auto Value = Leaf(Desc.ElementKind, Desc.Inner, Item);
					if (!Value) return false;
					Items.Add(Value);
				}
			}
			Owner->SetArrayField(Key, MoveTemp(Items));
		}
		return true;
	}
};
}
