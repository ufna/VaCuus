// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
#pragma once
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/ElementUtilities.h>
#include <json-c/json.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <map>
#include <stdexcept>

class PreviewProbe
{
    using Box = std::array<float, 4>;
    struct Peak
    {
        float magnitude=0.f;
        int axis=0, tick=0;
        std::array<float,3> speeds{};
        void Update(int component,int at,float value,float a,float b,float c)
        {
            if (std::abs(value)>magnitude)
            {
                magnitude=std::abs(value);
                axis=component;
                tick=at;
                speeds={a,b,c};
            }
        }
        void Report(json_object* item,const char* name) const
        {
            auto* p=json_object_new_object();
            json_object_object_add(item,name,p);
            json_object_object_add(p,"value",json_object_new_double(magnitude));
            json_object_object_add(p,"tick",json_object_new_int(tick));
            const char* axes[]={"x","y","width","height"};
            json_object_object_add(p,"axis",json_object_new_string(axes[axis]));
            auto* list=json_object_new_array();
            for(auto v:speeds) json_object_array_add(list,json_object_new_double(v));
            json_object_object_add(p,"velocities",list);
        }
    };
    struct Metrics
    {
        Box low{}, high{}, previous{}, prior{}, transientBox{};
        int priorTick = -1, transientTick = -1, missingTick = -1;
        float transient = 0;
        int consecutive = 0;
        Box speed{}, priorSpeed{};
        Peak acceleration, jerk, movingJerk;
        int samples = 0, changes = 0, worstTick = 0, lastTick = -1;
        int writes = 0, redundant = 0, reads = 0, nodes = 0, textBytes = 0;
        float peak = 0;
    };
    json_object* output;
    json_object* events = nullptr;
    std::map<std::string, Metrics> elements;

