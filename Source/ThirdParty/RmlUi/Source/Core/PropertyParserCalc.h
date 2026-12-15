#pragma once

#include "../../Include/RmlUi/Core/PropertyParser.h"
#include "../../Include/RmlUi/Core/StyleTypes.h"

namespace Rml {

// Percentages remain relative until the formatting context supplies its containing block.
// The remaining terms depend only on style and viewport, so collapse them to one offset.
struct CalcMetrics {
	float font_size = 1.f;
	float document_font_size = 1.f;
	float dp_ratio = 1.f;
	Vector2f viewport{1.f};
};

bool ParseCalculatedLength(const String& expression, const CalcMetrics& metrics, Style::LengthPercentage& length);

class PropertyParserCalc final : public PropertyParser {
public:
	bool ParseValue(Property& property, const String& value, const ParameterMap& parameters) const override;
};

} // namespace Rml
