// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
#include "materials.h"
#include "material_shaders.h"
#include <RmlUi/Core.h>
#include <RmlUi/Core/Dictionary.h>
#include <RmlUi_Include_GL3.h>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <string_view>

namespace
{
json_object* Get(json_object* object, const char* key)
{
    return json_object_is_type(object, json_type_object) ? json_object_object_get(object, key) : nullptr;
}

std::string Text(json_object* object, const char* key)
{
    auto* value = Get(object, key);
    if (!json_object_is_type(value, json_type_string)) return {};
    return {json_object_get_string(value), size_t(json_object_get_string_len(value))};
}

bool Color(std::string_view hex, std::array<float, 4>& out)
{
    if ((hex.size() != 7 && hex.size() != 9) || hex[0] != '#') return false;
    auto parsed = out;
    for (size_t i = 1; i < hex.size(); i += 2)
    {
        unsigned n = 0;
        auto pair = std::from_chars(hex.data() + i, hex.data() + i + 2, n, 16);
        if (pair.ec != std::errc{} || pair.ptr != hex.data() + i + 2) return false;
        parsed[i / 2] = n / 255.f;
    }
    out = parsed;
    return true;
}

bool Finite(json_object* value)
{
    return (json_object_is_type(value, json_type_double) || json_object_is_type(value, json_type_int)) &&
           std::abs(json_object_get_double(value)) <= std::numeric_limits<float>::max();
}

std::array<float, 4> Tint(const float* v)
{
    // MID vectors are in linear space. GL3 composites display-referred colours.
    auto encode = [](float x)
    {
        x = std::clamp(x, 0.f, 1.f);
        return x <= 0.0031308f ? 12.92f * x : 1.055f * std::pow(x, 1.f / 2.4f) - 0.055f;
    };
    return {encode(v[0]), encode(v[1]), encode(v[2]), std::clamp(v[3], 0.f, 1.f)};
}

GLuint BuildProgram()
{
    const GLuint result = glCreateProgram();
    const auto attach = [&](GLenum type, const char* src)
    {
        GLuint shader = glCreateShader(type);
        glShaderSource(shader, 1, &src, nullptr);
        glCompileShader(shader);
        GLint ok = 0;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (ok)
            glAttachShader(result, shader);
        else
        {
            char log[1024]{};
            glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
            Rml::Log::Message(Rml::Log::LT_ERROR, "Material stand-in shader: %s", log);
        }
        glDeleteShader(shader);
        return ok != 0;
    };
    if (attach(GL_VERTEX_SHADER, MaterialShaders::Vertex) && attach(GL_FRAGMENT_SHADER, MaterialShaders::Pixel))
    {
        glLinkProgram(result);
        GLint ok = 0;
        glGetProgramiv(result, GL_LINK_STATUS, &ok);
        if (ok) return result;
        char log[1024]{};
        glGetProgramInfoLog(result, sizeof(log), nullptr, log);
        Rml::Log::Message(Rml::Log::LT_ERROR, "Material stand-in link: %s", log);
    }
    glDeleteProgram(result);
    return 0;
}
} // namespace

PreviewMaterials::~PreviewMaterials()
{
    if (triangle) glDeleteVertexArrays(1, &triangle);
    if (program) glDeleteProgram(program);
}

void PreviewMaterials::BeginCatalog(json_object* output)
{
    report = output;
}

void PreviewMaterials::EndCatalog()
{
    shaders.clear();
    filters.clear();
    materials.clear();
    catalog.reset();
    report = nullptr;
}

