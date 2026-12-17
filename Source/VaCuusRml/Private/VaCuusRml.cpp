// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Modules/ModuleManager.h"

#if defined(VACUUS_TEXT_SHAPING) && VACUUS_TEXT_SHAPING && !IS_MONOLITHIC
#include "HAL/UnrealMemory.h"

// The engine's static HarfBuzz archive expects these four C callbacks. SlateCore
// defines them privately (UE 5.8 FontCacheHarfBuzz.cpp:21-58), so only a
// monolithic link can reuse that copy. A plugin DLL must own its callbacks.
extern "C"
{
	void* HarfBuzzMalloc(size_t Bytes)
	{
		return FMemory::Malloc(Bytes);
	}

	void* HarfBuzzCalloc(size_t Count, size_t Stride)
	{
		if (!Count || !Stride || Count > SIZE_T(-1) / Stride)
		{
			return nullptr;
		}
		const size_t Bytes = Count * Stride;
		void* Block = FMemory::Malloc(Bytes);
		if (Block)
		{
			FMemory::Memzero(Block, Bytes);
		}
		return Block;
	}

	void* HarfBuzzRealloc(void* Block, size_t Bytes)
	{
		return FMemory::Realloc(Block, Bytes);
	}

	void HarfBuzzFree(void* Block)
	{
		FMemory::Free(Block);
	}
}
#endif

IMPLEMENT_MODULE(FDefaultModuleImpl, VaCuusRml)
