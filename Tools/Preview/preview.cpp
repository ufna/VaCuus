// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
#include "model.h"
#include "materials.h"
#include "VaCuusImageSource.h"
#include "VaCuusMaterialBoxDecorator.h"
#include "VaCuusMaterialFilter.h"
#include "script.h"
#include "provenance.h"
#include "scenario.h"
#include "audit.h"
#include "probe.h"
#include "turntable.h"
#include <unordered_map>
#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/ElementUtilities.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
#include <RmlUi_Renderer_GL3.h>
#include <RmlUi_Include_GL3.h>
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <SDL_image.h>
#include <png.h>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <set>

namespace fs = std::filesystem;
using Json = std::unique_ptr<json_object, decltype(&json_object_put)>;
static void Field(json_object* object, const char* key, const std::string& value)
{
    json_object_object_add(object, key, json_object_new_string_len(value.data(), int(value.size())));
}
static void Number(json_object* object, const char* key, double value)
{
    json_object_object_add(object, key, json_object_new_double(value));
}

class System final : public Rml::SystemInterface
{
public:
    json_object* translations = nullptr;
    int TranslateString(Rml::String& out, const Rml::String& key) override
    {
        if (translations)
            if (auto* value = json_object_object_get(translations,key.c_str()))
            {
                out = json_object_get_string(value);
                return 1;
            }
        out = key;
        return 0;
    }
    double time = 0;
    int errors = 0, warnings = 0;
    Json diagnostics{json_object_new_array(), json_object_put};
    double GetElapsedTime() override { return time; }
    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override
    {
        if (type > Rml::Log::LT_WARNING) return true;
        bool warning = type == Rml::Log::LT_WARNING;
        ++(warning ? warnings : errors);
        if (json_object_array_length(diagnostics.get()) < 128)
        {
            auto* item = json_object_new_object();
            Field(item, "severity", warning ? "warning" : "error");
            Field(item, "message", message);
            json_object_array_add(diagnostics.get(), item);
        }
        return true;
    }
};

class Files final : public Rml::FileInterface
{
public:
    std::set<std::string> paths;
    Rml::FileHandle Open(const Rml::String& path) override
    {
        fs::path rel(path);
        if (rel.is_absolute() || rel.has_root_name() || path.find('\0') != std::string::npos) return {};
        // The catalog declares keys registered by this project. A fallback to
        // the example catalog could silently approve an unregistered demo key.
        const size_t count = path == "materials.json" ? 1 : std::size(roots);
        for (size_t i = 0; i < count; ++i)
        {
            const auto& root = roots[i];
            std::error_code ec;
            const auto candidate = fs::weakly_canonical(root / rel, ec);
            if (ec) continue;
            const auto inside = candidate.lexically_relative(root);
            if (inside.empty() || *inside.begin() == "..") continue;
            paths.insert(candidate.string());
            if (!fs::is_regular_file(candidate, ec)) continue;
            if (auto* file = std::fopen(candidate.string().c_str(), "rb"))
                return reinterpret_cast<Rml::FileHandle>(file);
        }
        return {};
    }
    void Close(Rml::FileHandle file) override { std::fclose(reinterpret_cast<FILE*>(file)); }
    size_t Read(void* dst, size_t count, Rml::FileHandle file) override
    { return std::fread(dst, 1, count, reinterpret_cast<FILE*>(file)); }
    bool Seek(Rml::FileHandle file, long pos, int origin) override
    { return std::fseek(reinterpret_cast<FILE*>(file), pos, origin) == 0; }
    size_t Tell(Rml::FileHandle file) override { return size_t(std::ftell(reinterpret_cast<FILE*>(file))); }
private:
    static fs::path SharedRoot()
    {
#ifdef _WIN32
        if (const auto* path = _wgetenv(L"VACUUS_DEVUI")) {
            // Rust canonicalize() returns verbatim paths. MinGW weakly_canonical
            // treats the device prefix as a network server, even for a local drive.
            std::wstring root(path);
            if (root.compare(0, 8, L"\\\\?\\UNC\\") == 0)
                root.replace(0, 8, L"\\\\");
            else if (root.compare(0, 4, L"\\\\?\\") == 0 && root.size() >= 7 && root[5] == L':' && root[6] == L'\\')
                root.erase(0, 4);
            std::error_code ec;
            const auto resolved = fs::weakly_canonical(root, ec);
            if (!ec && !resolved.empty()) return resolved;
            // Keep the search inside the selected document if its shared root is unavailable.
            return fs::current_path();
        }
#else
        if (const auto* path = std::getenv("VACUUS_DEVUI")) return fs::weakly_canonical(path);
#endif
        return fs::weakly_canonical(VACUUS_DEVUI);
    }
    const fs::path roots[2]{fs::current_path(), SharedRoot()};
};

