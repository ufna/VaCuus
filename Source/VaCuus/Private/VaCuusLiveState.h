// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "CoreMinimal.h"

#if WITH_EDITOR
class IVaCuusDocumentHost;
class IVaCuusScriptHost;

namespace VaCuusLiveState
{
/** UI thread. A replacement of the same file may inherit local state from its predecessor. */
void Reload(IVaCuusDocumentHost& Host, IVaCuusScriptHost* Script, uint32 ViewId, const FString& Path, uint64 Serial);
}
#endif