void PreviewMaterials::LoadCatalog()
{
    if (!catalog)
    {
        // Go through the document VFS for root confinement and watch dependencies.
        auto* files = Rml::GetFileInterface();
        if (auto file = files->Open("materials.json"))
        {
            const size_t size = files->Length(file);
            std::string data(size <= 4 * 1024 * 1024 ? size : 0, '\0');
            bool read = !data.empty() && files->Read(data.data(), size, file) == size;
            files->Close(file);
            if (read)
            {
                std::unique_ptr<json_tokener, decltype(&json_tokener_free)> parser(json_tokener_new(),
                                                                                   json_tokener_free);
                json_tokener_set_flags(parser.get(), JSON_TOKENER_STRICT);
                catalog.reset(json_tokener_parse_ex(parser.get(), data.c_str(), int(size)));
            }
            auto* version = Get(catalog.get(), "version");
            if (!json_object_is_type(version, json_type_int) || json_object_get_int(version) != 1 ||
                !json_object_is_type(Get(catalog.get(), "materials"), json_type_object))
            {
                catalog.reset();
                Rml::Log::Message(
                    Rml::Log::LT_WARNING,
                    "Invalid materials.json. Expected a version 1 catalog with a materials object (4 MiB limit).");
            }
        }
        if (!catalog) catalog.reset(json_tokener_parse(R"({"version":1,"materials":{}})"));
    }
}

const char* PreviewMaterials::Catalog()
{
    LoadCatalog();
    return json_object_to_json_string_ext(catalog.get(), JSON_C_TO_STRING_PLAIN);
}

json_object* PreviewMaterials::Schema(const std::string& key)
{
    LoadCatalog();
    auto* entry = key.find('\0') == key.npos ? Get(Get(catalog.get(), "materials"), key.c_str()) : nullptr;
    if (json_object_is_type(entry, json_type_object)) return entry;
    Rml::Log::Message(Rml::Log::LT_WARNING,
                      "Unknown material '%s'. Check the key or export it with vacuus materials to materials.json in "
                      "the Preview root.",
                      key.c_str());
    return nullptr;
}

PreviewMaterials::Material& PreviewMaterials::Resolve(const std::string& key)
{
    auto [it, inserted] = materials.try_emplace(key);
    Material& material = it->second;
    if (!inserted) return material;

    if (key == "glass-panel")
        material.effect = "glass";
    else if (auto* schema = Schema(key))
    {
        material.schema = schema;
        material.fixed = json_object_get_boolean(Get(schema, "static"));
        auto* profile = Get(schema, "preview");
        const auto effect = Text(profile, "effect");
        if (!effect.empty())
        {
            if (MaterialShaders::Mode(effect) > 0)
                material.effect = effect;
            else
                Rml::Log::Message(Rml::Log::LT_WARNING,
                                  "materials.json: unknown preview effect '%s' for '%s'. Using gradient.",
                                  effect.c_str(), key.c_str());
        }
        const auto color = Text(profile, "color");
        if (!color.empty() && !Color(color, material.tint))
            Rml::Log::Message(Rml::Log::LT_WARNING, "materials.json: expected #RRGGBB or #RRGGBBAA for '%s'.",
                              key.c_str());
    }
    else
        material.effect = "missing";

    auto* scope = Get(report, "materialPreview");
    if (!scope)
    {
        scope = json_object_new_object();
        json_object_object_add(report, "materialPreview", scope);
        json_object_object_add(scope, "requiresUnreal", json_object_new_boolean(true));
        json_object_object_add(scope, "materials", json_object_new_object());
    }
    material.details = json_object_new_object();
    material.values = json_object_new_object();
    json_object_object_add(Get(scope, "materials"), key.c_str(), material.details);
    json_object_object_add(material.details, "effect", json_object_new_string(material.effect.c_str()));
    json_object_object_add(material.details, "parameters", material.values);
    auto* params = Get(material.schema, "parameters");
    if (json_object_is_type(params, json_type_object))
    {
        json_object_object_foreach(params, name, param)
        {
            auto* value = Get(param, "default");
            if (!value) continue;
            const auto type = Text(param, "type");
            bool scalar = type == "scalar" && Finite(value);
            bool vector =
                type == "vector" && json_object_is_type(value, json_type_array) && json_object_array_length(value) == 4;
            float channels[4]{};
            for (int i = 0; vector && i < 4; i++)
            {
                auto* item = json_object_array_get_idx(value, i);
                vector = Finite(item);
                if (vector) channels[i] = float(json_object_get_double(item));
            }
            if (!scalar && !vector)
            {
                Rml::Log::Message(Rml::Log::LT_WARNING, "materials.json: invalid default for %s.%s.", key.c_str(),
                                  name);
                continue;
            }
            json_object_object_add(material.values, name, json_object_get(value));
            if (scalar && std::string_view(name) == "Power") material.power = float(json_object_get_double(value));
            if (vector && std::string_view(name) == "Tint") material.tint = Tint(channels);
        }
    }
    return material;
}

