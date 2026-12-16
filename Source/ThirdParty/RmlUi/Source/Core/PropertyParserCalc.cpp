#include "PropertyParserCalc.h"
#include "ComputeProperty.h"
#include "PropertyParserNumber.h"
#include <cmath>

namespace Rml {
namespace {

struct Term {
	// A scalar carries its number in pixels. Only a scalar may be the divisor or a scale factor.
	float pixels = 0;
	float percent = 0;
	bool scalar = false;

	bool Valid() const { return std::isfinite(pixels) && std::isfinite(percent); }
};

class Expression {
public:
	Expression(const String& text, const CalcMetrics& metrics, bool allow_percent = true) :
		text(text), metrics(metrics), allow_percent(allow_percent) {}

	bool Read(Term& result)
	{
		if (!Consume("calc(") || !Sum(result, 0) || !Consume(")"))
			return false;
		Skip();
		return i == text.size() && !result.scalar;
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

		if (!Consume("%"))
			while (i < text.size() && ((text[i] >= 'a' && text[i] <= 'z') || (text[i] >= 'A' && text[i] <= 'Z')))
				++i;

		Property property;
		if (!PropertyParserNumber(Unit::NUMBER_LENGTH_PERCENT).ParseValue(property, text.substr(start, i - start), {}))
			return false;
		const NumericValue value = property.GetNumericValue();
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

bool PropertyParserCalc::ParseValue(Property& property, const String& value, const ParameterMap& parameters) const
{
	Term length;
	if (!Expression(value, {}, !parameters.count("length")).Read(length))
		return false;
	property.value = value;
	property.unit = Unit::CALC;
	return true;
}

} // namespace Rml
