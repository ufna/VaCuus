// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#if defined(VACUUS_TEXT_MSDF) && VACUUS_TEXT_MSDF

#include "FontTypes.h"
#include <ft2build.h>
#include FT_FREETYPE_H

// Keep the generator local to VaCuusRml in monolithic builds with Slate's own copy.
#define MSDFGEN_PARENT_NAMESPACE VaCuusDistanceFields
#include "ThirdParty/msdfgen/msdfgen.cpp"
#undef MSDFGEN_PARENT_NAMESPACE

namespace Rml {

bool MakeDistanceGlyph(FontFaceHandleFreetype InFace, unsigned Index, FontGlyph& Output)
{
	namespace Field = VaCuusDistanceFields::msdfgen;
	const auto Face = reinterpret_cast<FT_Face>(InFace);
	if (!Face->units_per_EM || FT_Load_Glyph(Face, Index, FT_LOAD_NO_SCALE | FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP | FT_LOAD_IGNORE_TRANSFORM) ||
		Face->glyph->format != FT_GLYPH_FORMAT_OUTLINE || !Face->glyph->outline.n_points)
		return false;

	Field::Shape Shape;
	if (Field::readFreetypeOutline(Shape, &Face->glyph->outline, double(MsdfPixelsPerEm) / Face->units_per_EM) ||
		Shape.contours.empty() || !Shape.validate())
		return false;
	Shape.normalize();
	Shape.inverseYAxis = true;
	const auto Bounds = Shape.getBounds();
	// One texel beyond either half of the distance interval keeps neighbouring glyphs
	// out of bilinear samples. Oversized outlines retain the ordinary FreeType path.
	const double Left = std::floor(Bounds.l) - 3;
	const double Bottom = std::floor(Bounds.b) - 3;
	const double Right = std::ceil(Bounds.r) + 3;
	const double Top = std::ceil(Bounds.t) + 3;
	if (!(Left >= -256 && Bottom >= -256 && Right <= 256 && Top <= 256 && Right > Left && Top > Bottom))
		return false;

	// CFF outlines can wind in the opposite direction. Outside ink must always
	// be negative, including where two contours overlap.
	if (Field::SimpleTrueShapeDistanceFinder::oneShotDistance(Shape, Field::Point2(Left, Bottom)) > 0)
		for (auto& Contour : Shape.contours)
			Contour.reverse();
	Field::edgeColoringInkTrap(Shape, 3.0);
	const int Width = int(Right - Left);
	const int Height = int(Top - Bottom);
	Vector<float> Pixels(Width * Height * 3);
	Field::BitmapRef<float, 3> Bitmap(Pixels.data(), Width, Height);
	Field::generateMSDF(Bitmap, Shape, Field::Range(4.0), Field::Vector2(1., 1.), Field::Vector2(-Left, -Bottom));

	Output.bearing = Vector2i(int(Left), int(Top));
	Output.bitmap_dimensions = Vector2i(Width, Height);
	Output.color_format = ColorFormat::RGBA8;
	Output.bitmap_owned_data.reset(new byte[Width * Height * 4]);
	Output.bitmap_data = Output.bitmap_owned_data.get();
	for (int i = 0; i < Width * Height; ++i)
	{
		for (int Channel = 0; Channel < 3; ++Channel)
			Output.bitmap_owned_data[4 * i + Channel] = Field::pixelFloatToByte(Pixels[3 * i + Channel]);
		Output.bitmap_owned_data[4 * i + 3] = 255;
	}
	return true;
}

} // namespace Rml

#endif
