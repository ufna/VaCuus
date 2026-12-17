// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "CoreMinimal.h"

#if WITH_EDITOR
class FVaCuusJsViewContext;

namespace VaCuusJsLiveState
{
/** Only NUL-terminated UTF-8 JSON can outlive the old context. Empty means no handoff. */
TArray<char> Save(FVaCuusJsViewContext& View);
void Install(FVaCuusJsViewContext& View, const TArray<char>& Bytes);
}
#endif