class Images final : public PreviewMaterials
{
    std::unordered_map<Rml::TextureHandle, Turntable> models;
    void ReleaseTexture(Rml::TextureHandle texture) override
    {
        models.erase(texture);
        RenderInterface_GL3::ReleaseTexture(texture);
    }
    void RenderGeometry(Rml::CompiledGeometryHandle geometry, Rml::Vector2f translation, Rml::TextureHandle texture) override
    {
        if (auto it = models.find(texture); it != models.end())
        {
            auto& model = it->second;
            auto* doc = Rml::GetContext(0)->GetDocument(0);
            auto* owner = doc ? doc->GetElementById(model.id) : nullptr;
            std::vector<Rml::byte> pixels;
            if (owner && model.Draw(owner->GetAttribute<float>("data-yaw", 0), owner->GetAttribute<float>("data-zoom", 1), pixels))
            {
                glBindTexture(GL_TEXTURE_2D, GLuint(texture));
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, Turntable::Size, Turntable::Size, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            }
        }
        RenderInterface_GL3::RenderGeometry(geometry,translation,texture);
    }
    Rml::TextureHandle LoadTexture(Rml::Vector2i& size, const Rml::String& path) override
    {
        Rml::String bytes;
        auto fragment = path.rfind('#');
        if (fragment != path.npos && std::string_view(path).substr(0,fragment).ends_with(".mesh.json"))
        {
            Turntable model;
            model.id = path.substr(fragment+1);
            // Expedition keeps a texture per suit and view. Three party slots
            // can each display all three suits without an unbounded pose cache.
            constexpr size_t MaxTurntables = 3 * 3;
            if (model.id.empty() || models.size() >= MaxTurntables ||
                !Rml::GetFileInterface()->LoadFile(path.substr(0,fragment),bytes) || !model.Load(bytes)) return {};
            size = {Turntable::Size,Turntable::Size};
            std::vector<Rml::byte> blank(size.x*size.y*4);
            auto texture = GenerateTexture({blank.data(),blank.size()},size);
            if (texture) models.emplace(texture,std::move(model));
            return texture;
        }
        bool alphaMask = false;
        if (!VaCuusImageSource::Load(*Rml::GetFileInterface(), path, bytes, alphaMask) || bytes.size() > INT_MAX) return {};
        using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>;
        Surface source(IMG_Load_RW(SDL_RWFromConstMem(bytes.data(), int(bytes.size())), 1), SDL_FreeSurface);
        if (!source) return {};
        Surface rgba(SDL_ConvertSurfaceFormat(source.get(), SDL_PIXELFORMAT_RGBA32, 0), SDL_FreeSurface);
        if (!rgba) return {};
        size = {rgba->w, rgba->h};
        auto* pixel = static_cast<Rml::byte*>(rgba->pixels);
        size_t count = size_t(rgba->w) * rgba->h * 4;
        for (size_t i = 0; i < count; i += 4)
            for (int c = 0; c < 3; ++c)
                pixel[i+c] = alphaMask ? pixel[i+3] : Rml::byte((pixel[i+c] * pixel[i+3] + 127) / 255);
        return GenerateTexture({pixel, count}, size);
    }
};