bool PreviewMaterials::Set(const std::string& key, const std::string& parameter, const float* values, int count)
{
    if (key.empty() || parameter.empty() || key.find('\0') != key.npos || parameter.find('\0') != parameter.npos)
        return false;
    // Rejected writes must not allocate a new state object per arbitrary script key.
    if (key == "glass-panel" || (!materials.count(key) && !Schema(key))) return false;
    Material& material = Resolve(key);
    auto* param = Get(Get(material.schema, "parameters"), parameter.c_str());
    if (material.fixed || Text(param, "type") != (count == 1 ? "scalar" : "vector")) return false;
    if (count == 1)
    {
        json_object_object_add(material.values, parameter.c_str(), json_object_new_double(*values));
        if (parameter == "Power") material.power = *values;
    }
    else
    {
        auto* vector = json_object_new_array();
        for (int i = 0; i < 4; i++)
            json_object_array_add(vector, json_object_new_double(values[i]));
        json_object_object_add(material.values, parameter.c_str(), vector);
        if (parameter == "Tint") material.tint = Tint(values);
    }
    return true;
}

Rml::CompiledShaderHandle PreviewMaterials::CompileShader(const Rml::String& name, const Rml::Dictionary& params)
{
    if (name != "shader") return RenderInterface_GL3::CompileShader(name, params);
    auto& material = Resolve(Rml::Get(params, "value", Rml::String()));
    auto draw = std::make_unique<Draw>();
    draw->material = &material;
    if (params.find("paint_offset") != params.end())
    {
        draw->offset = Rml::Get(params, "paint_offset", Rml::Vector2f());
        draw->size = Rml::Get(params, "dimensions", Rml::Vector2f());
    }
    const auto handle = reinterpret_cast<Rml::CompiledShaderHandle>(draw.get());
    shaders.emplace(handle, std::move(draw));
    return handle;
}

bool PreviewMaterials::Bind(const Material& material, bool layer)
{
    if (!program) program = BuildProgram();
    if (!program) return false;
    // Invalidate GL3's cache so the next normal draw binds its own shader.
    ResetProgram();
    glUseProgram(program);
    glUniform1i(glGetUniformLocation(program, "layer"), layer);
    glUniform4fv(glGetUniformLocation(program, "tint"), 1, material.tint.data());
    glUniform1f(glGetUniformLocation(program, "power"), material.power);
    glUniform1i(glGetUniformLocation(program, "effect"), MaterialShaders::Mode(material.effect));
    glUniform1f(glGetUniformLocation(program, "time"),
                material.fixed ? 0.f : float(Rml::GetSystemInterface()->GetElapsedTime()));
    return true;
}

void PreviewMaterials::ModulateLayer(const Material& material)
{
    if (!Bind(material, true)) return;
    GLint bounds[4]{};
    glGetIntegerv(glIsEnabled(GL_SCISSOR_TEST) ? GL_SCISSOR_BOX : GL_VIEWPORT, bounds);
    if (bounds[2] <= 0 || bounds[3] <= 0) return;
    glUniform4f(glGetUniformLocation(program, "box"), bounds[0], bounds[1], bounds[2], bounds[3]);
    // The sample's Prism multiplies input RGB and preserves coverage. Use the
    // fixed-function blend stage to read the layer without a texture feedback loop.
    if (!triangle) glGenVertexArrays(1, &triangle);
    glBindVertexArray(triangle);
    glBlendFuncSeparate(GL_DST_COLOR, GL_ZERO, GL_ZERO, GL_ONE);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glBindVertexArray(0);
}

