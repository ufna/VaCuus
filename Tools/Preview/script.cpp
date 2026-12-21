// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
#include "script.h"
#include "materials.h"
#include "probe.h"
#include "facade.h"
#include <RmlUi/Core.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/ComputedValues.h>
#include <quickjs.h>
#include <chrono>
#include <cmath>
#include <limits>
#include <cstring>
#include <cstdlib>
#include <stdexcept>
#include <unordered_map>

namespace
{
std::string String(JSContext* ctx, JSValue value)
{
    size_t length = 0;
    const char* text = JS_ToCStringLen(ctx, &length, value);
    if (!text) return {};
    std::string result(text, length);
    JS_FreeCString(ctx, text);
    return result;
}
}

struct PreviewScript::State final : Rml::EventListener
{
    using Clock = std::chrono::steady_clock;
    Clock::time_point deadline = Clock::now() + std::chrono::seconds(5);
    FVaCuusScriptDocument& document;
    JSRuntime* runtime = JS_NewRuntime();
    JSContext* ctx = nullptr;
    std::vector<Rml::ObserverPtr<Rml::Element>> nodes{1};
    std::unordered_map<Rml::Element*, int> indices;
    std::unordered_map<Rml::Element*, Rml::ElementPtr> detached;
    std::vector<std::pair<int, std::string>> listeners;

    PreviewProbe& probe;
    PreviewMaterials& materials;
    State(FVaCuusScriptDocument& doc, PreviewProbe& trace, PreviewMaterials& catalog)
        : document(doc), probe(trace), materials(catalog)
    {
        if (!runtime) throw std::runtime_error("QuickJS unavailable");
        JS_SetMaxStackSize(runtime, 2 * 1024 * 1024);
        JS_SetMemoryLimit(runtime, 64 * 1024 * 1024);
        JS_SetInterruptHandler(runtime, [](JSRuntime*, void* opaque) -> int {
            return Clock::now() > static_cast<State*>(opaque)->deadline;
        }, this);
        ctx = JS_NewContext(runtime);
        if (!ctx)
        {
            JS_FreeRuntime(runtime);
            throw std::runtime_error("QuickJS context failed");
        }
        JS_SetContextOpaque(ctx, this);
        Index(&doc);
    }
    ~State() override
    {
        for (auto& [k, type] : listeners)
            if (nodes[k]) nodes[k]->RemoveEventListener(type, this);
        JS_FreeContext(ctx);
        JS_FreeRuntime(runtime);
    }
    int Index(Rml::Element* el)
    {
        if (!el) return 0;
        int& key = indices[el];
        if (!key || nodes[key].get() != el)
        {
            key = int(nodes.size());
            nodes.push_back(el->GetObserverPtr());
        }
        return key;
    }
    Rml::Element* Fetch(int index) { return index > 0 && size_t(index) < nodes.size() ? nodes[index].get() : nullptr; }
    JSValue Wrap(Rml::Element* el) { return JS_NewInt32(ctx, Index(el)); }

