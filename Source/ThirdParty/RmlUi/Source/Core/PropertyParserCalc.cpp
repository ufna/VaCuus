#include "PropertyParserCalc.h"
#include "ComputeProperty.h"
#include "PropertyParserNumber.h"
#include <cmath>
#include <cstdlib>

namespace Rml {
namespace {

struct Term {
	// A scalar carries its number in pixels. Only a scalar may be the divisor or a scale factor.
	float pixels = 0;
	float percent = 0;
	bool scalar = false;

	Vector<NumericValue> components;

	void Accumulate(NumericValue value)
	{
		for (auto& component : components)
		{
			if (component.unit == value.unit)
			{
				component.number += value.number;
				return;
			}
		}
		components.push_back(value);
	}

	bool Valid() const
	{
		for (const auto& component : components)
			if (!std::isfinite(component.number))
				return false;
		return std::isfinite(pixels) && std::isfinite(percent);
	}
};

class Expression {
public:
	Expression(const String& text, const CalcMetrics& metrics, bool allow_percent = true,
		CalcDimension dimension = CalcDimension::Length, bool retain_units = false) :
		text(text), metrics(metrics), allow_percent(allow_percent), dimension(dimension), retain_units(retain_units) {}

	bool Read(Term& result)
	{
		if (!Consume("calc(") || !Sum(result, 0) || !Consume(")"))
			return false;
		Skip();
		return i == text.size() && result.scalar == (dimension == CalcDimension::Number);
	}

private:
	void Skip()
	{
		while (i < text.size() && StringUtilities::IsWhitespace(text[i]))
			++i;
	}

	bool Consume(const char* token)
	{
		size_t j = i;
		while (*token)
		{
			if (j == text.size() || text[j++] != *token++)
				return false;
		}
		i = j;
		return true;
	}

	bool Sum(Term& result, int depth)
	{
		if (depth > 32 || !Product(result, depth))
			return false;
		while (i < text.size() && (text[i] == '+' || text[i] == '-'))
		{
			// Binary + and - require surrounding whitespace in CSS. Unary signs belong to a number.
			if (!i || !StringUtilities::IsWhitespace(text[i - 1]) || i + 1 == text.size() || !StringUtilities::IsWhitespace(text[i + 1]))
				return false;
			const float sign = text[i++] == '+' ? 1.f : -1.f;
			Term right;
			if (!Product(right, depth) || result.scalar != right.scalar)
				return false;
			result.pixels += sign * right.pixels;
			result.percent += sign * right.percent;
			for (auto component : right.components)
				result.Accumulate({sign * component.number, component.unit});
			if (!result.Valid())
				return false;
		}
		return true;
	}

	bool Product(Term& result, int depth)
	{
		if (!Atom(result, depth))
			return false;
		Skip();
		while (i < text.size() && (text[i] == '*' || text[i] == '/'))
		{
			const bool divide = text[i++] == '/';
			Term right;
			if (!Atom(right, depth))
				return false;
			if (!divide && result.scalar)
				std::swap(result, right);
			if (!right.scalar || (divide && right.pixels == 0))
				return false;
			const float factor = divide ? 1.f / right.pixels : right.pixels;
			result.pixels *= factor;
			result.percent *= factor;
			for (auto& component : result.components)
				component.number *= factor;
			if (!result.Valid())
				return false;
			Skip();
		}
		return true;
	}

	bool Digits()
	{
		const size_t start = i;
		while (i < text.size() && text[i] >= '0' && text[i] <= '9')
			++i;
		return start != i;
	}

