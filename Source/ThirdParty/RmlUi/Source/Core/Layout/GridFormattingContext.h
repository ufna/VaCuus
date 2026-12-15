#pragma once

#include "../../../Include/RmlUi/Core/PropertyParser.h"
#include "FormattingContext.h"

namespace Rml {

class PropertyParserGrid final : public PropertyParser {
public:
	bool ParseValue(Property& property, const String& value, const ParameterMap& parameters) const override;
};

class GridFormattingContext final : public FormattingContext {
public:
	static UniquePtr<LayoutBox> Format(ContainerBox* parent_container, Element* element, const Box* override_initial_box);
};

} // namespace Rml
