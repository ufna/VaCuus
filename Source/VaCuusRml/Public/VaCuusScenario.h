// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
#pragma once
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/ElementUtilities.h>
#include <RmlUi/Core/Input.h>
#include <RmlUi/Core/ElementDocument.h>
#include <cmath>

namespace VaCuusScenario
{
inline void Text(Rml::Element& node, Rml::String& out)
{
    if (node.GetAttribute<Rml::String>("type","")=="password") return;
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

inline bool Drag(Rml::Context& context, Rml::ElementDocument& document, const Rml::String& from, const Rml::String& to)
{
    auto centre = [&](const Rml::String& id, Rml::Vector2i& point) {
        Rml::Rectanglef box{};
        auto* node = document.GetElementById(id);
        if (!Visible(node,context,box) || node->HasAttribute("disabled")) return false;
        const auto middle = box.Position() + box.Size() * 0.5f;
        point = {int(std::floor(middle.x)),int(std::floor(middle.y))};
        auto* hit = context.GetElementAtPoint({float(point.x),float(point.y)});
        while (hit && hit != node) hit = hit->GetParentNode();
        return hit != nullptr;
    };
    Rml::Vector2i a{}, b{};
    if (!centre(from,a) || !centre(to,b)) return false;
    context.ProcessMouseMove(a.x,a.y,0);
    context.Update();
    if (!centre(from,a) || !centre(to,b)) return false;
    context.ProcessMouseButtonDown(0,0);
    for (int i = 1; i <= 8; ++i)
        context.ProcessMouseMove(a.x+(b.x-a.x)*i/8,a.y+(b.y-a.y)*i/8,0);
    context.ProcessMouseButtonUp(0,0);
    return true;
}

inline bool Key(Rml::Context& context, const std::string& name)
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
    if (key==KI_UNKNOWN) return false;
    const int modifiers = name == "shift+tab" ? KM_SHIFT : 0;
    context.ProcessKeyDown(key, modifiers);
    context.ProcessKeyUp(key, modifiers);
    return true;
}

}
