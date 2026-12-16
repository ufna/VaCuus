// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS
// Only the isolated Preview parity test owns this clock. A negative tick restores real time.
namespace VaCuusTestClock
{
	VACUUS_API void SetPreviewTick(int32 Tick);
	bool IsStepping();
}
#endif
