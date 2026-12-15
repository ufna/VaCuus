// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
// VaCuus patch #29. One visual sequence drives both the width and all effect layers.
#include "FontFaceHandleDefault.h"
#include "../TextShaping.h"

#if defined(VACUUS_TEXT_SHAPING) && VACUUS_TEXT_SHAPING

#include "FontProvider.h"
#include "FreeTypeInterface.h"
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MULTIPLE_MASTERS_H
#include <hb.h>
#include <hb-ot.h>
#include <unicode/ubidi.h>
#include <unicode/ustring.h>
#include <unicode/utf16.h>

namespace Rml {

#if defined(VACUUS_TEXT_MSDF) && VACUUS_TEXT_MSDF
bool MakeDistanceGlyph(FontFaceHandleFreetype face, unsigned index, FontGlyph& output);
#endif

namespace {
struct Run {
	FT_Face face;
	hb_script_t script;
	int32_t begin;
	int32_t end;
};

bool IsNeutral(hb_script_t script)
{
	return script == HB_SCRIPT_COMMON || script == HB_SCRIPT_INHERITED || script == HB_SCRIPT_UNKNOWN;
}

} // namespace

// Both face ownership and caches stay on the thread that owns RmlUi. The same FT_Face
// serves several sizes, so the shaping font uses immutable design-unit metrics.
class FontShaper {
public:
	~FontShaper()
	{
		for (auto& pair : faces)
			hb_font_destroy(pair.second.font);
		hb_buffer_destroy(buffer);
	}

	struct Glyph {
		Character key = Character::Null;
		bool tried_msdf = false;
	};
	struct Face {
		hb_font_t* font = nullptr;
		UnorderedMap<uint32_t, Glyph> keys;
	};

	Face& GetFace(FT_Face ft)
	{
		Face& face = faces[ft];
		if (!face.font)
		{
			// RmlUi uses FT_New_Memory_Face. The backing store lives until the face is
			// retired. Use the collection index only, the high bits name an instance.
			hb_blob_t* blob = hb_blob_create(reinterpret_cast<const char*>(ft->stream->base), unsigned(ft->stream->size),
				HB_MEMORY_MODE_READONLY, nullptr, nullptr);
			hb_face_t* hb_face = hb_face_create(blob, unsigned(ft->face_index) & 0xffffu);
			face.font = hb_font_create(hb_face);
			hb_ot_font_set_funcs(face.font);
			hb_face_destroy(hb_face);
			hb_blob_destroy(blob);

			if (FT_HAS_MULTIPLE_MASTERS(ft))
			{
				FT_MM_Var* axes = nullptr;
				if (FT_Get_MM_Var(ft, &axes) == 0)
				{
					Vector<FT_Fixed> coords(axes->num_axis);
					if (FT_Get_Var_Design_Coordinates(ft, axes->num_axis, coords.data()) == 0)
					{
						Vector<float> design;
						for (FT_Fixed value : coords)
							design.push_back(float(value) / 65536.f);
						hb_font_set_var_coords_design(face.font, design.data(), unsigned(design.size()));
					}
					FT_Done_MM_Var(ft->glyph->library, axes);
				}
			}
		}
		return face;
	}

