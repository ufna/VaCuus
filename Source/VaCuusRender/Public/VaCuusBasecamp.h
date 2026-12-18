// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "CoreTypes.h"

class AActor;
class UWorld;
class UVaCuusView;

namespace VaCuusBasecamp
{
/** Development sample. Spawn before loading Basecamp/camp.rml. Destroy the returned actor with the view. */
VACUUSRENDER_API AActor* SpawnHero(UWorld* World, UVaCuusView* View);
}
