// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "GameFramework/GameUserSettings.h"

#include "VaCuusSettingsProbe.generated.h"

/** Exercise UE's real quality and frame-limit storage without changing the editor's renderer or user profile. */
UCLASS(Transient, NotBlueprintable)
class UVaCuusSettingsProbe final : public UGameUserSettings
{
	GENERATED_BODY()

public:
	virtual void ApplyNonResolutionSettings() override { ++RendererUpdates; }
	virtual void SaveSettings() override { ++DiskWrites; }

	int32 RendererUpdates = 0;
	int32 DiskWrites = 0;
};
