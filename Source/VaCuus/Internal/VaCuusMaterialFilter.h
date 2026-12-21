// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include <RmlUi/Core/CompiledFilterShader.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Filter.h>
#include <RmlUi/Core/PropertyDefinition.h>
#include <RmlUi/Core/PropertyDictionary.h>
#include <RmlUi/Core/RenderManager.h>

namespace VaCuusMaterialFilter
{
// Share the parser with Preview. Resolving a key belongs to each renderer.
class FFilter final : public Rml::Filter
{
public:
	explicit FFilter(const Rml::String& InKey) : Key(InKey) {}

	Rml::CompiledFilter CompileFilter(Rml::Element* Element) const override
	{
		return Element->GetRenderManager()->CompileFilter("material", Rml::Dictionary{{"key", Rml::Variant(Key)}});
	}

private:
	Rml::String Key;
};

class FInstancer final : public Rml::FilterInstancer
{
public:
	FInstancer()
	{
		KeyId = RegisterProperty("key", "").AddParser("string").GetId();
		RegisterShorthand("filter", "key", Rml::ShorthandType::FallThrough);
	}

	Rml::SharedPtr<Rml::Filter> InstanceFilter(const Rml::String&, const Rml::PropertyDictionary& Properties) override
	{
		const Rml::Property* Property = Properties.GetProperty(KeyId);
		if (!Property)
		{
			return nullptr;
		}
		const Rml::String Key = Property->Get<Rml::String>();
		if (Key.empty() || Key.find_first_of(" ,()\t\r\n") != Rml::String::npos)
		{
			return nullptr;
		}
		return Rml::MakeShared<FFilter>(Key);
	}

private:
	Rml::PropertyId KeyId;
};
} // namespace VaCuusMaterialFilter
