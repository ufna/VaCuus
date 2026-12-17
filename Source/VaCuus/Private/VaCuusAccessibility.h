// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "VaCuusInteractiveSnapshot.h"

namespace Rml { class Element; class ElementDocument; }

namespace VaCuusAccessibility
{
/** UI-thread scratch scoped to one document. Only values in the snapshot cross threads. */
class FCollector
{
public:
	void BeginDocument(Rml::ElementDocument& Document);
	/** False suppresses semantic descendants, without pruning the pointer or navigation walk. */
	bool Collect(Rml::Element& Element, FIntRect Bounds, const FIntRect& Clip, FVaCuusInteractiveSnapshot& Snapshot);

private:
	TMap<FString, FString> Labels;
};

void Activate(Rml::Context& Context, FIntPoint Position, uint64 Id);
}
