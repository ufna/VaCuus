// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "Blueprint/UserWidget.h"

#include "VaCuusPlayerScreen.generated.h"

class UVaCuusWidget;

/**
 * One VaCuus view filling one local player's layer, without a Widget Blueprint.
 * Create with the local controller, configure GetSurface(), then AddToPlayerScreen().
 * RemoveFromParent() retires just this screen through the normal UMG lifecycle.
 */
UCLASS(NotBlueprintable, meta = (DisplayName = "VaCuus Player Screen"))
class VACUUSRENDER_API UVaCuusPlayerScreen final : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;

	/** Available after Create Widget, before the document or Slate surface is built. */
	UFUNCTION(BlueprintPure, Category = "VaCuus")
	UVaCuusWidget* GetSurface() const;
};
