#include "../../Include/RmlUi/Core/ComputedValues.h"
#include "../../Include/RmlUi/Core/Element.h"
#include "ComputeProperty.h"
#include "ElementStyle.h"

namespace Rml {

void Style::ComputedValues::SetBorderRadius(int index, int16_t& fixed, LengthPercentage length)
{
	const float percent = (length.type == LengthPercentage::Percentage ? length.value : 0.f);
	const float px = (length.type == LengthPercentage::Percentage ? length.offset : length.value);
	fixed = percent == 0.f ? (int16_t)Math::Clamp(px, 0.f, 32767.f) : 0;
	if (!offsets && percent != 0.f)
		offsets = MakeUnique<Offsets>();
	if (offsets)
	{
		offsets->radius_percent[index] = percent;
		offsets->radius_offset[index] = px;
	}
}

void Style::ComputedValues::ResolveBorderRadii(CornerSizes& result, const Vector2f* border_size) const
{
	// RCSS has one circular radius per corner. Use the shorter outer side
	// so 50% means a disk on a square and a capsule on a wide button.
	const Vector2f size = border_size ? *border_size : element->GetBox().GetSize(BoxArea::Border);
	const float scale = 0.01f * Math::Min(size.x, size.y);
	for (int i = 0; i < 4; ++i)
		if (offsets->radius_percent[i] != 0.f)
			result[i] = Math::Clamp(scale * offsets->radius_percent[i] + offsets->radius_offset[i], 0.f, 32767.f);
}

const AnimationList* Style::ComputedValues::animation() const
{
	if (auto p = GetLocalPropertyWithResolvedVariables(PropertyId::Animation))
	{
		if (p->unit == Unit::ANIMATION)
			return &(p->value.GetReference<AnimationList>());
	}
	return nullptr;
}

const TransitionList* Style::ComputedValues::transition() const
{
	if (auto p = GetLocalPropertyWithResolvedVariables(PropertyId::Transition))
	{
		if (p->unit == Unit::TRANSITION)
			return &(p->value.GetReference<TransitionList>());
	}
	return nullptr;
}

String Style::ComputedValues::font_family() const
{
	if (auto p = element->GetProperty(PropertyId::FontFamily))
		return ComputeFontFamily(p->Get<String>());

	return String();
}

String Style::ComputedValues::cursor() const
{
	if (auto p = element->GetProperty(PropertyId::Cursor))
		return p->Get<String>();

	return String();
}

const Property* ComputedValues::GetLocalPropertyWithResolvedVariables(PropertyId id) const
{
	return element->GetStyle()->GetLocalPropertyWithResolvedVariables(id);
}

float ResolveValueOr(Style::LengthPercentageAuto length, float base_value, float default_value)
{
	if (length.type == Style::LengthPercentageAuto::Length)
		return length.clamp_to_zero ? Math::Max(0.f, length.value) : length.value;
	else if (length.type == Style::LengthPercentageAuto::Percentage && base_value >= 0.f)
	{
		const float result = length.value * 0.01f * base_value + length.offset;
		return length.clamp_to_zero ? Math::Max(0.f, result) : result;
	}
	return default_value;
}

float ResolveValueOr(Style::LengthPercentage length, float base_value, float default_value)
{
	if (length.type == Style::LengthPercentage::Length)
		return length.clamp_to_zero ? Math::Max(0.f, length.value) : length.value;
	else if (length.type == Style::LengthPercentage::Percentage && base_value >= 0.f)
	{
		const float result = length.value * 0.01f * base_value + length.offset;
		return length.clamp_to_zero ? Math::Max(0.f, result) : result;
	}
	return default_value;
}

} // namespace Rml
