// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
#pragma once
#include <RmlUi/Core.h>
#include <RmlUi/Core/DataVariable.h>
#include <json-c/json.h>
#include <stdexcept>

// RmlUi can follow a data-for alias into a nested object. Keep each node's
// identity stable until its context is destroyed, even when a value is null.
class PreviewModels
{
    class Definition : public Rml::VariableDefinition
    {
    public:
        explicit Definition(Rml::DataVariableType type) : VariableDefinition(type) {}
        bool Get(void* ptr, Rml::Variant& value) override
        {
            auto* node = static_cast<json_object*>(ptr);
            switch (json_object_get_type(node))
            {
            case json_type_int: value = static_cast<int64_t>(json_object_get_int64(node)); break;
            case json_type_double: value = json_object_get_double(node); break;
            case json_type_boolean: value = bool(json_object_get_boolean(node)); break;
            case json_type_string: value = Rml::String(json_object_get_string(node)); break;
            case json_type_null: value = Rml::String(); break;
            default: return false;
            }
            return true;
        }

        int Size(void* ptr) override
        {
            return Type() == Rml::DataVariableType::Array ? int(json_object_array_length(static_cast<json_object*>(ptr))) : 0;
        }

        Rml::DataVariable Child(void* ptr, const Rml::DataAddressEntry& address) override
        {
            auto* node = static_cast<json_object*>(ptr);
            json_object* child = nullptr;
            if (Type() == Rml::DataVariableType::Array)
            {
                if (address.name == "size") return Rml::MakeLiteralIntVariable(Size(ptr));
                if (address.index < 0 || address.index >= Size(ptr)) return {};
                child = json_object_array_get_idx(node, size_t(address.index));
            }
            else if (Type() != Rml::DataVariableType::Struct || !json_object_object_get_ex(node, address.name.c_str(), &child))
                return {};
            return Variable(child);
        }
    };

    static Rml::DataVariable Variable(json_object* node)
    {
        static Definition object(Rml::DataVariableType::Struct);
        static Definition array(Rml::DataVariableType::Array);
        static Definition scalar(Rml::DataVariableType::Scalar);
        const auto type = json_object_get_type(node);
        return {type == json_type_object ? &object : type == json_type_array ? &array : &scalar, node};
    }

public:
    static void Bind(Rml::Context& context, json_object* models)
    {
        if (!json_object_is_type(models, json_type_object))
            throw std::runtime_error("Expected a JSON object keyed by model name");
        json_object_object_foreach(models, name, model)
        {
            auto binding = context.CreateDataModel(name);
            if (!binding || !json_object_is_type(model, json_type_object))
                throw std::runtime_error(std::string("Invalid model: ") + name);
            json_object_object_foreach(model, key, value)
            {
                if (!binding.BindCustomDataVariable(key, Variable(value)))
                    throw std::runtime_error(std::string("Invalid binding: ") + name + "." + key);
            }
        }
    }
};
