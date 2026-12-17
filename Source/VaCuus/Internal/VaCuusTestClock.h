// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS
// Isolated automation can drive explicit frames. A negative tick restores real time.
namespace VaCuusTestClock
{
	VACUUS_API void SetPreviewTick(int32 Tick);
	bool IsStepping();
}
#endif
