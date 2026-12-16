// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
#pragma once
#include "script.h"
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

inline void Text(Rml::Element& node, Rml::String& out)
{
    if (auto* t = rmlui_dynamic_cast<Rml::ElementText*>(&node)) out += t->GetText();
    for (int i = 0; i < node.GetNumChildren(); ++i) Text(*node.GetChild(i), out);
}

inline bool Visible(Rml::Element* node, Rml::Context& context, Rml::Rectanglef& box)
{
    if (!node || !node->IsVisible(true) || !Rml::ElementUtilities::GetBoundingBox(box,node,Rml::BoxArea::Border))
        return false;
    const auto origin = box.Position();
    const auto size = box.Size();
    const auto viewport = context.GetDimensions();
    return size.x > 0 && size.y > 0 && origin.x < viewport.x && origin.y < viewport.y &&
        origin.x + size.x > 0 && origin.y + size.y > 0;
}

inline void Key(Rml::Context& context, const std::string& name)
{
    using namespace Rml::Input;
    static const std::pair<const char*,KeyIdentifier> Keys[] = {
        {"tab",KI_TAB}, {"shift+tab",KI_TAB}, {"enter",KI_RETURN}, {"escape",KI_ESCAPE},
        {"left",KI_LEFT}, {"right",KI_RIGHT}, {"up",KI_UP}, {"down",KI_DOWN}, {"space",KI_SPACE},
        {"backspace",KI_BACK}, {"delete",KI_DELETE}, {"home",KI_HOME}, {"end",KI_END},
        {"pageup",KI_PRIOR}, {"pagedown",KI_NEXT}
    };
    KeyIdentifier key = KI_UNKNOWN;
    for (const auto& pair : Keys) if (name == pair.first) key = pair.second;
    if (name.size()==1 && name[0]>='a' && name[0]<='z') key = KeyIdentifier(KI_A + (name[0]-'a'));
    if (name.size()==1 && name[0]>='0' && name[0]<='9') key = KeyIdentifier(KI_0 + (name[0]-'0'));
    if (key==KI_UNKNOWN) throw std::runtime_error("Unknown scenario key: " + name);
    const int modifiers = name == "shift+tab" ? KM_SHIFT : 0;
    context.ProcessKeyDown(key, modifiers);
    context.ProcessKeyUp(key, modifiers);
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
    if (op=="key") Key(context, value);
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
