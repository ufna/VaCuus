// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
#pragma once
#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/ElementText.h>
#include <json-c/json.h>
#include <algorithm>
#include <cmath>
#include <deque>
#include <vector>

namespace PreviewAudit
{
inline void AddMetrics(json_object* entry, Rml::Element& node)
{
    const auto& values = node.GetComputedValues();
    auto rgba = [entry](const char* name, Rml::Colourb color) {
        auto* channels = json_object_new_array();
        for (auto v : {color.red, color.green, color.blue, color.alpha})
            json_object_array_add(channels,json_object_new_int(v));
        json_object_object_add(entry,name,channels);
    };
    rgba("foreground",values.color());
    rgba("background",values.background_color());
    json_object_object_add(entry,"opacity",json_object_new_double(values.opacity()));
    if (values.has_decorator()) json_object_object_add(entry,"decorated",json_object_new_boolean(true));
    if (node.HasAttribute("data-layout-ignore"))
        json_object_object_add(entry,"ignoreLayout",json_object_new_boolean(true));
    using Overflow = Rml::Style::Overflow;
    auto axis = [entry](const char* key, Overflow mode, float delta){
        if (mode == Overflow::Auto || mode == Overflow::Scroll)
            json_object_object_add(entry,key,json_object_new_string("scroll"));
        else if (mode == Overflow::Hidden)
            json_object_object_add(entry,key,json_object_new_double(std::max(delta,0.f)));
    };
    axis("clipX",values.overflow_x(),node.GetScrollWidth()-node.GetClientWidth());
    axis("clipY",values.overflow_y(),node.GetScrollHeight()-node.GetClientHeight());
}

// Modify only resolved text at capture time. Parsing the RML again would
// reinterpret markup, user strings and bindings, and lose the live state.
inline void Pseudo(Rml::Element& node)
{
    if (node.HasAttribute("data-noloc") || node.GetTagName()=="input" || node.GetTagName()=="textarea") return;
    if (auto* text = rmlui_dynamic_cast<Rml::ElementText*>(&node))
    {
        const auto& original=text->GetText();
        const auto first=original.find_first_not_of(" \n\t\r");
        const auto last=original.find_last_not_of(" \n\t\r");
        if (first==std::string::npos) return;
        auto content=original.substr(first,last-first+1);
        size_t letters=0;
        for (auto c: content) if ((c&0xc0)!=0x80) ++letters;
        text->SetText(original.substr(0, first) + "[" + content + Rml::String((letters+2)/3,'~') + "]" + original.substr(last+1));
        return;
    }
    for (int i=0; i<node.GetNumChildren(); ++i) Pseudo(*node.GetChild(i));
}

// This intentionally counts large alternating luminance steps, not individual
// animation keyframes. A monotone fade cannot count as a series of flashes.
class FlashCheck
{
    std::vector<unsigned char> Previous;
    std::deque<int> Transitions;
    int Direction = 0;
public:
    int Peak = 0;
    int PeakTick = 0;
    void Sample(const std::vector<unsigned char>& pixels, int tick)
    {
        int brighter=0, darker=0;
        const size_t count=pixels.size()/4;
        if (Previous.empty()) Previous.resize(count);
        for (size_t i=0; i<count; ++i)
        {
            const auto* rgb=&pixels[i*4];
            const int luma=(54*rgb[0] + 183*rgb[1] + 19*rgb[2]) >> 8;
            const int delta=luma-Previous[i];
            brighter += delta >= 48;
            darker += delta <= -48;
            Previous[i]=static_cast<unsigned char>(luma);
        }
        const int next=brighter>=darker ? 1 : -1;
        if (!tick || next==Direction || size_t(std::max(brighter,darker))*4<count) return;
        Direction=next;
        Transitions.push_back(tick);
        while (Transitions.front()<=tick-60) Transitions.pop_front();
        if (int(Transitions.size())>Peak)
        {
            Peak=int(Transitions.size());
            PeakTick=tick;
        }
    }
};
}
