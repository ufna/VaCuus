// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "VaCuusJsValue.h"

#include "VaCuusJsLibrary.generated.h"

/** Typed constructors keep the read-only payload and its kind in sync for Call Js. */
UCLASS()
class VACUUS_API UVaCuusJsLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Pass text to Call Js as a single string argument, including any quotes or line breaks. */
	UFUNCTION(BlueprintPure, Category = "VaCuus|JavaScript", meta = (DisplayName = "Make JS String"))
	static FVaCuusJsValue MakeJsString(const FString& Value)
	{
		return FVaCuusJsValue::MakeString(Value);
	}

	/** Pass a JavaScript number to Call Js. */
	UFUNCTION(BlueprintPure, Category = "VaCuus|JavaScript", meta = (DisplayName = "Make JS Number"))
	static FVaCuusJsValue MakeJsNumber(double Value)
	{
		return FVaCuusJsValue::MakeNumber(Value);
	}

	/** Pass a JavaScript boolean to Call Js. */
	UFUNCTION(BlueprintPure, Category = "VaCuus|JavaScript", meta = (DisplayName = "Make JS Bool"))
	static FVaCuusJsValue MakeJsBool(bool Value)
	{
		return FVaCuusJsValue::MakeBool(Value);
	}

	/** Pass an explicit null argument to Call Js, preserving its position in the array. */
	UFUNCTION(BlueprintPure, Category = "VaCuus|JavaScript", meta = (DisplayName = "Make JS Null"))
	static FVaCuusJsValue MakeJsNull()
	{
		return FVaCuusJsValue::MakeNull();
	}
};