    static JSValue Op(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
    {
        auto& self = *static_cast<State*>(JS_GetContextOpaque(ctx));
        if (argc < 2) return JS_UNDEFINED;
        auto number = [&](int n) {
            int32_t result = 0;
            if (n < argc) JS_ToInt32(ctx, &result, argv[n]);
            return result;
        };
        auto string = [&](const std::string& value) { return JS_NewStringLen(ctx, value.data(), value.size()); };
        int id = number(0);
        const auto cmd = String(ctx, argv[1]);
        if (cmd == "materials")
        {
            const char* json = self.materials.Catalog();
            return JS_ParseJSON(ctx, json, std::strlen(json), "materials.json");
        }
        if (cmd == "setMaterialScalar" || cmd == "setMaterialVector")
        {
            int count = cmd == "setMaterialScalar" ? 1 : 4;
            if (argc != 4 + count || !JS_IsString(argv[2]) || !JS_IsString(argv[3])) return JS_FALSE;
            float values[4]{};
            for (int i=0; i<count; ++i)
            {
                double d = 0;
                if (!JS_IsNumber(argv[4+i]) || JS_ToFloat64(ctx,&d,argv[4+i]) ||
                    !std::isfinite(d) || std::abs(d) > std::numeric_limits<float>::max()) return JS_FALSE;
                values[i] = float(d);
            }
            return JS_NewBool(ctx,self.materials.Set(String(ctx,argv[2]),String(ctx,argv[3]),values,count));
        }
        const auto key = argc > 2 ? String(ctx, argv[2]) : "";
        const auto value = argc > 3 ? String(ctx, argv[3]) : "";
        auto* el = self.Fetch(id);
        if (!el) return JS_NULL;
        if (cmd == "log")
        {
            self.probe.Event(key, value);
            return JS_UNDEFINED;
        }
        if (self.probe.profile)
        {
            if (cmd == "attr" && argc >= 4) self.probe.Access(el,true,el->HasAttribute(key) && el->GetAttribute<Rml::String>(key,"")==value);
            else if (cmd == "text" && argc >= 3)
            {
                auto* text=rmlui_dynamic_cast<Rml::ElementText*>(el);
                self.probe.Access(el,true,text && text->GetText()==key);
            }
            else if (cmd == "style")
            {
                const auto* old = el->GetLocalProperty(key);
                self.probe.Access(el,true,old ? old->ToString()==value : value.empty());
            }
            else if (cmd=="insert" || cmd=="detach" || cmd=="del" || cmd=="addClass" || cmd=="removeClass"
                || (cmd=="html" && argc>=3)) self.probe.Access(el,true);
            else if (cmd=="rect" || cmd.rfind("offset",0)==0 || cmd.rfind("client",0)==0 || cmd.rfind("scroll",0)==0)
                self.probe.Access(el,argc>=3);
        }
        if (cmd == "create" || cmd == "newText")
        {
            auto ptr = cmd == "create" ? self.document.CreateElement(key) : self.document.CreateTextNode(key);
            auto* raw = ptr.get();
            if (raw) self.detached[raw] = std::move(ptr);
            return self.Wrap(raw);
        }
        if (cmd == "insert" || cmd == "detach")
        {
            auto* child = self.Fetch(number(2));
            auto* ref = self.Fetch(number(3));
            if (!child || child == &self.document) return JS_NULL;
            if (cmd == "detach" && child->GetParentNode() != el) return JS_NULL;
            if (ref == child) return self.Wrap(child);
            if (ref && ref->GetParentNode() != el) ref = nullptr;
            for (auto* parent = el; parent; parent = parent->GetParentNode())
                if (parent == child) return JS_NULL;
            if (auto* parent = child->GetParentNode()) self.detached[child] = parent->RemoveChild(child);
            auto it = self.detached.find(child);
            if (it == self.detached.end() || !it->second) return JS_NULL;
            if (cmd == "insert")
            {
                auto owned = std::move(it->second);
                self.detached.erase(it);
                if (ref) el->InsertBefore(std::move(owned), ref);
                else el->AppendChild(std::move(owned));
            }
            return self.Wrap(child);
        }
        if (cmd == "tag") return string(el->GetTagName());
        if (cmd == "parent") return self.Wrap(el->GetParentNode());
        if (cmd == "first") return self.Wrap(el->GetFirstChild());
        if (cmd == "last") return self.Wrap(el->GetLastChild());
        if (cmd == "next") return self.Wrap(el->GetNextSibling());
        if (cmd == "prev") return self.Wrap(el->GetPreviousSibling());
        if (cmd == "byId") return self.Wrap(el->GetElementById(key));
        if (cmd == "select") return self.Wrap(el->QuerySelector(key));
        if (cmd == "children" || cmd == "selectAll")
        {
            Rml::ElementList list;
            if (cmd == "selectAll") el->QuerySelectorAll(list, key);
            else for (int i = 0; i < el->GetNumChildren(); ++i) list.push_back(el->GetChild(i));
            JSValue array = JS_NewArray(ctx);
            uint32_t i = 0;
            for (auto* node : list) JS_SetPropertyUint32(ctx, array, i++, self.Wrap(node));
            return array;
        }
        if (cmd == "attributes")
        {
            JSValue array = JS_NewArray(ctx);
            uint32_t i = 0;
            for (const auto& pair : el->GetAttributes())
            {
                JSValue attr = JS_NewObject(ctx);
                JS_SetPropertyStr(ctx, attr, "name", string(pair.first));
                JS_SetPropertyStr(ctx, attr, "value", string(pair.second.Get<Rml::String>()));
                JS_SetPropertyUint32(ctx, array, i++, attr);
            }
            return array;
        }
        if (cmd == "attr")
        {
            if (argc < 4) return el->HasAttribute(key) ? string(el->GetAttribute<Rml::String>(key, "")) : JS_NULL;
            el->SetAttribute(key, value);
        }
        else if (cmd == "del") el->RemoveAttribute(key);
        else if (cmd == "style")
        {
            if (value.empty()) el->RemoveProperty(key);
            else if (!el->SetProperty(key, value)) Rml::Log::Message(Rml::Log::LT_WARNING, "Invalid property %s: %s", key.c_str(), value.c_str());
        }
        else if (cmd == "getStyle")
        {
            auto* property = el->GetLocalProperty(key);
            return string(property ? property->ToString() : "");
        }
        else if (cmd == "html")
        {
            if (argc < 3) return string(el->GetInnerRML());
            el->SetInnerRML(key);
        }
        else if (cmd == "text")
        {
            auto* text = rmlui_dynamic_cast<Rml::ElementText*>(el);
            if (!text) return JS_NULL;
            if (argc < 3) return string(text->GetText());
            text->SetText(key);
        }
        else if (cmd == "listen")
        {
            el->AddEventListener(key, &self);
            self.listeners.emplace_back(id, key);
        }
        else if (cmd == "focus")
        {
            const auto& style = el->GetComputedValues();
            return JS_NewBool(ctx, el->IsVisible(true) && style.focus() != Rml::Style::Focus::None &&
                style.tab_index() == Rml::Style::TabIndex::Auto && el->Focus(key == "1"));
        }
        else if (cmd == "hasClass") return JS_NewBool(ctx, el->IsClassSet(key));
        else if (cmd == "addClass" || cmd == "removeClass") el->SetClass(key, cmd == "addClass");
        else if (cmd == "rect")
        {
            // Match Unreal's pre-transform border box. Layout can dispatch a listener
            // that removes this element, so look up the handle again after flushing.
            self.document.TryUpdateDocument();
            el = self.Fetch(id);
            auto* root = el;
            while (root && root != &self.document) root = root->GetParentNode();
            if (!root) return JS_NULL;
            JSValue rect = JS_NewArray(ctx);
            if (JS_IsException(rect)) return rect;
            const float fields[] = {el->GetAbsoluteLeft(), el->GetAbsoluteTop(), el->GetOffsetWidth(), el->GetOffsetHeight()};
            for (uint32_t i = 0; i < 4; ++i)
            {
                if (JS_SetPropertyUint32(ctx, rect, i, JS_NewFloat64(ctx, fields[i])) < 0)
                {
                    JS_FreeValue(ctx, rect);
                    return JS_EXCEPTION;
                }
            }
            return rect;
        }
        else if (cmd == "offsetWidth") return JS_NewFloat64(ctx, el->GetOffsetWidth());
        else if (cmd == "offsetHeight") return JS_NewFloat64(ctx, el->GetOffsetHeight());
        else if (cmd == "offsetLeft") return JS_NewFloat64(ctx, el->GetOffsetLeft());
        else if (cmd == "offsetTop") return JS_NewFloat64(ctx, el->GetOffsetTop());
        else if (cmd == "clientWidth") return JS_NewFloat64(ctx, el->GetClientWidth());
        else if (cmd == "clientHeight") return JS_NewFloat64(ctx, el->GetClientHeight());
        else if (cmd == "scrollWidth") return JS_NewFloat64(ctx, el->GetScrollWidth());
        else if (cmd == "scrollHeight") return JS_NewFloat64(ctx, el->GetScrollHeight());
        else if (cmd == "scrollTop" || cmd == "scrollLeft")
        {
            bool top = cmd == "scrollTop";
            if (argc < 3) return JS_NewFloat64(ctx, top ? el->GetScrollTop() : el->GetScrollLeft());
            if (top) el->SetScrollTop(std::strtof(key.c_str(), nullptr));
            else el->SetScrollLeft(std::strtof(key.c_str(), nullptr));
        }
        else if (cmd == "error" || cmd == "warn") Rml::Log::Message(cmd == "warn" ? Rml::Log::LT_WARNING : Rml::Log::LT_ERROR, "%s", key.c_str());
        return JS_UNDEFINED;
    }
    void Check(JSValue result)
    {
        if (JS_IsException(result))
        {
            JSValue error = JS_GetException(ctx);
            auto message = String(ctx, error);
            JSValue stack = JS_GetPropertyStr(ctx, error, "stack");
            if (JS_IsString(stack)) message += "\n" + String(ctx, stack);
            JS_FreeValue(ctx, stack);
            JS_FreeValue(ctx, error);
            throw std::runtime_error(message);
        }
        JS_FreeValue(ctx, result);
    }
    int Call(const char* name, int count, JSValue* args)
    {
        JSValue global = JS_GetGlobalObject(ctx);
        JSValue function = JS_GetPropertyStr(ctx, global, name);
        JSValue result = JS_Call(ctx, function, global, count, args);
        for (int i=0; i<count; ++i) JS_FreeValue(ctx, args[i]);
        JS_FreeValue(ctx, function);
        JS_FreeValue(ctx, global);
        int32_t stop = 0;
        if (JS_IsNumber(result)) JS_ToInt32(ctx, &stop, result);
        Check(result);
        return stop;
    }
    void ProcessEvent(Rml::Event& event) override
    {
        if (probe.debug) probe.Event("event",event.GetType(),event.GetCurrentElement()->GetId());
        JSValue params = JS_NewObject(ctx);
        for (const auto& [key, value] : event.GetParameters())
        {
            using V = Rml::Variant;
            JSValue js;
            switch (value.GetType())
            {
            case V::STRING: js = JS_NewString(ctx, value.Get<Rml::String>().c_str()); break;
            case V::INT: case V::FLOAT: case V::DOUBLE: case V::UINT:
                js = JS_NewFloat64(ctx, value.Get<double>()); break;
            case V::BOOL: js = JS_NewBool(ctx, value.Get<bool>()); break;
            default: continue;
            }
            JS_SetPropertyStr(ctx, params, key.c_str(), js);
        }
        JSValue args[] = {Wrap(event.GetCurrentElement()), JS_NewString(ctx, event.GetType().c_str()), Wrap(event.GetTargetElement()), params};
        try
        {
            const int stop = Call("__dispatch", 4, args);
            if (stop == 2) event.StopImmediatePropagation();
            else if (stop) event.StopPropagation();
        }
        catch (const std::exception& e) { Rml::Log::Message(Rml::Log::LT_ERROR, "%s", e.what()); }
    }
};

PreviewScript::PreviewScript(FVaCuusScriptDocument& doc, const char* data, int width, int height, PreviewProbe& probe, const char* locale, PreviewMaterials& materials)
{
    if (doc.GetCapturedScripts().empty()) return;
    state = std::make_unique<State>(doc,probe,materials);
    auto* ctx = state->ctx;
    auto bootstrap = std::string("globalThis.__init = ") + Facade;
    state->Check(JS_Eval(ctx, bootstrap.c_str(), bootstrap.size(), "preview.js", JS_EVAL_TYPE_GLOBAL));
    const auto* device = std::getenv("VACUUS_INPUT_DEVICE");
    const auto* edges = std::getenv("VACUUS_INSETS");
    if (!edges) edges = "[]";
    JSValue args[] = {JS_NewCFunction(ctx, State::Op, "op", 2), JS_ParseJSON(ctx, data, std::strlen(data), "models"),
                      JS_NewInt32(ctx, width), JS_NewInt32(ctx, height), JS_NewString(ctx, device ? device : "keyboard"),
                      JS_NewBool(ctx,probe.debug),JS_ParseJSON(ctx,locale,std::strlen(locale),"locale"),
                      JS_ParseJSON(ctx,edges,std::strlen(edges),"insets")};
    state->Call("__init", 8, args);
    for (const auto& source : doc.GetCapturedScripts())
    {
        Rml::String code = source.Content;
        if (!source.bIsInline && !Rml::GetFileInterface()->LoadFile(source.SourcePath, code))
            throw std::runtime_error("Cannot read script " + source.SourcePath);
        if (source.bIsModule) throw std::runtime_error("Bundle module scripts to .js before previewing");
        state->Check(JS_Eval(ctx, code.c_str(), code.size(), source.SourcePath.c_str(), JS_EVAL_TYPE_GLOBAL));
    }
}
PreviewScript::~PreviewScript() = default;

int64_t PreviewScript::HeapBytes() const
{
    if (!state) return 0;
    JSMemoryUsage usage{};
    JS_ComputeMemoryUsage(state->runtime,&usage);
    return usage.memory_used_size;
}

// GPU readback and encoder backpressure must not consume the script's execution budget.
void PreviewScript::ExcludeRenderTime(std::chrono::steady_clock::duration elapsed)
{
    if (state) state->deadline += elapsed;
}

void PreviewScript::Tick(double milliseconds)
{
    if (!state) return;
    JSValue now = JS_NewFloat64(state->ctx, milliseconds);
    state->Call("__step", 1, &now);
    Flush();
}

void PreviewScript::UpdateModel(const char* patch)
{
    if (!state) return;
    JSValue arg = JS_ParseJSON(state->ctx, patch, std::strlen(patch), "model patch");
    if (JS_IsException(arg)) state->Check(arg);
    state->Call("__model", 1, &arg);
    Flush();
}

void PreviewScript::InputDevice(const char* device)
{
    if (!state) return;
    JSValue arg = JS_NewString(state->ctx, device);
    state->Call("__device", 1, &arg);
    Flush();
}

void PreviewScript::Flush()
{
    if (!state) return;
    JSContext* job = nullptr;
    for (int i=0; i<4096; ++i)
    {
        int result = JS_ExecutePendingJob(state->runtime, &job);
        if (!result) return;
        if (result < 0) state->Check(JS_EXCEPTION);
    }
    throw std::runtime_error("Exceeded preview microtask budget");
}
