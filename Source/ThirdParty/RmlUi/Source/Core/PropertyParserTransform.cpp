#include "PropertyParserTransform.h"
#include "../../Include/RmlUi/Core/NumericValue.h"
#include "../../Include/RmlUi/Core/Transform.h"
#include "../../Include/RmlUi/Core/TransformPrimitive.h"
#include "PropertyParserCalc.h"
#include <cstring>
#include <cmath>

namespace Rml {

PropertyParserTransform::PropertyParserTransform() :
	number(Unit::NUMBER), length(Unit::LENGTH, Unit::PX), length_pct(Unit::LENGTH_PERCENT, Unit::PX), angle(Unit::ANGLE, Unit::RAD)
{}

PropertyParserTransform::~PropertyParserTransform() {}

bool PropertyParserTransform::ParseValue(Property& property, const String& value, const ParameterMap& /*parameters*/) const
{
	if (value == "none")
	{
		property.value = Variant(TransformPtr());
		property.unit = Unit::TRANSFORM;
		return true;
	}

	TransformPtr transform = MakeShared<Transform>();

	char const* next = value.c_str();

	NumericValue args[16];
	Array<Vector<NumericValue>, 3> translations;

	const PropertyParser* number16[] = {&number, &number, &number, &number, &number, &number, &number, &number, &number, &number, &number, &number,
		&number, &number, &number, &number};
	const PropertyParser* lengthpct2_length1[] = {&length_pct, &length_pct, &length};
	const PropertyParser* number3angle1[] = {&number, &number, &number, &angle};
	const PropertyParser* angle2[] = {&angle, &angle};
	const PropertyParser* length1[] = {&length};

	// For semantic purposes, define subsets of the above parsers when scanning primitives below.
	auto lengthpct1 = lengthpct2_length1;
	auto lengthpct2 = lengthpct2_length1;
	auto angle1 = angle2;
	auto number1 = number16;
	auto number2 = number16;
	auto number3 = number16;
	auto number6 = number16;

	while (*next)
	{
		using namespace Transforms;
		int bytes_read = 0;

		if (Scan(bytes_read, next, "perspective", length1, args, 1))
		{
			transform->AddPrimitive({Perspective(args)});
		}
		else if (Scan(bytes_read, next, "matrix", number6, args, 6))
		{
			transform->AddPrimitive({Matrix2D(args)});
		}
		else if (Scan(bytes_read, next, "matrix3d", number16, args, 16))
		{
			transform->AddPrimitive({Matrix3D(args)});
		}
		else if (Scan(bytes_read, next, "translateX", lengthpct1, args, 1, &translations))
		{
			transform->AddPrimitive({TranslateX(args)});
		}
		else if (Scan(bytes_read, next, "translateY", lengthpct1, args, 1, &translations))
		{
			transform->AddPrimitive({TranslateY(args)});
		}
		else if (Scan(bytes_read, next, "translateZ", length1, args, 1, &translations))
		{
			transform->AddPrimitive({TranslateZ(args)});
		}
		else if (Scan(bytes_read, next, "translate", lengthpct2, args, 2, &translations))
		{
			transform->AddPrimitive({Translate2D(args)});
		}
		else if (Scan(bytes_read, next, "translate", lengthpct1, args, 1, &translations))
		{
			transform->AddPrimitive({TranslateX(args)});
		}
		else if (Scan(bytes_read, next, "translate3d", lengthpct2_length1, args, 3, &translations))
		{
			transform->AddPrimitive({Translate3D(args)});
		}
		else if (Scan(bytes_read, next, "scaleX", number1, args, 1))
		{
			transform->AddPrimitive({ScaleX(args)});
		}
		else if (Scan(bytes_read, next, "scaleY", number1, args, 1))
		{
			transform->AddPrimitive({ScaleY(args)});
		}
		else if (Scan(bytes_read, next, "scaleZ", number1, args, 1))
		{
			transform->AddPrimitive({ScaleZ(args)});
		}
		else if (Scan(bytes_read, next, "scale", number2, args, 2))
		{
			transform->AddPrimitive({Scale2D(args)});
		}
		else if (Scan(bytes_read, next, "scale", number1, args, 1))
		{
			args[1] = args[0];
			transform->AddPrimitive({Scale2D(args)});
		}
		else if (Scan(bytes_read, next, "scale3d", number3, args, 3))
		{
			transform->AddPrimitive({Scale3D(args)});
		}
		else if (Scan(bytes_read, next, "rotateX", angle1, args, 1))
		{
			transform->AddPrimitive({RotateX(args)});
		}
		else if (Scan(bytes_read, next, "rotateY", angle1, args, 1))
		{
			transform->AddPrimitive({RotateY(args)});
		}
		else if (Scan(bytes_read, next, "rotateZ", angle1, args, 1))
		{
			transform->AddPrimitive({RotateZ(args)});
		}
		else if (Scan(bytes_read, next, "rotate", angle1, args, 1))
		{
			transform->AddPrimitive({Rotate2D(args)});
		}
		else if (Scan(bytes_read, next, "rotate3d", number3angle1, args, 4))
		{
			transform->AddPrimitive({Rotate3D(args)});
		}
		else if (Scan(bytes_read, next, "skewX", angle1, args, 1))
		{
			transform->AddPrimitive({SkewX(args)});
		}
		else if (Scan(bytes_read, next, "skewY", angle1, args, 1))
		{
			transform->AddPrimitive({SkewY(args)});
		}
		else if (Scan(bytes_read, next, "skew", angle2, args, 2))
		{
			transform->AddPrimitive({Skew2D(args)});
		}

		if (bytes_read > 0)
		{
			// Translations add in local space. Keep all components together
			// before the next rotation or scale, and defer each unit to layout.
			for (size_t axis = 0; axis < 3; ++axis)
			{
				auto& terms = translations[axis];
				for (size_t k = 1; k < terms.size(); ++k)
				{
					if (axis == 0) transform->AddPrimitive({TranslateX(&terms[k])});
					if (axis == 1) transform->AddPrimitive({TranslateY(&terms[k])});
					if (axis == 2) transform->AddPrimitive({TranslateZ(&terms[k])});
				}
				terms.clear();
			}
			next += bytes_read;
		}
		else
		{
			return false;
		}
	}

	property.value = Variant(std::move(transform));
	property.unit = Unit::TRANSFORM;

	return true;
}

bool PropertyParserTransform::Scan(int& out_bytes_read, const char* str, const char* keyword, const PropertyParser** parsers, NumericValue* args,
	int nargs, Array<Vector<NumericValue>, 3>* translations) const
{
	out_bytes_read = 0;
	const char* start = str;
	auto skip = [&] { while (*str && StringUtilities::IsWhitespace(*str)) ++str; };
	skip();
	const size_t length_keyword = std::strlen(keyword);
	if (std::strncmp(str, keyword, length_keyword) != 0)
		return false;
	str += length_keyword;
	skip();
	if (*str++ != '(')
		return false;
	int first_axis = 0;
	if (translations)
	{
		for (auto& terms : *translations)
			terms.clear();
		if (std::strcmp(keyword, "translateY") == 0) first_axis = 1;
		if (std::strcmp(keyword, "translateZ") == 0) first_axis = 2;
	}
	for (int i = 0; i < nargs; ++i)
	{
		skip();
		const char* begin = str;
		int depth = 0;
		while (*str && (depth || (*str != ',' && *str != ')')))
		{
			if (*str == '(') ++depth;
			else if (*str == ')') --depth;
			++str;
		}
		if (str == begin || depth || *str != (i == nargs - 1 ? ')' : ','))
			return false;
		const String arg = StringUtilities::StripWhitespace(String(begin, str));
		++str;
		Property prop;
		if (arg.compare(0, 5, "calc(") == 0)
		{
			if (parsers[i] == &number || parsers[i] == &angle)
			{
				const bool angular = parsers[i] == &angle;
				args[i].unit = angular ? Unit::RAD : Unit::NUMBER;
				if (!ParseCalculatedValue(arg, angular ? CalcDimension::Angle : CalcDimension::Number, args[i].number))
					return false;
			}
			else
			{
				Vector<NumericValue> single;
				auto& terms = translations ? (*translations)[first_axis + i] : single;
				if (!ParseCalculatedTerms(arg, parsers[i] == &length_pct, terms) || (!translations && terms.size() != 1))
					return false;
				args[i] = terms.front();
			}
		}
		else
		{
			if (arg.find_first_of("() \t\r\n") != String::npos || !parsers[i]->ParseValue(prop, arg, {}))
				return false;
			args[i] = prop.GetNumericValue();
			if (!std::isfinite(args[i].number))
				return false;
		}
	}
	skip();
	out_bytes_read = int(str - start);
	return true;
}

} // namespace Rml
