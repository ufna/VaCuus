// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusPlayerScreen.h"

#include "VaCuusUMGWidget.h"
#include "Blueprint/WidgetTree.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(VaCuusPlayerScreen)

bool UVaCuusPlayerScreen::Initialize()
{
	check(IsInGameThread());
	if (!Super::Initialize())
	{
		return false;
	}

	// Build the UObject tree now so the game can configure the document before
	// AddToPlayerScreen takes the Slate widget and starts the first load.
	WidgetTree->RootWidget = WidgetTree->ConstructWidget<UVaCuusWidget>();
	return true;
}

UVaCuusWidget* UVaCuusPlayerScreen::GetSurface() const
{
	check(IsInGameThread());
	return Cast<UVaCuusWidget>(GetRootWidget());
}
