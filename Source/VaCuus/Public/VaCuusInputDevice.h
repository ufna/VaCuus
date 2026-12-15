// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.

#pragma once

#include "CoreTypes.h"

/** Prompt family for the last intentional input delivered to one view. */
enum class EVaCuusInputDevice : uint8
{
	Keyboard, // Includes mouse
	Gamepad,
	Touch
};