static void Walk(Rml::Element& node, json_object* elements, int parent, bool styles, PreviewAudit::ImageProbe* images)
{
    auto* entry = json_object_new_object();
    int index = int(json_object_array_length(elements));
    json_object_array_add(elements, entry);
    Number(entry, "parent", parent);
    if (styles) AddProvenance(entry, node);
    if (std::getenv("VACUUS_AUDIT")) PreviewAudit::AddMetrics(entry, node);
    Field(entry, "tag", node.GetTagName());
    if (!node.GetId().empty()) Field(entry, "id", node.GetId());
    if (node.HasAttribute("class")) Field(entry, "class", node.GetClassNames());
    if (auto* text = rmlui_dynamic_cast<Rml::ElementText*>(&node)) Field(entry, "text", text->GetText());
    for (auto key : {"aria-label", "aria-labelledby", "aria-hidden", "role", "alt", "title", "type", "for", "placeholder", "aria-pressed", "aria-checked", "aria-valuenow", "aria-readonly", "aria-disabled"})
        if (node.HasAttribute(key)) Field(entry, key, node.GetAttribute<Rml::String>(key, ""));
    if (node.GetTagName() == "input" && (node.GetAttribute<Rml::String>("type", "") == "submit"
        || node.GetAttribute<Rml::String>("type", "") == "button"))
        Field(entry, "value", node.GetAttribute<Rml::String>("value", ""));
    Rml::Rectanglef box{};
    const bool projected = Rml::ElementUtilities::GetBoundingBox(box, &node, Rml::BoxArea::Border);
    auto pos = box.Position();
    auto size = box.Size();
    Number(entry,"x",pos.x);
    Number(entry,"y",pos.y);
    Number(entry,"width",size.x);
    Number(entry,"height",size.y);
    const bool visible = projected && node.IsVisible(true);
    json_object_object_add(entry, "visible", json_object_new_boolean(visible));
    if (images) images->Add(node,entry,visible,pos,size);
    json_object_object_add(entry, "focusable", json_object_new_boolean(node.GetComputedValues().tab_index() == Rml::Style::TabIndex::Auto));
    if (node.HasAttribute("disabled")) json_object_object_add(entry, "disabled", json_object_new_boolean(true));
    if (node.IsPseudoClassSet("focus")) json_object_object_add(entry, "focused", json_object_new_boolean(true));
    for (int i = 0; i < node.GetNumChildren(); ++i) Walk(*node.GetChild(i), elements, index, styles, images);
}

static void Save(const char* path, int width, int height)
{
    std::vector<unsigned char> data(size_t(width) * height * 4);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, data.data());
    if (glGetError() != GL_NO_ERROR) throw std::runtime_error("OpenGL readback failed");
    for (size_t i = 0; i < data.size(); i += 4)
    {
        unsigned alpha = data[i+3];
        if (alpha && alpha != 255)
            for (int c = 0; c < 3; ++c)
                data[i+c] = static_cast<unsigned char>(std::min(255u, (data[i+c] * 255 + alpha/2) / alpha));
    }
    png_image png{};
    png.version = PNG_IMAGE_VERSION;
    png.width = width;
    png.height = height;
    png.format = PNG_FORMAT_RGBA;
    png.flags = PNG_IMAGE_FLAG_FAST;
    if (!png_image_write_to_file(&png, path, 0, data.data(), -4 * width, nullptr))
        throw std::runtime_error(png.message);
}

// GL state survives requests. Each capture owns a fresh RmlUi context, file cache and JS heap.
struct ContextGL
{
    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window{nullptr, SDL_DestroyWindow};
    std::unique_ptr<void, decltype(&SDL_GL_DeleteContext)> gl{nullptr, SDL_GL_DeleteContext};
    ContextGL(int width, int height)
    {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 0);
        window.reset(SDL_CreateWindow("preview", 0, 0, width, height, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN));
        if (!window) throw std::runtime_error(SDL_GetError());
        gl.reset(SDL_GL_CreateContext(window.get()));
        if (!gl) throw std::runtime_error(SDL_GetError());
        Rml::String message;
        if (!RmlGL3::Initialize(&message)) throw std::runtime_error(message);
        // Quantization noise in window-system framebuffers is not a document change.
        glDisable(GL_DITHER);
    }
    ~ContextGL() { RmlGL3::Shutdown(); }
};
struct Graphics : ContextGL
{
    Images renderer;
    Graphics(int width, int height) : ContextGL(width, height)
    {
        if (!renderer) throw std::runtime_error("Could not initialise GL3 renderer");
    }
};

