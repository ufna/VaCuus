// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
#pragma once

#include <RmlUi_Renderer_GL3.h>
#include <json-c/json.h>
#include <array>
#include <map>
#include <memory>
#include <string>

// The GL context survives across requests. Material keys, overrides and reports
// live only between BeginCatalog and EndCatalog, including when a capture fails.
class PreviewMaterials : public RenderInterface_GL3
{
public:
    ~PreviewMaterials() override;
    void BeginCatalog(json_object* report);
    void EndCatalog();
    const char* Catalog();
    bool Set(const std::string& key, const std::string& parameter, const float* values, int count);

private:
    struct Material
    {
        std::string effect = "gradient";
        std::array<float, 4> tint{0.25f, 0.68f, 1.f, 1.f};
        float power = 0.75f;
        bool fixed = false;
        json_object* schema = nullptr;
        json_object* details = nullptr;
        json_object* values = nullptr;
    };

    struct Draw
    {
        Material* material;
        Rml::Vector2f offset{0.f, 0.f};
        Rml::Vector2f size{0.f, 0.f};
    };

    unsigned program = 0;
    unsigned triangle = 0;
    json_object* report = nullptr;
    std::unique_ptr<json_object, decltype(&json_object_put)> catalog{nullptr, json_object_put};
    std::map<std::string, Material> materials;
    std::map<Rml::CompiledShaderHandle, std::unique_ptr<Draw>> shaders;
    std::map<Rml::CompiledFilterHandle, Material*> filters;

    bool Bind(const Material& material, bool layer);
    void ModulateLayer(const Material& material);
    void LoadCatalog();
    json_object* Schema(const std::string& key);
    Material& Resolve(const std::string& key);
    Rml::CompiledShaderHandle CompileShader(const Rml::String& name, const Rml::Dictionary& params) override;
    void RenderShader(Rml::CompiledShaderHandle shader, Rml::CompiledGeometryHandle geometry, Rml::Vector2f translation,
                      Rml::TextureHandle texture) override;
    void ReleaseShader(Rml::CompiledShaderHandle shader) override;
    Rml::CompiledFilterHandle CompileFilter(const Rml::String& name, const Rml::Dictionary& params) override;
    void CompositeLayers(Rml::LayerHandle source, Rml::LayerHandle destination, Rml::BlendMode blend,
                         Rml::Span<const Rml::CompiledFilterHandle> list) override;
    void ReleaseFilter(Rml::CompiledFilterHandle filter) override;
};