	hb_buffer_t* buffer = hb_buffer_create();
	UnorderedMap<FT_Face, Face> faces;
	uint32_t next_key = 0x110000;
};

bool FontFaceHandleDefault::Shape(StringView text, const TextShapingContext& context, ShapedLine& line)
{
	if (text.empty() || text.size() >= INT32_MAX ||
		(context.font_rendering == Style::FontRendering::Auto && context.text_direction != Style::Direction::Rtl && !NeedsShaping(text)))
		return false;

	// ICU offsets and HarfBuzz cluster ids must refer to the same units even for a
	// supplementary character before a right-to-left run.
	UErrorCode error = U_ZERO_ERROR;
	Vector<UChar> utf16(text.size() + 1);
	int32_t length = 0;
	u_strFromUTF8(utf16.data(), int32_t(utf16.size()), &length, text.begin(), int32_t(text.size()), &error);
	if (U_FAILURE(error))
		return false;
	std::unique_ptr<UBiDi, decltype(&ubidi_close)> bidi(ubidi_openSized(length, 0, &error), ubidi_close);
	if (!bidi || U_FAILURE(error))
		return false;
	const UBiDiLevel base = context.text_direction == Style::Direction::Rtl ? 1 :
		(context.text_direction == Style::Direction::Ltr ? 0 : UBIDI_DEFAULT_LTR);
	ubidi_setPara(bidi.get(), utf16.data(), length, base, nullptr, &error);
	const int32_t count = ubidi_countRuns(bidi.get(), &error);
	if (U_FAILURE(error))
		return false;

	if (!shaper)
		shaper = MakeShared<FontShaper>();
	auto resolve = [this](UChar32 cp) {
		const FT_Face primary = reinterpret_cast<FT_Face>(ft_face);
		if (FT_Get_Char_Index(primary, cp))
			return primary;
		for (int n = 0; n < FontProvider::CountFallbackFontFaces(); ++n)
		{
			auto* other = FontProvider::GetFallbackFontFace(n, metrics.size);
			if (!other || other == this)
				continue;
			auto face = reinterpret_cast<FT_Face>(other->ft_face);
			if (FT_Get_Char_Index(face, cp))
				return face;
		}
		return primary;
	};

	Vector<Run> runs;
	for (int32_t dir_run = 0; dir_run < count; ++dir_run)
	{
		int32_t begin = 0, size = 0;
		const bool rtl = ubidi_getVisualRun(bidi.get(), dir_run, &begin, &size) == UBIDI_RTL;
		const int32_t end = begin + size;
		runs.clear();
		for (int32_t cursor = begin; cursor < end;)
		{
			const int32_t start = cursor;
			UChar32 cp;
			U16_NEXT(utf16.data(), cursor, end, cp);
			const hb_script_t script = hb_unicode_script(hb_unicode_funcs_get_default(), cp);
			// ZWJ/ZWNJ and variation selectors modify the previous character even
			// when there is no corresponding glyph in that font's charmap.
			const bool modifier = cp == 0x200c || cp == 0x200d || (cp >= 0xfe00 && cp <= 0xfe0f) ||
				(cp >= 0xe0100 && cp <= 0xe01ef);
			FT_Face face = modifier && !runs.empty() ? runs.back().face : resolve(cp);
			if (!face->stream || !face->stream->base || face->stream->size > UINT32_MAX)
				return false;
			if (runs.empty() || runs.back().face != face ||
				(!IsNeutral(script) && !IsNeutral(runs.back().script) && script != runs.back().script))
				runs.push_back({face, script, start, cursor});
			else
			{
				if (IsNeutral(runs.back().script))
					runs.back().script = script;
				runs.back().end = cursor;
			}
		}

		// ICU returns directional runs in visual order. Within each one HarfBuzz
		// reorders glyphs, while we reverse the order of the font/script spans.
		for (size_t r = 0; r < runs.size(); ++r)
		{
			const Run& run = runs[rtl ? runs.size() - 1 - r : r];
			auto& face = shaper->GetFace(run.face);
			const float scale = float(metrics.size) / float(hb_face_get_upem(hb_font_get_face(face.font)));
			hb_buffer_t* buffer = shaper->buffer;
			hb_buffer_reset(buffer);
			hb_buffer_set_direction(buffer, rtl ? HB_DIRECTION_RTL : HB_DIRECTION_LTR);
			hb_buffer_set_script(buffer, run.script);
			hb_buffer_set_flags(buffer, HB_BUFFER_FLAG_REMOVE_DEFAULT_IGNORABLES);
			if (!context.language.empty())
				hb_buffer_set_language(buffer, hb_language_from_string(context.language.c_str(), -1));
			hb_buffer_set_content_type(buffer, HB_BUFFER_CONTENT_TYPE_UNICODE);
			for (int32_t cursor = run.begin; cursor < run.end;)
			{
				const int32_t index = cursor;
				UChar32 cp;
				U16_NEXT(utf16.data(), cursor, run.end, cp);
				hb_buffer_add(buffer, cp, unsigned(index));
			}
			const hb_feature_t disable_kern{HB_TAG('k','e','r','n'), 0, 0, UINT32_MAX};
			hb_shape(face.font, buffer, &disable_kern, IsKerningEnabled(context) ? 0u : 1u);
			unsigned n = 0;
			const auto* info = hb_buffer_get_glyph_infos(buffer, &n);
			const auto* offsets = hb_buffer_get_glyph_positions(buffer, nullptr);
			for (unsigned g = 0; g < n; ++g)
			{
				const unsigned id = info[g].codepoint;
				auto& cached = face.keys[id];
				const auto font = reinterpret_cast<FontFaceHandleFreetype>(run.face);
				if (cached.key == Character::Null && id && shaper->next_key < INT32_MAX)
				{
					const Character key = Character(shaper->next_key++);
					if (FreeType::AppendGlyphIndex(font, metrics.size, id, key, glyphs))
					{
						cached.key = key;
						is_layers_dirty = true;
					}
				}
				if (cached.key == Character::Null)
				{
					int32_t index = int32_t(info[g].cluster);
					UChar32 missing;
					U16_NEXT(utf16.data(), index, length, missing);
					if (missing < 32)
						continue;
					FontProvider::NoteReplacementGlyph(Character(missing));
					line.glyphs.push_back({Character::Replacement, {line.advance, 0.f}});
					line.advance += glyphs.at(Character::Replacement).advance_exact;
				}
				else
				{
#if defined(VACUUS_TEXT_MSDF) && VACUUS_TEXT_MSDF
					if (context.font_rendering == Style::FontRendering::Msdf && !cached.tried_msdf)
					{
						cached.tried_msdf = true;
						FontGlyph field;
						if (FT_IS_SCALABLE(run.face) && glyphs.at(cached.key).color_format != ColorFormat::RGBA8 && MakeDistanceGlyph(font, id, field))
						{
							msdf_glyphs.emplace(cached.key, std::move(field));
							is_layers_dirty = true;
						}
					}
#endif
					line.glyphs.push_back({cached.key, {line.advance + float(offsets[g].x_offset) * scale, -float(offsets[g].y_offset) * scale}});
					// Bitmap strikes have their own scaled advances (see patch #15).
					line.advance += FT_IS_SCALABLE(run.face) ? float(offsets[g].x_advance) * scale : glyphs.at(cached.key).advance_exact;
				}
				if (g + 1 == n || info[g].cluster != info[g + 1].cluster)
					line.advance += context.letter_spacing;
			}
		}
	}
	return true;
}

} // namespace Rml

#else

bool Rml::FontFaceHandleDefault::Shape(StringView, const TextShapingContext&, ShapedLine&)
{
	return false;
}

#endif
