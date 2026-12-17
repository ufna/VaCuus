// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
#pragma once
#include "script.h"
#include "model.h"
#include "VaCuusScenario.h"
#include <RmlUi/Core.h>
#include <RmlUi/Core/Elements/ElementFormControl.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/ElementUtilities.h>
#include <json-c/json.h>
#include <cmath>
#include <string_view>
#include <cstdlib>
#include <stdexcept>

namespace Scenario
{
inline json_object* Get(json_object* object, const char* field)
{
    return json_object_object_get(object, field);
}

using VaCuusScenario::Text;
using VaCuusScenario::Visible;

// Record named, public state at interaction boundaries. Form values and
// protected subtrees are deliberately absent from the generated oracle.
class Observations
{
    json_object* frames = nullptr;
    int samples = 0;
    void Visit(Rml::Element& node, Rml::Context& context, json_object* state)
    {
        if (node.HasAttribute("data-record-ignore") ||
            node.GetAttribute<Rml::String>("type","")=="password") return;
        const auto& id = node.GetId();
        if (!id.empty())
        {
            if (++samples>32768) throw std::runtime_error("Too many recorded elements. Reduce scenario length.");
            if (Get(state,id.c_str())) throw std::runtime_error("Duplicate observed ID "+id);
            auto* item=json_object_new_object();
            json_object_object_add(state,id.c_str(),item);
            Rml::Rectanglef box{};
            const bool visible = Visible(&node,context,box);
            json_object_object_add(item,"visible",json_object_new_boolean(visible));
            if (visible)
            {
                json_object_object_add(item,"focused",json_object_new_boolean(context.GetFocusElement()==&node));
                json_object_object_add(item,"disabled",json_object_new_boolean(node.HasAttribute("disabled")));
                const auto classes=node.GetClassNames();
                if (classes.size()<=256) json_object_object_add(item,"class",json_object_new_string(classes.c_str()));
                // Text on containers can include secrets in descendant fields.
                // Keep only direct display text, never an editor's value.
                if (node.GetNumChildren()==1 && !rmlui_dynamic_cast<Rml::ElementFormControl*>(&node))
                    if (auto* text=rmlui_dynamic_cast<Rml::ElementText*>(node.GetChild(0));
                        text && text->GetText().size()<=512)
                        json_object_object_add(item,"text",json_object_new_string(text->GetText().c_str()));
            }
        }
        for (int i=0;i<node.GetNumChildren();++i) Visit(*node.GetChild(i),context,state);
    }
public:
    explicit Observations(json_object* report)
    {
        if (!std::getenv("VACUUS_OBSERVE")) return;
        frames=json_object_new_array();
        json_object_object_add(report,"observations",frames);
    }
    void Sample(Rml::Element& node,Rml::Context& context,int tick,int beforeStep)
    {
        if (!frames) return;
        auto* frame=json_object_new_object();
        json_object_array_add(frames,frame);
        json_object_object_add(frame,"tick",json_object_new_int(tick));
        json_object_object_add(frame,"before",json_object_new_int(beforeStep));
        auto* state=json_object_new_object();
        json_object_object_add(frame,"state",state);
        Visit(node,context,state);
    }
};

// Consecutive model operations from one game pulse are a single UI
// update. Every listener must observe the same values across all models.
inline void UpdateModels(json_object* actions, size_t& cursor, json_object* trace,
    Rml::Context& context, PreviewScript& scripts, PreviewModels& bindings)
{
    std::unique_ptr<json_object, decltype(&json_object_put)> patches(json_object_new_array(),json_object_put);
    auto* first=json_object_array_get_idx(actions,cursor);
    int expected=json_object_get_int(json_object_object_get(first,"step"));
    while(cursor<json_object_array_length(actions))
    {
        auto* action=json_object_array_get_idx(actions,cursor);
        if (std::string_view(json_object_get_string(Get(action,"op")))!="model" ||
            json_object_get_int(Get(action,"step"))!=expected) break;
        auto* arg=Get(action,"arg");
        const std::string name=json_object_get_string(Get(arg,"name"));
        bindings.Update(context,name,Get(arg,"values"));
        json_object_array_add(patches.get(),json_object_get(arg));
        auto* entry=json_object_new_object();
        json_object_array_add(trace,entry);
        for(auto* key:{"step","tick","op"}) json_object_object_add(entry,key,json_object_get(Get(action,key)));
        json_object_object_add(entry,"model",json_object_new_string(name.c_str()));
        ++cursor;
        ++expected;
    }
    scripts.UpdateModel(json_object_to_json_string(patches.get()));
    context.Update();
}

inline void Run(json_object* action, json_object* trace, Rml::Context& context, Rml::ElementDocument& document, PreviewScript& scripts)
{
    const std::string op = json_object_get_string(Get(action, "op"));
    auto* arg = Get(action, "arg");
    auto* entry = json_object_new_object();
    json_object_array_add(trace, entry);
    for (auto* key : {"step", "tick", "op"}) json_object_object_add(entry,key,json_object_get(Get(action,key)));
    Rml::Rectanglef box{};
    if (op == "expect")
    {
        json_object_object_add(entry, "expect", json_object_get(arg));
        auto* node = document.GetElementById(json_object_get_string(Get(arg,"id")));
        auto* actual = json_object_new_object();
        json_object_object_add(entry, "actual", actual);
        json_object_object_add(actual,"exists",json_object_new_boolean(node!=nullptr));
        json_object_object_add(actual,"visible",json_object_new_boolean(Visible(node,context,box)));
        if (!node) return;
        json_object_object_add(actual,"focused",json_object_new_boolean(context.GetFocusElement()==node));
        json_object_object_add(actual,"disabled",json_object_new_boolean(node->HasAttribute("disabled")));
        json_object_object_add(actual,"class",json_object_new_string(node->GetClassNames().c_str()));
        Rml::String contents;
        Text(*node, contents);
        json_object_object_add(actual,"text",json_object_new_string(contents.c_str()));
        if (auto* form = rmlui_dynamic_cast<Rml::ElementFormControl*>(node);
            form && node->GetAttribute<Rml::String>("type","")!="password")
            json_object_object_add(actual,"value",json_object_new_string(form->GetValue().c_str()));
        return;
    }
    const std::string value = json_object_get_string(arg);
    if (op=="drag")
    {
        if (!VaCuusScenario::Drag(context,document,json_object_get_string(Get(arg,"from")),json_object_get_string(Get(arg,"to"))))
            throw std::runtime_error("Drag target unavailable");
    }
    else if (op=="key")
    {
        if (value=="back")
        {
            if (auto* focus=context.GetFocusElement(); focus && focus->DispatchEvent("vacuusback", {}))
                document.Focus();
        }
        else if (!VaCuusScenario::Key(context, value)) throw std::runtime_error("Unknown scenario key: " + value);
    }
    else if (op=="device") scripts.InputDevice(value.c_str());
    else if (op=="text")
    {
        if (!context.GetFocusElement()) throw std::runtime_error("No focused element for text input");
        context.ProcessTextInput(value);
    }
    else
    {
        auto* node = document.GetElementById(value);
        if (!node || node->HasAttribute("disabled") || !Visible(node,context,box))
            throw std::runtime_error("Unavailable scenario target: " + value);
        if (op=="activate") node->Click();
        else if (op=="focus")
        {
            if (!node->Focus(true)) throw std::runtime_error("Cannot focus " + value);
        }
        else
        {
            // Moving onto an element can trigger a handler that removes or covers it.
            auto middle = box.Position() + box.Size() * 0.5f;
            int x = int(std::floor(middle.x)), y = int(std::floor(middle.y));
            context.ProcessMouseMove(x,y,0);
            scripts.Flush();
            context.Update();
            node = document.GetElementById(value);
            auto* hit = context.GetElementAtPoint({float(x),float(y)});
            while (hit && hit!=node) hit=hit->GetParentNode();
            if (!hit || hit->HasAttribute("disabled")) throw std::runtime_error("Pointer cannot reach " + value);
            if (op=="click")
            {
                context.ProcessMouseButtonDown(0,0);
                context.ProcessMouseButtonUp(0,0);
            }
        }
    }
    scripts.Flush();
    context.Update();
    if (auto* focus=context.GetFocusElement())
        json_object_object_add(entry,"focus",json_object_new_string(focus->GetId().c_str()));
}
}
