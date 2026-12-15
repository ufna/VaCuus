#include "FontFaceHandleDefault.h"
#include "../../../Include/RmlUi/Core/Math.h" // VaCuus patch #15 (VENDORED_TAG.txt)
#include "../../../Include/RmlUi/Core/Profiling.h"
#include "../../../Include/RmlUi/Core/RenderManager.h"
#include "../../../Include/RmlUi/Core/StringUtilities.h"
#include "../../../Include/RmlUi/Core/StyleTypes.h"
#include "../TextureLayout.h"
#include "FontFaceLayer.h"
#include "FontProvider.h"
#include "FreeTypeInterface.h"
#include <algorithm>
#include <numeric>

namespace Rml {

static constexpr char32_t KerningCache_AsciiSubsetBegin = 32;
static constexpr char32_t KerningCache_AsciiSubsetLast = 126;

// VaCuus patch #15 (VENDORED_TAG.txt): the pen runs in fractional pixels, the interface still answers in whole ones.
// Up, so a box sized to the string never clips its last glyph; less a hair, so float noise on a sum that is whole
// in design units does not grow the box by a pixel and wrap it.
static int StringWidthToPixels(float width)
{
	return Math::Max(Math::RoundUpToInteger(width - 0.001f), 0);
}

FontFaceHandleDefault::FontFaceHandleDefault()
{
	base_layer = nullptr;
	metrics = {};
	ft_face = 0;
}

FontFaceHandleDefault::~FontFaceHandleDefault()
{
	glyphs.clear();
	layers.clear();
}

bool FontFaceHandleDefault::Initialize(FontFaceHandleFreetype face, int font_size, bool load_default_glyphs)
{
	ft_face = face;

	RMLUI_ASSERTMSG(layer_configurations.empty(), "Initialize must only be called once.");

	if (!FreeType::InitialiseFaceHandle(ft_face, font_size, glyphs, metrics, load_default_glyphs))
		return false;

	has_kerning = FreeType::HasKerning(ft_face);
	FillKerningPairCache();

	// Generate the default layer and layer configuration.
	base_layer = GetOrCreateLayer(nullptr);
	layer_configurations.push_back(LayerConfiguration{base_layer});

	return true;
}

const FontMetrics& FontFaceHandleDefault::GetFontMetrics() const
{
	return metrics;
}

const FontGlyphMap& FontFaceHandleDefault::GetGlyphs(bool msdf) const
{
	return msdf ? msdf_glyphs : glyphs;
}

int FontFaceHandleDefault::GetStringWidth(StringView string, const TextShapingContext& text_shaping_context, Character prior_character)
{
	float width = 0.f; // VaCuus patch #15 follow-up (VENDORED_TAG.txt): GetStringWidth is GetStringWidthFrom from 0.
	return GetStringWidthFrom(string, text_shaping_context, prior_character, width);
}

int FontFaceHandleDefault::GetStringWidthFrom(StringView string, const TextShapingContext& text_shaping_context, Character prior_character,
	float& width)
{
	RMLUI_ZoneScoped;

	ShapedLine line;
	if (Shape(string, text_shaping_context, line))
	{
		width += line.advance;
		return StringWidthToPixels(width);
	}

	bool has_set_size = false;
	bool is_kerning_enabled = IsKerningEnabled(text_shaping_context);
	for (auto it_string = StringIteratorU8(string); it_string; ++it_string)
	{
		Character character = *it_string;

		const FontGlyph* glyph = GetOrAppendGlyph(character);
		if (!glyph)
			continue;

		// Adjust the cursor for the kerning between this character and the previous one.
		if (is_kerning_enabled)
			width += GetKerning(prior_character, character, has_set_size);

		// Adjust the cursor for this character's advance. VaCuus patch #15 (VENDORED_TAG.txt): the exact advance and
		// the exact spacing -- `(int)letter_spacing` dropped anything under a pixel, so 0.12em at 7.6 px was 0.
		width += glyph->advance_exact;
		width += text_shaping_context.letter_spacing;

		prior_character = character;
	}

	return StringWidthToPixels(width);
}

int FontFaceHandleDefault::GenerateLayerConfiguration(const FontEffectList& font_effects)
{
	if (font_effects.empty())
		return 0;

	// Check each existing configuration for a match with this arrangement of effects.
	int configuration_index = 1;
	for (; configuration_index < (int)layer_configurations.size(); ++configuration_index)
	{
		const LayerConfiguration& configuration = layer_configurations[configuration_index];

		// Check the size is correct. For a match, there should be one layer in the configuration
		// plus an extra for the base layer.
		if (configuration.size() != font_effects.size() + 1)
			continue;

		// Check through each layer, checking it was created by the same effect as the one we're
		// checking.
		size_t effect_index = 0;
		for (size_t i = 0; i < configuration.size(); ++i)
		{
			// Skip the base layer ...
			if (configuration[i]->GetFontEffect() == nullptr)
				continue;

			// If the ith layer's effect doesn't match the equivalent effect, then this
			// configuration can't match.
			if (configuration[i]->GetFontEffect() != font_effects[effect_index].get())
				break;

			// Check the next one ...
			++effect_index;
		}

		if (effect_index == font_effects.size())
			return configuration_index;
	}

	// No match, so we have to generate a new layer configuration.
	layer_configurations.push_back(LayerConfiguration());
	LayerConfiguration& layer_configuration = layer_configurations.back();

	bool added_base_layer = false;

	for (size_t i = 0; i < font_effects.size(); ++i)
	{
		if (!added_base_layer && font_effects[i]->GetLayer() == FontEffect::Layer::Front)
		{
			layer_configuration.push_back(base_layer);
			added_base_layer = true;
		}

		FontFaceLayer* new_layer = GetOrCreateLayer(font_effects[i]);
		layer_configuration.push_back(new_layer);
	}

	// Add the base layer now if we still haven't added it.
	if (!added_base_layer)
		layer_configuration.push_back(base_layer);

	return (int)(layer_configurations.size() - 1);
}

bool FontFaceHandleDefault::GenerateLayerTexture(Vector<byte>& texture_data, Vector2i& texture_dimensions, const FontEffect* font_effect,
	int texture_id, int handle_version, bool msdf) const
{
	if (handle_version != version)
	{
		RMLUI_ERRORMSG("While generating font layer texture: Handle version mismatch in texture vs font-face.");
		return false;
	}

	if (msdf)
		return msdf_layer && msdf_layer->GenerateTexture(texture_data, texture_dimensions, texture_id, msdf_glyphs);

	auto it = std::find_if(layers.begin(), layers.end(), [font_effect](const EffectLayerPair& pair) { return pair.font_effect == font_effect; });

	if (it == layers.end())
	{
		RMLUI_ERRORMSG("While generating font layer texture: Layer id not found.");
		return false;
	}

	return it->layer->GenerateTexture(texture_data, texture_dimensions, texture_id, glyphs);
}

int FontFaceHandleDefault::GenerateString(RenderManager& render_manager, TexturedMeshList& mesh_list, StringView string, const Vector2f position,
	const ColourbPremultiplied colour, const float opacity, const TextShapingContext& text_shaping_context, const int layer_configuration_index)
{
	RMLUI_ASSERT(layer_configuration_index >= 0);
	RMLUI_ASSERT(layer_configuration_index < (int)layer_configurations.size());

	int geometry_index = 0;
	float line_width = 0.f; // VaCuus patch #15 (VENDORED_TAG.txt)
	bool has_set_size = false;
	bool is_kerning_enabled = IsKerningEnabled(text_shaping_context);

	ShapedLine line;
	const bool shaped = Shape(string, text_shaping_context, line);
	UpdateLayersOnDirty();
	const bool use_msdf = msdf_layer && layer_configuration_index == 0 &&
		text_shaping_context.font_rendering == Style::FontRendering::Msdf && render_manager.SupportsMsdf();

	// Fetch the requested configuration and generate the geometry for each one.
	const LayerConfiguration& layer_configuration = layer_configurations[layer_configuration_index];

	// Each texture represents one geometry.
	const int num_geometries = std::accumulate(layer_configuration.begin(), layer_configuration.end(), 0,
		[](int sum, const FontFaceLayer* layer) { return sum + layer->GetNumTextures(); });

	const int msdf_count = use_msdf ? msdf_layer->GetNumTextures() : 0;
	mesh_list.resize(num_geometries + msdf_count);
	for (int n = 0; n < msdf_count; ++n)
		mesh_list[num_geometries + n].texture = msdf_layer->GetTexture(render_manager, n);

	for (size_t layer_index = 0; layer_index < layer_configuration.size(); ++layer_index)
	{
		FontFaceLayer* layer = layer_configuration[layer_index];

		ColourbPremultiplied layer_colour;
		if (layer == base_layer)
			layer_colour = colour;
		else
			layer_colour = layer->GetColour(opacity);

		const int num_textures = layer->GetNumTextures();
		if (num_textures == 0)
			continue;

		RMLUI_ASSERT(geometry_index + num_textures <= (int)mesh_list.size());

		line_width = 0.f; // VaCuus patch #15 (VENDORED_TAG.txt)
		Character prior_character = Character::Null;

		// Set the mesh and textures to the geometries.
		for (int tex_index = 0; tex_index < num_textures; ++tex_index)
			mesh_list[geometry_index + tex_index].texture = layer->GetTexture(render_manager, tex_index);

		mesh_list[geometry_index].mesh.indices.reserve(string.size() * 6);
		mesh_list[geometry_index].mesh.vertices.reserve(string.size() * 4);

		if (shaped)
		{
			for (const PositionedGlyph& item : line.glyphs)
			{
				if (msdf_count && msdf_glyphs.find(item.key) != msdf_glyphs.end())
				{
					msdf_layer->GenerateGeometry(&mesh_list[num_geometries], item.key, position + item.position, layer_colour);
					continue;
				}

				auto glyph = glyphs.find(item.key);
				if (glyph == glyphs.end())
					continue;
				const bool tinted = layer == base_layer && glyph->second.color_format == ColorFormat::RGBA8;
				const auto tint = tinted ? ColourbPremultiplied(layer_colour.alpha, layer_colour.alpha) : layer_colour;
				layer->GenerateGeometry(&mesh_list[geometry_index], item.key, position + item.position, tint);
			}
			geometry_index += num_textures;
			continue;
		}

		for (auto it_string = StringIteratorU8(string); it_string; ++it_string)
		{
			Character character = *it_string;

			const FontGlyph* glyph = GetOrAppendGlyph(character);
			if (!glyph)
				continue;

			// Adjust the cursor for the kerning between this character and the previous one.
			if (is_kerning_enabled)
				line_width += GetKerning(prior_character, character, has_set_size);

			ColourbPremultiplied glyph_color = layer_colour;
			// Use white vertex colors on RGB glyphs.
			if (layer == base_layer && glyph->color_format == ColorFormat::RGBA8)
				glyph_color = ColourbPremultiplied(layer_colour.alpha, layer_colour.alpha);

			layer->GenerateGeometry(&mesh_list[geometry_index], character, Vector2f(position.x + line_width, position.y), glyph_color);

			// VaCuus patch #15 (VENDORED_TAG.txt): see GetStringWidth.
			line_width += glyph->advance_exact;
			line_width += text_shaping_context.letter_spacing;
			prior_character = character;
		}

		geometry_index += num_textures;
	}

	return StringWidthToPixels(shaped ? line.advance : line_width);
}

bool FontFaceHandleDefault::UpdateLayersOnDirty()
{
	bool result = false;

	// If we are dirty, regenerate all the layers and increment the version
	if (is_layers_dirty && base_layer)
	{
		is_layers_dirty = false;
		++version;

		// Regenerate all the layers.
		// Note: The layer regeneration needs to happen in the order in which the layers were created,
		// otherwise we may end up cloning a layer which has not yet been regenerated. This means trouble!
		for (auto& pair : layers)
		{
			GenerateLayer(pair.layer.get());
		}

		if (!msdf_glyphs.empty())
		{
			if (!msdf_layer)
				msdf_layer = MakeUnique<FontFaceLayer>(nullptr, true);
			msdf_layer->Generate(this);
		}

		result = true;
	}

	return result;
}

int FontFaceHandleDefault::GetVersion() const
{
	return version;
}

bool FontFaceHandleDefault::AppendGlyph(Character character)
{
	bool result = FreeType::AppendGlyph(ft_face, metrics.size, character, glyphs);
	return result;
}

void FontFaceHandleDefault::FillKerningPairCache()
{
	if (!has_kerning)
		return;

	for (char32_t i = KerningCache_AsciiSubsetBegin; i <= KerningCache_AsciiSubsetLast; i++)
	{
		for (char32_t j = KerningCache_AsciiSubsetBegin; j <= KerningCache_AsciiSubsetLast; j++)
		{
			const bool first_iteration = (i == KerningCache_AsciiSubsetBegin && j == KerningCache_AsciiSubsetBegin);

			// Fetch the kerning from the font face. Submit zero font size on subsequent iterations for performance reasons.
			const float kerning = FreeType::GetKerning(ft_face, first_iteration ? metrics.size : 0, Character(i), Character(j));
			if (kerning != 0.f) // VaCuus patch #15 (VENDORED_TAG.txt)
			{
				kerning_pair_cache.emplace(AsciiPair((i << 8) | j), KerningValueType(kerning));
			}
		}
	}
}

float FontFaceHandleDefault::GetKerning(Character lhs, Character rhs, bool& has_set_size) const
{
	static_assert(' ' == 32, "Only ASCII/UTF8 character set supported.");

	// Check if we have no kerning, or if we have a control character.
	if (!has_kerning || char32_t(lhs) < ' ' || char32_t(rhs) < ' ')
		return 0.f;

	// See if the kerning pair has been cached.
	const bool lhs_in_cache = (char32_t(lhs) >= KerningCache_AsciiSubsetBegin && char32_t(lhs) <= KerningCache_AsciiSubsetLast);
	const bool rhs_in_cache = (char32_t(rhs) >= KerningCache_AsciiSubsetBegin && char32_t(rhs) <= KerningCache_AsciiSubsetLast);

	if (lhs_in_cache && rhs_in_cache)
	{
		const auto it = kerning_pair_cache.find(AsciiPair((int(lhs) << 8) | int(rhs)));

		if (it != kerning_pair_cache.end())
		{
			return it->second;
		}

		return 0.f;
	}

	// Fetch it from the font face instead. VaCuus patch #15 (VENDORED_TAG.txt): in fractional pixels.
	const float result = FreeType::GetKerning(ft_face, has_set_size ? 0 : metrics.size, lhs, rhs);

	// This is purely an optimization to avoid repeatedly setting the font size in FreeType, which can be a measurable performance hit.
	has_set_size = true;

	return result;
}

bool FontFaceHandleDefault::IsKerningEnabled(const TextShapingContext& text_shaping_context) const
{
	return text_shaping_context.font_kerning != Style::FontKerning::None;
}

const FontGlyph* FontFaceHandleDefault::GetOrAppendGlyph(Character& character, bool look_in_fallback_fonts)
{
	// Don't try to render control characters
	if ((char32_t)character < (char32_t)' ')
		return nullptr;

	auto it_glyph = glyphs.find(character);
	if (it_glyph == glyphs.end())
	{
		bool result = AppendGlyph(character);

		if (result)
		{
			it_glyph = glyphs.find(character);
			if (it_glyph == glyphs.end())
			{
				RMLUI_ERROR;
				return nullptr;
			}

			is_layers_dirty = true;
		}
		else if (look_in_fallback_fonts)
		{
			const int num_fallback_faces = FontProvider::CountFallbackFontFaces();
			for (int i = 0; i < num_fallback_faces; i++)
			{
				FontFaceHandleDefault* fallback_face = FontProvider::GetFallbackFontFace(i, metrics.size);
				if (!fallback_face || fallback_face == this)
					continue;

				const FontGlyph* glyph = fallback_face->GetOrAppendGlyph(character, false);
				if (glyph)
				{
					// Insert the new glyph into our own set of glyphs
					auto pair = glyphs.emplace(character, glyph->WeakCopy());
					it_glyph = pair.first;
					if (pair.second)
						is_layers_dirty = true;
					break;
				}
			}

			// If we still have not found a glyph, use the replacement character.
			if (it_glyph == glyphs.end())
			{
				// VaCuus patch #5 (VENDORED_TAG.txt): upstream substitutes silently, so a page
				// rendered entirely in U+FFFD is indistinguishable from a correct one in the log.
				FontProvider::NoteReplacementGlyph(character);

				character = Character::Replacement;
				it_glyph = glyphs.find(character);
				if (it_glyph == glyphs.end())
					return nullptr;
			}
		}
		else
		{
			return nullptr;
		}
	}

	const FontGlyph* glyph = &it_glyph->second;
	return glyph;
}

FontFaceLayer* FontFaceHandleDefault::GetOrCreateLayer(const SharedPtr<const FontEffect>& font_effect)
{
	// Search for the font effect layer first, it may have been instanced before as part of a different configuration.
	const FontEffect* font_effect_ptr = font_effect.get();
	auto it =
		std::find_if(layers.begin(), layers.end(), [font_effect_ptr](const EffectLayerPair& pair) { return pair.font_effect == font_effect_ptr; });

	if (it != layers.end())
		return it->layer.get();

	// No existing effect matches, generate a new layer for the effect.
	layers.push_back(EffectLayerPair{font_effect_ptr, nullptr});
	auto& layer = layers.back().layer;

	layer = MakeUnique<FontFaceLayer>(font_effect);
	GenerateLayer(layer.get());

	return layer.get();
}

bool FontFaceHandleDefault::GenerateLayer(FontFaceLayer* layer)
{
	RMLUI_ASSERT(layer);
	const FontEffect* font_effect = layer->GetFontEffect();
	bool result = false;

	if (!font_effect)
	{
		result = layer->Generate(this);
	}
	else
	{
		// Determine which, if any, layer the new layer should copy its geometry and textures from.
		FontFaceLayer* clone = nullptr;
		bool clone_glyph_origins = true;
		String generation_key;
		size_t fingerprint = font_effect->GetFingerprint();

		if (!font_effect->HasUniqueTexture())
		{
			clone = base_layer;
			clone_glyph_origins = false;
		}
		else
		{
			auto cache_iterator = layer_cache.find(fingerprint);
			if (cache_iterator != layer_cache.end() && cache_iterator->second != layer)
				clone = cache_iterator->second;
		}

		// Create a new layer.
		result = layer->Generate(this, clone, clone_glyph_origins);

		// Cache the layer in the layer cache if it generated its own textures (ie, didn't clone).
		if (!clone)
			layer_cache[fingerprint] = layer;
	}

	return result;
}

// VaCuus patch #15 follow-up (VENDORED_TAG.txt): WeakCopy copies FontGlyph member by member, so a member added without a
// line there is silently dropped from every fallback-face glyph -- the loss VaCuus.Font.Subpixel.FallbackAdvance exists for.
// A brace list longer than the member count is ill-formed, so this stops compiling when FontGlyph gains a member: carry
// the member in WeakCopy, then update the count. Here and not in FontGlyph.h, so the check costs no includer anything.
namespace FontGlyphMemberCount {
	struct AnyMember {
		template <typename T>
		operator T() const;
	};
	template <typename G>
	concept TakesSeven = requires { G{AnyMember{}, AnyMember{}, AnyMember{}, AnyMember{}, AnyMember{}, AnyMember{}, AnyMember{}}; };
	template <typename G>
	concept TakesEight = requires { G{AnyMember{}, AnyMember{}, AnyMember{}, AnyMember{}, AnyMember{}, AnyMember{}, AnyMember{}, AnyMember{}}; };
	static_assert(TakesSeven<FontGlyph> && !TakesEight<FontGlyph>, "FontGlyph's member count changed: carry the member in WeakCopy, then update this.");
} // namespace FontGlyphMemberCount

} // namespace Rml
