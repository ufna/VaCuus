// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "CoreTypes.h"

/** Prompt family for the last intentional input delivered to one view. */
enum class EVaCuusInputDevice : uint8
{
	Keyboard, // Includes mouse
	Gamepad,
	Touch
};
