#pragma once

#include "../../Include/RmlUi/Core/Types.h"

namespace Rml {

// Keep parse-time warnings and invalid var() substitutions equally useful.
// These hints are attached to a rejected declaration, never speculative
// parser attempts while a shorthand is trying its alternative grammars.
inline const char* StyleDeclarationHint(const String& name, const String& value)
{
	if (name.compare(0, 4, "grid") == 0)
	{
		if (value.find("subgrid") != String::npos || value.find("masonry") != String::npos)
			return " Unsupported Grid mode. Use explicit tracks or repeat() instead of subgrid or masonry.";
		if (value.find("auto-flow") != String::npos)
			return " Use grid: auto-flow [dense] <row sizes> / <columns> or grid: <rows> / auto-flow [dense] <column sizes>.";
		if (value.find("minmax(") != String::npos)
			return " Invalid minmax() track. Use a length, auto or intrinsic minimum and a flexible or intrinsic maximum.";
		if (name == "grid-template-areas")
			return " Each quoted row needs the same cell count and each area must form a rectangle.";
		return " Check Grid tracks and line names. Use positive fr shares and integer spans. Named spans are unsupported.";
	}
	if (name == "animation" || name == "transition")
	{
		if (value.find("cubic-bezier(") != String::npos || value.find("steps(") != String::npos)
			return " Unsupported timing function. Use linear, ease, ease-in, ease-out, ease-in-out or an RCSS tween.";
		return " Use a positive duration in s or ms, an optional delay and a supported tween. Keep time and length units separate in calc().";
	}
	if (name == "transform")
		return " Check transform arguments and commas. Translate X/Y take lengths or percentages, Z takes lengths, scale takes numbers and rotation takes angles. Use one unit for perspective().";
	if (value.find("calc(") != String::npos)
		return " Check that this property accepts calc(). Match units, put spaces around + and -, and divide only by a nonzero number.";
	return "";
}

} // namespace Rml
