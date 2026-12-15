// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
#pragma once

#include "../../Include/RmlUi/Core/StringUtilities.h"

namespace Rml {

// Preserve the fast ASCII path and its subpixel kerning for the existing HUD.
inline bool NeedsShaping(StringView text)
{
	for (const char c : text)
	{
		if (static_cast<unsigned char>(c) >= 0xcc)
		{
			for (auto it = StringIteratorU8(text); it; ++it)
			{
				const auto cp = static_cast<uint32_t>(*it);
				if ((cp >= 0x300 && cp <= 0x36f) || (cp >= 0x590 && cp <= 0x109f) ||
					(cp >= 0x1100 && cp <= 0x11ff) || (cp >= 0x1700 && cp <= 0x1cff) ||
					(cp >= 0x200c && cp <= 0x200f) || (cp >= 0x202a && cp <= 0x202e) ||
					(cp >= 0x2066 && cp <= 0x2069) || (cp >= 0xfb1d && cp <= 0xfeff) ||
					(cp >= 0x10a00 && cp <= 0x11fff) || (cp >= 0x1e800 && cp <= 0x1eeff))
					return true;
			}
			break;
		}
	}
	return false;
}

} // namespace Rml