static void Render(std::unique_ptr<Graphics>& backend, json_object* report, System& system, Files& files, char** args, bool video)
{
    const int width = std::stoi(args[2]), height = std::stoi(args[3]), frame = std::stoi(args[4]);
    const float dpi = std::stof(args[5]);
    if (width < 1 || height < 1 || width > 8192 || height > 8192 || int64_t(width)*height > 16777216 ||
        frame < 0 || frame > 3600 || !(dpi > 0 && dpi <= 8)) throw std::runtime_error("Invalid capture settings");
    if (!backend)
    {
        SDL_SetMainReady();
#ifdef __linux__
        SDL_setenv("SDL_VIDEODRIVER", "offscreen", 0);
#endif
        if (SDL_Init(SDL_INIT_VIDEO) != 0) throw std::runtime_error(SDL_GetError());
        backend = std::make_unique<Graphics>(width, height);
    }
    Images& renderer = backend->renderer;
    renderer.SetViewport(width, height);

    PreviewProbe probe(report);
    Scenario::Observations observations(report);
    const char* motionFrom = std::getenv("VACUUS_MOTION_FROM");
    const int first = motionFrom ? std::stoi(motionFrom) : 0;
    const char* localeFile=std::getenv("VACUUS_LOCALE");
    const char* mode=std::getenv("VACUUS_STRESS_LOCALE");
    const std::string stress=mode ? mode : "";
    if (!stress.empty()) Field(report,"localeStress",stress);
    Json locale(localeFile ? json_object_from_file(localeFile) : json_object_new_object(),json_object_put);
    if (!locale) throw std::runtime_error("Invalid locale");
    system.translations=Scenario::Get(locale.get(),"strings");
    Json models(*args[6] ? json_object_from_file(args[6]) : json_object_new_object(), json_object_put);
    if (!models) throw std::runtime_error("Invalid JSON model file");
    // Model slots point into both JSON owners until Rml::Shutdown().
    const auto* path = std::getenv("VACUUS_SCENARIO");
    Json actions(path ? json_object_from_file(path) : json_object_new_array(), json_object_put);
    if (!actions || !json_object_is_type(actions.get(), json_type_array))
        throw std::runtime_error("Invalid scenario");
    PreviewModels bindings;
    Rml::SetSystemInterface(&system);
    Rml::SetFileInterface(&files);
    Rml::SetRenderInterface(&renderer);
    if (!Rml::Initialise()) throw std::runtime_error("RmlUi initialisation failed");
    struct Shutdown
    {
        PreviewMaterials& renderer;
        std::unique_ptr<VaCuusMaterialFilter::FInstancer> filter;
        ~Shutdown()
        {
            Rml::Shutdown();
            VaCuusMaterialBox::Unregister();
            renderer.EndCatalog();
        }
    } shutdown{renderer,std::make_unique<VaCuusMaterialFilter::FInstancer>()};
    renderer.BeginCatalog(report);
    VaCuusMaterialBox::Register();
    Rml::Factory::RegisterFilterInstancer("material",shutdown.filter.get());
    FVaCuusScriptDocumentInstancer::RegisterWithFactory();
    if (!Rml::LoadFontFace("fonts/LatoLatin-Regular.ttf", true)) throw std::runtime_error("Missing LatoLatin (check Git LFS)");
    if (*args[7] && !Rml::LoadFontFace(args[7], true)) throw std::runtime_error("Could not load additional font");
    auto* context = Rml::CreateContext("preview", {width, height});
    if (!context) throw std::runtime_error("Could not create context");
    context->SetDensityIndependentPixelRatio(dpi);
    bindings.Bind(*context, models.get());
    auto* document = context->LoadDocument(args[1]);
    if (!document || !FVaCuusScriptDocumentInstancer::Get().IsOurs(document)) throw std::runtime_error("Could not load document");
    if (localeFile)
    {
        for (const char* name : {"lang","dir"})
            if (auto* value=Scenario::Get(locale.get(),name))
                document->SetAttribute(name,Rml::String(json_object_get_string(value)));
    }
    if (stress=="rtl" || stress=="cjk")
    {
        document->SetAttribute("lang",Rml::String(stress=="rtl" ? "ar" : "zh"));
        document->SetAttribute("dir",Rml::String(stress=="rtl" ? "rtl" : "ltr"));
    }
    document->Show(Rml::ModalFlag::None, Rml::FocusFlag::Document);
    PreviewScript scripts(*static_cast<FVaCuusScriptDocument*>(document), json_object_to_json_string(models.get()), width, height,probe,json_object_to_json_string(locale.get()),renderer);
    const auto* fps = std::getenv("VACUUS_VIDEO_FPS");
    const int stride = fps && std::string_view(fps) == "60" ? 1 : 2;
    const bool flash = std::getenv("VACUUS_FLASH") != nullptr;
    PreviewAudit::FlashCheck flashes;
    std::vector<unsigned char> pixels((video || flash) ? size_t(width) * height * 4 : 0);
    auto* trace = json_object_new_array();
    json_object_object_add(report, "steps", trace);
    size_t cursor = 0;
    auto paint = [&] {
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT);
        renderer.BeginFrame();
        context->Render();
        renderer.EndFrame();
    };
    for (int tick = 0; tick <= frame; ++tick)
    {
        system.time = tick / 60.0;
        probe.tick=tick;
        auto phase=PreviewProbe::Clock::now();
        scripts.Tick(system.time * 1000);
        probe.jsMs+=PreviewProbe::Since(phase);
        phase=PreviewProbe::Clock::now();
        context->Update();
        probe.updateMs+=PreviewProbe::Since(phase);
        if (tick == 0 && *args[10])
        {
            auto* target = document->GetElementById(args[10]);
            if (!target || !target->IsVisible(true) || target->HasAttribute("disabled"))
                throw std::runtime_error("Cannot activate requested element");
            target->Click();
            scripts.Flush();
            context->Update();
        }
        while (cursor < json_object_array_length(actions.get()))
        {
            auto* action = json_object_array_get_idx(actions.get(), cursor);
            if (json_object_get_int(Scenario::Get(action,"tick")) != tick) break;
            // Projected boxes need the transforms built by the paint pass.
            // A previous action on the same tick may have replaced a subtree.
            const auto renderStart = std::chrono::steady_clock::now();
            paint();
            scripts.ExcludeRenderTime(std::chrono::steady_clock::now() - renderStart);
            observations.Sample(*document,*context,tick,json_object_get_int(Scenario::Get(action,"step")));
            try
            {
                if (std::string_view(json_object_get_string(Scenario::Get(action,"op")))=="model")
                {
                    Scenario::UpdateModels(actions.get(),cursor,trace,*context,scripts,bindings);
                    continue;
                }
                Scenario::Run(action, trace, *context, *document, scripts);
            }
            catch (const std::exception& e)
            {
                throw std::runtime_error("Scenario step " + std::to_string(json_object_get_int(Scenario::Get(action,"step"))) + ": " + e.what());
            }
            ++cursor;
        }
        const bool record = video && tick % stride == 0;
        if (tick != frame && !probe.active && !flash && !record) continue;
        if (tick == frame && *args[9])
        {
            auto* focus = document->GetElementById(args[9]);
            if (!focus || !focus->Focus(true)) throw std::runtime_error("Cannot focus requested element");
            scripts.Flush();
            context->Update();
        }
        if (tick == frame && (!stress.empty() || std::getenv("VACUUS_PSEUDO")))
        {
            PreviewAudit::Pseudo(*document,stress);
            context->Update();
        }
        const auto start = std::chrono::steady_clock::now();
        paint();
        probe.paintMs+=PreviewProbe::Since(start);
        if (probe.active && tick >= first) probe.Sample(*document);
        if (flash || record)
        {
            glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            if (flash) flashes.Sample(pixels,tick);
            if (glGetError() != GL_NO_ERROR || (record && !std::cout.write(reinterpret_cast<char*>(pixels.data()), pixels.size())))
                throw std::runtime_error("Failed to stream preview frame");
        }
        scripts.ExcludeRenderTime(std::chrono::steady_clock::now()-start);
    }
    observations.Sample(*document,*context,frame,-1);
    probe.Finish(probe.profile ? scripts.HeapBytes() : 0);
    if (flash)
    {
        json_object_object_add(report,"flashTransitions",json_object_new_int(flashes.Peak));
        json_object_object_add(report,"flashPeakTick",json_object_new_int(flashes.PeakTick));
    }
    auto* elements = json_object_new_array();
    json_object_object_add(report, "elements", elements);
    if (cursor != json_object_array_length(actions.get())) throw std::runtime_error("Incomplete scenario");
    PreviewAudit::ImageProbe images(width,height);
    if (probe.visual) json_object_object_add(report,"visualAudit",json_object_new_int(1));
    Walk(*document, elements, -1, std::getenv("VACUUS_STYLES") != nullptr,
        probe.visual ? &images : nullptr);
    if (localeFile || !stress.empty())
    {
        const auto dir = document->GetComputedValues().direction();
        Field(report,"direction",dir==Rml::Style::Direction::Rtl ? "rtl" : dir==Rml::Style::Direction::Ltr ? "ltr" : "auto");
    }
    Save(args[8], width, height);
    images.Measure([&] {
        std::vector<unsigned char> data(size_t(width)*height*4);
        glReadPixels(0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,data.data());
        if (glGetError()!=GL_NO_ERROR) throw std::runtime_error("Audit readback failed");
        return data;
    },[&] { context->Update(); paint(); });
}