void PreviewMaterials::RenderShader(Rml::CompiledShaderHandle shader, Rml::CompiledGeometryHandle geometry,
                                    Rml::Vector2f translation, Rml::TextureHandle texture)
{
    auto it = shaders.find(shader);
    if (it == shaders.end()) return RenderInterface_GL3::RenderShader(shader, geometry, translation, texture);
    const auto& draw = *it->second;
    if (!Bind(*draw.material, false)) return;
    glUniformMatrix4fv(glGetUniformLocation(program, "transform"), 1, GL_FALSE, GetTransform().data());
    glUniform2f(glGetUniformLocation(program, "translation"), translation.x, translation.y);
    glUniform4f(glGetUniformLocation(program, "box"), draw.offset.x, draw.offset.y, draw.size.x, draw.size.y);
    // The GL3 postprocess sentinel draws the existing VAO with the bound program.
    RenderInterface_GL3::RenderGeometry(geometry, translation, TexturePostprocess);
}

void PreviewMaterials::ReleaseShader(Rml::CompiledShaderHandle shader)
{
    if (!shaders.erase(shader)) RenderInterface_GL3::ReleaseShader(shader);
}

Rml::CompiledFilterHandle PreviewMaterials::CompileFilter(const Rml::String& name, const Rml::Dictionary& params)
{
    if (name != "material") return RenderInterface_GL3::CompileFilter(name, params);
    auto& material = Resolve(Rml::Get(params, "key", Rml::String()));
    json_object_object_add(material.details, "filter", json_object_new_boolean(true));
    // Keep an ordinary GL3 handle as the identity. Resolve its current parameters
    // at composite time without altering RmlUi's clip, mask or layer ordering.
    const auto handle = RenderInterface_GL3::CompileFilter("opacity", {});
    if (material.effect != "missing") filters.emplace(handle, &material);
    return handle;
}

void PreviewMaterials::ReleaseFilter(Rml::CompiledFilterHandle filter)
{
    filters.erase(filter);
    RenderInterface_GL3::ReleaseFilter(filter);
}

void PreviewMaterials::CompositeLayers(Rml::LayerHandle source, Rml::LayerHandle destination, Rml::BlendMode blend,
                                       Rml::Span<const Rml::CompiledFilterHandle> list)
{
    if (filters.empty() || list.size() == 0)
        return RenderInterface_GL3::CompositeLayers(source, destination, blend, list);
    Rml::Vector<Rml::CompiledFilterHandle> resolved, temporary;
    bool scratch = false;
    for (auto handle : list)
    {
        if (auto it = filters.find(handle); it != filters.end())
        {
            const Material& material = *it->second;
            if (material.effect == "prism")
            {
                // Keep the source intact (also for backdrop-filter). GL3 resolves
                // the source before writing, so successive passes reuse one layer.
                const auto layer = scratch ? source : PushLayer();
                scratch = true;
                RenderInterface_GL3::CompositeLayers(source, layer, Rml::BlendMode::Replace,
                                                     {resolved.data(), resolved.size()});
                ModulateLayer(material);
                source = layer;
                resolved.clear();
                continue;
            }
            const float power = std::clamp(material.power, 0.f, 1.f);
            const float phase = material.fixed ? 0.f : float(Rml::GetSystemInterface()->GetElapsedTime());
            if (material.effect == "frost" || material.effect == "glass")
                handle = RenderInterface_GL3::CompileFilter("blur", {{"sigma", Rml::Variant(6.f * power)}});
            else
                handle = RenderInterface_GL3::CompileFilter(
                    "hue-rotate", {{"value", Rml::Variant(power * (2.2f + .6f * std::sin(phase)))}});
            temporary.push_back(handle);
        }
        resolved.push_back(handle);
    }
    RenderInterface_GL3::CompositeLayers(source, destination, blend, {resolved.data(), resolved.size()});
    if (scratch) PopLayer();
    for (auto handle : temporary)
        RenderInterface_GL3::ReleaseFilter(handle);
}
