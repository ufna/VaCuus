// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
namespace VaCuusProfile
{
/** One view's callback phase. The subsequent promise drain shares a runtime-wide queue. */
struct FCallbacks
{
	uint64 Timers = 0;
	uint64 AnimationFrames = 0;
	double TotalMs = 0;
	int32 Samples = 0;
};

/** Valid during that view's synchronous callback phase only. Null outside a profiled pump. */
VACUUS_API FCallbacks* CurrentCallbacks(uint32 View);
}
#endif
