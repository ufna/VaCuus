// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
#pragma once

#include "Misc/Build.h"

namespace VaCuusAgent
{
#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
	void Startup();
	void Shutdown();
#else
	inline void Startup() {}
	inline void Shutdown() {}
#endif
}
