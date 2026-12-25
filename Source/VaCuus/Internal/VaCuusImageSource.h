// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include <RmlUi/Core/FileInterface.h>
#include <string_view>

namespace VaCuusImageSource
{
// JoinPath leaves schemes alone (SystemInterface.cpp:62-68). Strip the prefix only for
// file lookup so RmlUi can cache and release the color and mask versions independently.
inline bool Load(Rml::FileInterface& Files, const Rml::String& Source, Rml::String& Bytes, bool& bAlphaMask)
{
	constexpr std::string_view Prefix = "mask://";
	bAlphaMask = Source.compare(0, Prefix.size(), Prefix) == 0;
	if (!bAlphaMask)
	{
		return Files.LoadFile(Source, Bytes);
	}

	// Loose files and cooked bundle keys must resolve to the same DevUI path.
	std::string_view Path(Source);
	Path.remove_prefix(Prefix.size());
	if (Path.find_first_of(":\\") != Path.npos || Path.find('\0') != Path.npos)
	{
		return false;
	}
	for (;;)
	{
		const auto Slash = Path.find('/');
		const auto Part = Path.substr(0, Slash);
		if (Part.empty() || Part == "." || Part == "..")
		{
			return false;
		}
		if (Slash == Path.npos)
		{
			return Files.LoadFile(Source.substr(Prefix.size()), Bytes);
		}
		Path.remove_prefix(Slash + 1);
	}
}
} // namespace VaCuusImageSource