	bool Atom(Term& result, int depth)
	{
		Skip();
		if (Consume("(") || Consume("calc("))
			return Sum(result, depth + 1) && Consume(")");

		// Isolate exactly one CSS number before passing it on. The legacy number parser
		// accepts a numeric prefix, which would otherwise let malformed arithmetic through.
		const size_t start = i;
		if (!Consume("-"))
			Consume("+");
		const bool whole = Digits();
		if (Consume("."))
		{
			if (!Digits())
				return false;
		}
		else if (!whole)
			return false;

		if (i + 1 < text.size() && (text[i] == 'e' || text[i] == 'E') && text[i + 1] != 'm' && text[i + 1] != 'M')
		{
			++i;
			if (!Consume("-"))
				Consume("+");
			if (!Digits())
				return false;
		}

		const auto unit_start = i;
		if (!Consume("%"))
			while (i < text.size() && ((text[i] >= 'a' && text[i] <= 'z') || (text[i] >= 'A' && text[i] <= 'Z')))
				++i;

		if (dimension != CalcDimension::Length)
		{
			const String unit = StringUtilities::ToLower(text.substr(unit_start, i - unit_start));
			const String number = text.substr(start, unit_start - start);
			char* end = nullptr;
			result.pixels = std::strtof(number.c_str(), &end);
			if (end != number.c_str() + number.size())
				return false;
			if (unit.empty())
				result.scalar = true;
			else if (dimension == CalcDimension::Time)
			{
				if (unit == "ms") result.pixels *= 0.001f;
				else if (unit != "s") return false;
			}
			else if (dimension == CalcDimension::Angle)
			{
				if (unit == "deg") result.pixels = Math::DegreesToRadians(result.pixels);
				else if (unit == "turn") result.pixels *= 2.f * Math::RMLUI_PI;
				else if (unit == "grad") result.pixels *= Math::RMLUI_PI / 200.f;
				else if (unit != "rad") return false;
			}
			else
				return false;
			return result.Valid();
		}
		Property property;
		if (!PropertyParserNumber(Unit::NUMBER_LENGTH_PERCENT).ParseValue(property, text.substr(start, i - start), {}))
			return false;
		const NumericValue value = property.GetNumericValue();
		if (retain_units && value.unit != Unit::NUMBER)
			result.Accumulate(value);
		if (value.unit == Unit::PERCENT)
		{
			if (!allow_percent)
				return false;
			result.percent = value.number;
		}
		else if (value.unit == Unit::NUMBER)
		{
			result.scalar = true;
			result.pixels = value.number;
		}
		else
			result.pixels = ComputeLength(value, metrics.font_size, metrics.document_font_size, metrics.dp_ratio, metrics.viewport);
		return result.Valid();
	}

	const String& text;
	const CalcMetrics& metrics;
	bool allow_percent;
	CalcDimension dimension;
	bool retain_units;
	size_t i = 0;
};

} // namespace

bool ParseCalculatedLength(const String& expression, const CalcMetrics& metrics, Style::LengthPercentage& length)
{
	Term value;
	if (!Expression(expression, metrics).Read(value))
		return false;

	using Length = Style::LengthPercentage;
	length = value.percent == 0 ? Length(Length::Length, value.pixels) : Length(Length::Percentage, value.percent, value.pixels);
	return true;
}

bool ParseCalculatedTerms(const String& expression, bool allow_percent, Vector<NumericValue>& terms)
{
	Term value;
	if (!Expression(expression, {}, allow_percent, CalcDimension::Length, true).Read(value))
		return false;
	terms = std::move(value.components);
	return !terms.empty();
}

bool ParseCalculatedValue(const String& expression, CalcDimension dimension, float& result)
{
	Term value;
	if (dimension == CalcDimension::Length || !Expression(expression, {}, false, dimension).Read(value))
		return false;
	result = value.pixels;
	return true;
}

bool PropertyParserCalc::ParseValue(Property& property, const String& value, const ParameterMap& parameters) const
{
	if (parameters.count("number"))
	{
		float scalar = 0.f;
		if (!ParseCalculatedValue(value, CalcDimension::Number, scalar))
			return false;
		property.value = scalar;
		property.unit = Unit::NUMBER;
		return true;
	}
	Term length;
	if (!Expression(value, {}, !parameters.count("length")).Read(length))
		return false;
	property.value = value;
	property.unit = Unit::CALC;
	return true;
}

} // namespace Rml