    static json_object* Numbers(const Box& box)
    {
        auto* list = json_object_new_array();
        for (auto v : box) json_object_array_add(list, json_object_new_double(v));
        return list;
    }
    static void Number(json_object* o, const char* k, double v)
    {
        json_object_object_add(o, k, json_object_new_double(v));
    }
    Metrics* Get(const Rml::String& id)
    {
        if (elements.size() >= 8192 && !elements.count(id))
            throw std::runtime_error("Profile exceeds 8192 distinct IDs");
        return &elements[id];
    }
    std::pair<int,int> Visit(Rml::Element& node, int depth)
    {
        if (depth > 512) throw std::runtime_error("Profile tree too deep");
        int count = 1, bytes = 0;
        if (auto* text = rmlui_dynamic_cast<Rml::ElementText*>(&node)) bytes = int(text->GetText().size());
        for (int i=0; i<node.GetNumChildren(); ++i)
        {
            auto [children,size] = Visit(*node.GetChild(i),depth+1);
            count += children;
            bytes += size;
        }
        if (node.GetId().empty()) return {count,bytes};
        auto& m = *Get(node.GetId());
        m.nodes = std::max(m.nodes,count);
        m.textBytes = std::max(m.textBytes,bytes);
        Rml::Rectanglef rect{};
        if (!node.IsVisible(true) || !Rml::ElementUtilities::GetBoundingBox(rect,&node,Rml::BoxArea::Border))
            return {count,bytes};
        if (m.lastTick == tick) throw std::runtime_error("Duplicate motion target: "+node.GetId());
        const Box box{rect.Position().x,rect.Position().y,rect.Size().x,rect.Size().y};
        if (!m.samples) m.low = m.high = m.previous = box;
        float delta=0;
        for (int i=0; i<4; ++i)
        {
            m.low[i]=std::min(m.low[i],box[i]);
            m.high[i]=std::max(m.high[i],box[i]);
            delta=std::max(delta,std::abs(m.previous[i]-box[i]));
        }
        // Finite differences on consecutive 60 Hz ticks only. A remount
        // starts a new series. Keep a second peak for a burst between two
        // moving samples so a one-off discrete screen change is not a jerk.
        if (m.samples && m.lastTick==tick-1)
        {
            for(int i=0;i<4;++i)
            {
                const float a=m.priorSpeed[i], b=m.speed[i], c=box[i]-m.previous[i];
                if(m.consecutive>=2) m.acceleration.Update(i,tick,c-b,a,b,c);
                if(m.consecutive>=3)
                {
                    const float jerk=c-2.f*b+a;
                    m.jerk.Update(i,tick,jerk,a,b,c);
                    if (std::abs(a)>=0.5f && std::abs(c)>=0.5f)
                        m.movingJerk.Update(i,tick-1,jerk,a,b,c);
                }
                m.priorSpeed[i]=b;
                m.speed[i]=c;
            }
        }
        else
        {
            m.speed={};
            m.priorSpeed={};
            m.consecutive=0;
        }
        ++m.consecutive;
        // A smooth transition has a direction. A single-frame excursion
        // returns to its starting box on the next tick. Keep only the worst
        // sample per ID so a long audit still takes bounded memory.
        if (visual && m.samples)
        {
            if (m.lastTick==tick-2 && delta<=1.f) m.missingTick=tick-1;
            if (m.samples>=2 && m.lastTick==tick-1 && m.priorTick==tick-2)
            {
                for (int i=0;i<4;++i)
                {
                    const float excursion=std::abs(m.previous[i]-m.prior[i]);
                    if (excursion>m.transient && std::abs(box[i]-m.prior[i])<=1.f)
                    {
                        m.transient=excursion;
                        m.transientTick=tick-1;
                        m.transientBox=m.previous;
                    }
                }
            }
            m.prior=m.previous;
            m.priorTick=m.lastTick;
        }
        if (delta>0) ++m.changes;
        if (delta>m.peak) {m.peak=delta; m.worstTick=tick;}
        ++m.samples;
        m.lastTick=tick;
        m.previous=box;
        return {count,bytes};
    }
public:
    using Clock = std::chrono::steady_clock;
    const bool visual = std::getenv("VACUUS_VISUAL_AUDIT");
    const bool profile = std::getenv("VACUUS_PROFILE");
    const bool active = profile || std::getenv("VACUUS_MOTION");
    const bool debug = std::getenv("VACUUS_DEBUG");
    int tick=0, peakNodes=0;
    double jsMs=0, updateMs=0, paintMs=0;
    explicit PreviewProbe(json_object* report) : output(report)
    {
        if (debug)
        {
            events=json_object_new_array();
            json_object_object_add(output,"debug",events);
        }
    }
    static double Since(Clock::time_point start)
    {
        return std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    }
    void Event(const std::string& kind, const std::string& detail, const std::string& target={})
    {
        if (!events) return;
        if (json_object_array_length(events)>=512)
        {
            json_object_object_add(output,"debugTruncated",json_object_new_boolean(true));
            return;
        }
        auto* item=json_object_new_object();
        json_object_array_add(events,item);
        json_object_object_add(item,"tick",json_object_new_int(tick));
        json_object_object_add(item,"kind",json_object_new_string(kind.c_str()));
        json_object_object_add(item,"message",json_object_new_string(detail.substr(0,2048).c_str()));
        if (!target.empty()) json_object_object_add(item,"id",json_object_new_string(target.c_str()));
    }
    void Access(Rml::Element* el, bool write, bool redundant=false)
    {
        while (el && el->GetId().empty()) el=el->GetParentNode();
        // Keep the native JS callback non-throwing even for documents with unbounded IDs.
        if (!el || (elements.size()>=8192 && !elements.count(el->GetId()))) return;
        auto& m=elements[el->GetId()];
        if (write) ++m.writes; else ++m.reads;
        if (redundant) ++m.redundant;
    }
    void Sample(Rml::Element& node) { peakNodes=std::max(peakNodes,Visit(node,0).first); }
    void Finish(int64_t heap)
    {
        if (!active) return;
        auto* motion=json_object_new_array();
        json_object_object_add(output,"motion",motion);
        for (const auto& [id,m]:elements)
        {
            auto* item=json_object_new_object();
            json_object_array_add(motion,item);
            json_object_object_add(item,"id",json_object_new_string(id.c_str()));
            Box span{};
            for (int i=0;i<4;++i) span[i]=m.high[i]-m.low[i];
            json_object_object_add(item,"range",Numbers(span));
            Number(item,"samples",m.samples);
            Number(item,"boxChanges",m.changes);
            Number(item,"peakStep",m.peak);
            Number(item,"peakTick",m.worstTick);
            m.acceleration.Report(item,"acceleration");
            m.jerk.Report(item,"jerk");
            m.movingJerk.Report(item,"movingJerk");
            if (m.transientTick>=0)
            {
                Number(item,"transientTick",m.transientTick);
                Number(item,"transientShift",m.transient);
                json_object_object_add(item,"transientBox",Numbers(m.transientBox));
            }
            if (m.missingTick>=0) Number(item,"missingTick",m.missingTick);
            if (!profile) continue;
            Number(item,"writes",m.writes);
            Number(item,"redundantWrites",m.redundant);
            Number(item,"geometryReads",m.reads);
            Number(item,"peakSubtreeNodes",m.nodes);
            Number(item,"peakTextBytes",m.textBytes);
        }
        if (!profile) return;
        auto* p=json_object_new_object();
        json_object_object_add(output,"profile",p);
        Number(p,"tickMs",jsMs);
        Number(p,"updateMs",updateMs);
        Number(p,"paintCpuMs",paintMs);
        Number(p,"peakNodes",peakNodes);
        Number(p,"jsHeapBytes",double(heap));
    }
};