static int Capture(std::unique_ptr<Graphics>& backend, int argc, char** argv)
{
    const bool video = argc == 12;
#ifdef _WIN32
    if (video) _setmode(_fileno(stdout), _O_BINARY);
#endif
    System system;
    Files files;
    Json output(json_object_new_object(), json_object_put);
    try { Render(backend, output.get(), system, files, argv, video); }
    catch (const std::exception& e) { system.LogMessage(Rml::Log::LT_ERROR, e.what()); }
    auto* dependencies = json_object_new_array();
    for (const auto& path : files.paths) json_object_array_add(dependencies, json_object_new_string(path.c_str()));
    json_object_object_add(output.get(), "dependencies", dependencies);
    json_object_object_add(output.get(), "diagnostics", json_object_get(system.diagnostics.get()));
    Number(output.get(), "errors", system.errors);
    Number(output.get(), "warnings", system.warnings);
    if (video)
    {
        if (json_object_to_file(argv[11], output.get()) != 0) return 1;
    }
    else std::cout << json_object_to_json_string_ext(output.get(), JSON_C_TO_STRING_PLAIN) << std::endl;
    return system.errors ? 1 : 0;
}

int main(int argc, char** argv)
{
    struct Quit { ~Quit() { SDL_Quit(); } } quit;
    std::unique_ptr<Graphics> backend;
    if (argc == 11 || argc == 12) return Capture(backend, argc, argv);
    if (argc != 2 || std::string(argv[1]) != "--worker") return 2;
    std::string line, dimensions;
    while (std::getline(std::cin, line))
    {
        Json request(json_tokener_parse(line.c_str()), json_object_put);
        if (!request) return 2;
        auto* args = Scenario::Get(request.get(), "args");
        auto* env = Scenario::Get(request.get(), "env");
        if (!json_object_is_type(args, json_type_array) || json_object_array_length(args) != 10 ||
            !json_object_is_type(env, json_type_object)) return 2;
        char* values[11] = {argv[0]};
        for (size_t i = 0; i < 10; ++i)
        {
            auto* item = json_object_array_get_idx(args, i);
            if (!json_object_is_type(item, json_type_string)) return 2;
            values[i+1] = const_cast<char*>(json_object_get_string(item));
        }
        const auto size = std::string(values[2]) + "x" + values[3];
        if (!dimensions.empty() && dimensions != size) return 2;
        dimensions = size;
        for (const char* key : {"VACUUS_INPUT_DEVICE","VACUUS_SCENARIO","VACUUS_AUDIT","VACUUS_FLASH",
                 "VACUUS_STYLES","VACUUS_STRESS_LOCALE","VACUUS_OBSERVE","VACUUS_VISUAL_AUDIT","VACUUS_PSEUDO","VACUUS_PROFILE","VACUUS_MOTION","VACUUS_DEBUG","VACUUS_LOCALE","VACUUS_MOTION_FROM","VACUUS_INSETS"})
        {
            const char* value = json_object_get_string(Scenario::Get(env, key));
#ifdef _WIN32
            _putenv_s(key, value ? value : "");
#else
            if (value) setenv(key, value, 1);
            else unsetenv(key);
#endif
        }
        Capture(backend, 11, values);
    }
    return 0;
}
