// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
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
