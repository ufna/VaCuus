// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
#pragma once
#include <RmlUi/Core.h>
#include <RmlUi/Core/DataVariable.h>
#include <json-c/json.h>
#include <stdexcept>
#include <map>

// RmlUi can follow a data-for alias into a nested object. Keep each node's
// identity stable until its context is destroyed, even when a value is null.
class PreviewModels
{
    // Bound variables retain a stable address. Nested addresses are resolved
    // through the current top-level JSON value when a field becomes dirty.
    struct Slot { json_object* value; };
    std::map<std::string,std::map<std::string,Slot>> roots;
    class Definition : public Rml::VariableDefinition
    {
    public:
        bool root;
        explicit Definition(Rml::DataVariableType type, bool isRoot=false) : VariableDefinition(type), root(isRoot) {}
        json_object* Resolve(void* ptr) const
        {
            return root ? static_cast<Slot*>(ptr)->value : static_cast<json_object*>(ptr);
        }
        bool Get(void* ptr, Rml::Variant& value) override
        {
            auto* node = Resolve(ptr);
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
            return Type() == Rml::DataVariableType::Array ? int(json_object_array_length(Resolve(ptr))) : 0;
        }

        Rml::DataVariable Child(void* ptr, const Rml::DataAddressEntry& address) override
        {
            auto* node = Resolve(ptr);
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

    static Rml::DataVariableType Shape(json_object* node)
    {
        const auto type=json_object_get_type(node);
        return type==json_type_object ? Rml::DataVariableType::Struct :
            type==json_type_array ? Rml::DataVariableType::Array : Rml::DataVariableType::Scalar;
    }

    static Rml::DataVariable Variable(json_object* node, Slot* slot=nullptr)
    {
        static Definition object(Rml::DataVariableType::Struct);
        static Definition array(Rml::DataVariableType::Array);
        static Definition scalar(Rml::DataVariableType::Scalar);
        static Definition rootObject(Rml::DataVariableType::Struct,true);
        static Definition rootArray(Rml::DataVariableType::Array,true);
        static Definition rootScalar(Rml::DataVariableType::Scalar,true);
        const auto type = Shape(node);
        if (slot)
            return {type==Rml::DataVariableType::Struct ? &rootObject : type==Rml::DataVariableType::Array ? &rootArray : &rootScalar, slot};
        return {type==Rml::DataVariableType::Struct ? &object : type==Rml::DataVariableType::Array ? &array : &scalar, node};
    }

public:
    void Bind(Rml::Context& context, json_object* models)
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
                auto& slot=roots[name][key];
                slot.value=value;
                if (!binding.BindCustomDataVariable(key, Variable(value,&slot)))
                    throw std::runtime_error(std::string("Invalid binding: ") + name + "." + key);
            }
        }
    }

    void Update(Rml::Context& context, const std::string& name, json_object* values)
    {
        auto model=roots.find(name);
        if (model==roots.end() || !json_object_is_type(values,json_type_object))
            throw std::runtime_error("Unknown or invalid model "+name);
        // Reject the whole change before notifying any observer.
        json_object_object_foreach(values, key, value)
        {
            auto slot=model->second.find(key);
            if (slot==model->second.end()) throw std::runtime_error("Unknown model field "+name+"."+key);
            if (Shape(slot->second.value)!=Shape(value)) throw std::runtime_error("Changed model shape "+name+"."+key);
        }
        auto handle=context.GetDataModel(name).GetModelHandle();
        json_object_object_foreach(values, field, next)
        {
            model->second.at(field).value=next;
            handle.DirtyVariable(field);
        }
    }
};
