// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
#pragma once
#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/ElementText.h>
#include <json-c/json.h>
#include <algorithm>
#include <cmath>
#include <deque>
#include <vector>
#include <array>
#include <cstdint>
#include <stdexcept>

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
    if (node.GetContext() && node.GetContext()->GetFocusElement()==&node)
        json_object_object_add(entry,"ownsFocus",json_object_new_boolean(true));
    if (node.HasAttribute("data-explore-ignore"))
        json_object_object_add(entry,"exploreIgnore",json_object_new_boolean(true));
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

// Measure contribution to the actual frame, including occlusion and clipping.
// Repaint the same tick with just the leaf images hidden. Visibility keeps their
// layout boxes in place. The normal screenshot has already been saved.
class ImageProbe
{
    struct Target { Rml::Element* node; json_object* entry; int x0, y0, x1, y1; };
    std::vector<Target> targets;
    int width, height;
public:
    ImageProbe(int w, int h) : width(w), height(h) {}
    void Add(Rml::Element& node, json_object* entry, bool visible, Rml::Vector2f pos, Rml::Vector2f size)
    {
        if (node.HasAttribute("data-audit-ignore"))
            json_object_object_add(entry,"ignoreAudit",json_object_new_boolean(true));
        if (node.HasAttribute("data-audit-allow-repeat"))
            json_object_object_add(entry,"allowRepeat",json_object_new_boolean(true));
        if (node.GetTagName()!="img" && node.GetTagName()!="svg") return;
        const auto src=node.GetAttribute<Rml::String>("src","");
        json_object_object_add(entry,"src",json_object_new_string(src.c_str()));
        json_object_object_add(entry,"paintVisible",json_object_new_boolean(node.IsVisible(true)));
        if (!visible || node.GetNumChildren() || size.x<=0 || size.y<=0) return;
        auto edge=[](float v,int limit) {
            return std::isfinite(v) ? int(std::clamp(v,0.f,float(limit))) : 0;
        };
        Target target{&node,entry,edge(std::floor(pos.x),width),edge(std::floor(pos.y),height),
            edge(std::ceil(pos.x+size.x),width),edge(std::ceil(pos.y+size.y),height)};
        if (target.x1>target.x0 && target.y1>target.y0) targets.push_back(target);
    }
    template<class Read,class Paint>
    void Measure(Read read, Paint repaint)
    {
        if (targets.empty()) return;
        if (targets.size()>4096) throw std::runtime_error("Visual audit exceeds 4096 visible images");
        // A transparent icon over a painted background must not be credited
        // for its backdrop. Only hide disjoint target boxes in the same pass.
        std::vector<std::vector<Target>> groups;
        for (const auto& t:targets)
        {
            auto overlaps=[&](const Target& b){
                return t.x0<b.x1 && t.x1>b.x0 && t.y0<b.y1 && t.y1>b.y0;
            };
            auto g=std::find_if(groups.begin(),groups.end(),[&](const auto& group) {
                return std::none_of(group.begin(),group.end(),overlaps);
            });
            if (g==groups.end()) groups.push_back({t});
            else g->push_back(t);
        }
        if (groups.size()>16) throw std::runtime_error("Visual audit exceeds 16 overlapping image passes");
        const auto before=read();
        size_t examined=0;
        for (const auto& group:groups)
        {
            for (const auto& t:group) t.node->SetProperty("visibility","hidden");
            repaint();
            const auto after=read();
            for (const auto& t:group)
            {
                t.node->SetProperty("visibility","visible");
                const int w=t.x1-t.x0, h=t.y1-t.y0;
                examined+=size_t(w)*h;
                if (examined>128u*1024*1024) throw std::runtime_error("Visual audit exceeds 128 Mi image pixels");
                int ink=0;
                std::array<uint64_t,3> rgb{};
                // A compact occupancy mask also catches the same asset copied
                // under different source names. It is not a hash of the URL.
                std::array<uint32_t,32> mask{};
                for (int y=t.y0;y<t.y1;++y)
                    for (int x=t.x0;x<t.x1;++x)
                    {
                        const auto i=4*(size_t(height-1-y)*width+x);
                        bool changed=false;
                        for (int c=0;c<4;++c)
                            changed |= std::abs(int(before[i+c])-int(after[i+c]))>2;
                        if (changed)
                        {
                            mask[(y-t.y0)*32/h] |= uint32_t(1)<<((x-t.x0)*32/w);
                            for (int c=0;c<3;++c) rgb[c]+=before[i+c];
                            ++ink;
                        }
                    }
                json_object_object_add(t.entry,"inkPixels",json_object_new_int(ink));
                auto* color=json_object_new_array();
                for (auto v:rgb) json_object_array_add(color,json_object_new_int(ink ? int(v/ink) : 0));
                json_object_object_add(t.entry,"inkColor",color);
                auto* signature=json_object_new_array();
                for (auto line:mask) json_object_array_add(signature,json_object_new_int64(line));
                json_object_object_add(t.entry,"inkMask",signature);
            }
        }
    }
};

// Modify only resolved text at capture time. Parsing the RML again would
// reinterpret markup, user strings and bindings, and lose the live state.
inline void Pseudo(Rml::Element& node, const std::string& stress={})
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
        Rml::String replacement;
        if (stress=="long") replacement=content+" "+content;
        else if (stress=="rtl") replacement="\xd8\xa7\xd8\xae\xd8\xaa\xd8\xa8\xd8\xa7\xd8\xb1 "+content;
        else if (stress=="cjk")
        {
            // Simulate dense ideographic labels at around half the source
            // character count. This also probes the actual fallback fonts.
            for(size_t n=0;n<letters;n+=8) replacement+="\xe8\xbf\x9c\xe5\xbe\x81\xe8\xa3\x9c\xe7\xb5\xa6";
        }
        else replacement="["+content+Rml::String((letters+2)/3,'~')+"]";
        text->SetText(original.substr(0, first)+replacement+original.substr(last+1));
        return;
    }
    for (int i=0; i<node.GetNumChildren(); ++i) Pseudo(*node.GetChild(i),stress);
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
