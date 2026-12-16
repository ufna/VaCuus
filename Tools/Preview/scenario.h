// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
#pragma once
#include "script.h"
#include "VaCuusScenario.h"
#include <RmlUi/Core.h>
#include <RmlUi/Core/Elements/ElementFormControl.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/ElementUtilities.h>
#include <json-c/json.h>
#include <cmath>
#include <stdexcept>

namespace Scenario
{
inline json_object* Get(json_object* object, const char* field)
{
    return json_object_object_get(object, field);
}

using VaCuusScenario::Text;
using VaCuusScenario::Visible;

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
