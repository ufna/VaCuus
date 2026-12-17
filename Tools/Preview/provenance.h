// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
#pragma once
#include <RmlUi/Core.h>
#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/PropertiesIteratorView.h>
#include <json-c/json.h>
#include <cstdio>
#include <map>

namespace PreviewStyles
{
inline void String(json_object* object, const char* key, const Rml::String& text)
{
    json_object_object_add(object, key, json_object_new_string_len(text.data(), int(text.size())));
}

inline void Computed(json_object* item, Rml::Element& node, Rml::PropertyId id)
{
    using Id = Rml::PropertyId;
    const auto& values = node.GetComputedValues();
    auto pixels = [item](float value) {
        char buffer[48];
        std::snprintf(buffer, sizeof(buffer), "%.7gpx", double(value));
        String(item, "computed", buffer);
    };
    switch (id)
    {
    case Id::FontSize: pixels(values.font_size()); break;
    case Id::LineHeight: pixels(values.line_height().value); break;
    case Id::LetterSpacing: pixels(values.letter_spacing()); break;
    case Id::Width:
    case Id::Height:
        if (node.IsVisible(true))
        {
            const auto area = values.box_sizing() == Rml::Style::BoxSizing::BorderBox ? Rml::BoxArea::Border : Rml::BoxArea::Content;
            const auto size = node.GetBox().GetSize(area);
            pixels(id == Id::Width ? size.x : size.y);
        }
        break;
    case Id::Color:
    case Id::BackgroundColor:
    {
        const auto color = id == Id::Color ? values.color() : values.background_color();
        char buffer[10];
        std::snprintf(buffer, sizeof(buffer), "#%02x%02x%02x%02x",
            unsigned(color.red), unsigned(color.green), unsigned(color.blue), unsigned(color.alpha));
        String(item, "computed", buffer);
        break;
    }
    default: break;
    }
}
} // namespace PreviewStyles

inline void AddProvenance(json_object* entry, Rml::Element& node)
{
    using Spec = Rml::StyleSheetSpecification;
    using PreviewStyles::String;
    std::map<Rml::String, json_object*> winners;
    // The debugger uses this filter to match inherited declarations to their actual
    // owner (ElementInfo.cpp:621). Keep the nearest match for shared rule objects.
    for (auto* owner = &node; owner; owner = owner->GetParentNode())
    {
        for (auto it = owner->IterateLocalProperties(owner == &node ? nullptr : &node); !it.AtEnd(); ++it)
        {
            const auto [name, declaration] = *it;
            auto emit = [&](const Rml::String& property, Rml::PropertyId id) {
                if (winners.contains(property)) return;
                const auto specified = declaration.ToString();
                // Unused custom properties may intentionally reference unavailable variables.
                // Resolving those merely to inspect the cascade would create new diagnostics.
                const auto* resolved = id == Rml::PropertyId::Invalid ? nullptr : node.GetProperty(id);
                const auto value = resolved ? resolved->ToString() : specified;
                auto* item = json_object_new_object();
                winners.emplace(property, item);
                String(item, "property", property);
                String(item, "value", value);
                if (specified != value) String(item, "specified", specified);
                if (property != name) String(item, "shorthand", name);
                json_object_object_add(item, "inherited", json_object_new_boolean(owner != &node));
                if (owner != &node && !owner->GetId().empty()) String(item, "inheritedFrom", owner->GetId());
                const auto& source = declaration.source;
                String(item, "origin", source ? "rule" : "inline");
                if (source)
                {
                    if (!source->path.empty()) String(item, "source", source->path);
                    if (source->line_number > 0) json_object_object_add(item, "line", json_object_new_int(source->line_number));
                    if (!source->rule_name.empty()) String(item, "selector", source->rule_name);
                }
                PreviewStyles::Computed(item, node, id);
            };
            const auto shorthand = Spec::GetShorthandId(name);
            if (shorthand == Rml::ShorthandId::Invalid)
                emit(name, Spec::GetPropertyId(name));
            else
            {
                // A var() shorthand is iterated once. A later longhand can override
                // just one side, so only expand the placeholders it still owns.
                for (const auto id : Spec::GetShorthandUnderlyingProperties(shorthand))
                {
                    const auto* p = owner->GetLocalProperty(id);
                    if (p && p->unit == Rml::Unit::SHORTHAND_PLACEHOLDER && p->Get<int>() == int(shorthand))
                        emit(Spec::GetPropertyName(id), id);
                }
            }
        }
    }
    auto* styles = json_object_new_array();
    json_object_object_add(entry, "styles", styles);
    for (const auto& pair : winners) json_object_array_add(styles, pair.second);
}
