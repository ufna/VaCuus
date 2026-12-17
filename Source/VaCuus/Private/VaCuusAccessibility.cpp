// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusAccessibility.h"
#include "VaCuusRmlCasts.h"
#include "VaCuusUIThread.h"
#include <RmlUi/Core.h>
#include <RmlUi/Core/Elements/ElementFormControl.h>
#include <RmlUi/Core/ElementUtilities.h>

namespace VaCuusAccessibility
{
using ERole = EVaCuusAccessibleRole;

static FString Attribute(Rml::Element& Element, const char* Key)
{
	const Rml::String Value = Element.GetAttribute<Rml::String>(Key, "");
	return FString(UTF8_TO_TCHAR(Value.c_str())).TrimStartAndEnd();
}

static bool Hidden(Rml::Element& Element)
{
	return !Element.IsVisible() || Attribute(Element, "aria-hidden").Equals(TEXT("true"), ESearchCase::IgnoreCase);
}

static bool Disabled(Rml::Element& Element)
{
	return Element.HasAttribute("disabled") || Element.IsPseudoClassSet("disabled") ||
		Attribute(Element, "aria-disabled").Equals(TEXT("true"), ESearchCase::IgnoreCase);
}

static void AppendName(FString& Result, const FString& Part)
{
	if (Part.IsEmpty()) return;
	if (!Result.IsEmpty()) Result.AppendChar(TEXT(' '));
	Result.Append(Part);
}

static void ReadText(Rml::Element& Element, FString& Result)
{
	// Form contents are values, including passwords. Never substitute them for a label.
	if (Hidden(Element) || VaCuusCastFormControl(Element)) return;
	if (auto* Text = VaCuusCastText(Element))
	{
		const auto Decoded = Rml::StringUtilities::DecodeRml(Text->GetText());
		AppendName(Result, FString(UTF8_TO_TCHAR(Decoded.c_str())).TrimStartAndEnd());
		return;
	}
	if (Element.GetTagName() == "img")
		AppendName(Result, Attribute(Element, "alt"));
	for (int32 I = 0; I < Element.GetNumChildren(); ++I)
		ReadText(*Element.GetChild(I), Result);
}

static TOptional<ERole> RoleOf(Rml::Element& Element)
{
	const auto& Tag = Element.GetTagName();
	const auto Role = Element.GetAttribute<Rml::String>("role", "");
	if (Role == "none" || Role == "presentation") return {};
	if (Role == "button" || Tag == "button") return ERole::Button;
	if (Role == "checkbox" || Role == "radio" || Role == "switch") return ERole::CheckBox;
	if (Role == "link" || Tag == "a") return ERole::Link;
	if (Role == "img" || Tag == "img") return ERole::Image;
	if (Role == "slider") return ERole::Slider;
	if (Role == "combobox" || Tag == "select") return ERole::ComboBox;
	if (Role == "textbox" || Tag == "textarea") return ERole::Edit;
	if (Tag == "input")
	{
		const auto Type = Element.GetAttribute<Rml::String>("type", "text");
		if (Type == "button" || Type == "submit") return ERole::Button;
		if (Type == "checkbox" || Type == "radio") return ERole::CheckBox;
		if (Type == "range") return ERole::Slider;
		return ERole::Edit;
	}
	if (VaCuusCastText(Element) || Role == "heading" || Element.HasAttribute("aria-label") || Element.HasAttribute("aria-labelledby"))
		return ERole::Text;
	return {};
}

void FCollector::BeginDocument(Rml::ElementDocument& Document)
{
	check(FVaCuusUIThread::IsInUIThread());
	Labels.Reset();
	Rml::ElementList Found;
	Document.GetElementsByTagName(Found, "label");
	for (Rml::Element* Label : Found)
	{
		const FString For = Attribute(*Label, "for");
		if (!For.IsEmpty()) ReadText(*Label, Labels.FindOrAdd(For));
	}
}

bool FCollector::Collect(Rml::Element& Element, FIntRect Bounds, const FIntRect& Clip, FVaCuusInteractiveSnapshot& Snapshot)
{
	if (Hidden(Element)) return false;
	const auto& Tag = Element.GetTagName();
	if (Tag == "input" && Attribute(Element, "type") == TEXT("hidden")) return false;
	if (Tag == "label" && Element.HasAttribute("for")) return false;
	const auto Role = RoleOf(Element);
	if (!Role.IsSet()) return true;

	if (VaCuusCastText(Element))
	{
		// InlineLevelBox.cpp:176-192 records an offset and lines, but supplies no
		// border box for text nodes. Their containing block supplies the bounds.
		auto* Parent = Element.GetParentNode();
		Rml::Rectanglef Box;
		if (Parent && Rml::ElementUtilities::GetBoundingBox(Box, Parent, Rml::BoxArea::Border))
		{
			const auto Min = Box.Position();
			const auto Max = Min + Box.Size();
			Bounds = FIntRect(FMath::FloorToInt(Min.x), FMath::FloorToInt(Min.y),
				FMath::CeilToInt(Max.x), FMath::CeilToInt(Max.y));
		}
	}
	Bounds.Clip(Clip);
	if (Bounds.Area() <= 0) return false;
	FVaCuusAccessibleNode Node;
	Node.Role = Role.GetValue();
	Node.Rect = Bounds;
	Node.bPassword = Attribute(Element, "type").Equals(TEXT("password"), ESearchCase::IgnoreCase);
	Node.bDisabled = Disabled(Element);
	Node.bChecked = Element.HasAttribute("checked") || Attribute(Element, "aria-checked") == TEXT("true");
	Node.bFocused = Element.GetContext()->GetFocusElement() == &Element;
	if (Element.HasAttribute("aria-labelledby"))
	{
		TArray<FString> References;
		Attribute(Element, "aria-labelledby").ParseIntoArrayWS(References);
		for (const FString& Id : References)
			if (Rml::Element* Label = Element.GetOwnerDocument()->GetElementById(TCHAR_TO_UTF8(*Id)))
				ReadText(*Label, Node.Name);
	}
	if (Node.Name.IsEmpty()) Node.Name = Attribute(Element, "aria-label");
	if (Node.Name.IsEmpty() && !Element.GetId().empty())
		if (const auto* Label = Labels.Find(UTF8_TO_TCHAR(Element.GetId().c_str()))) Node.Name = *Label;
	if (Node.Name.IsEmpty() && !Node.bPassword) ReadText(Element, Node.Name);
	if (Node.Name.IsEmpty() && Node.Role == ERole::Button && !Node.bPassword) Node.Name = Attribute(Element, "value");
	if (Node.Name.IsEmpty()) Node.Name = Attribute(Element, "title");
	if (Node.Name.IsEmpty()) Node.Name = Attribute(Element, "placeholder");
	if (Node.Name.IsEmpty() && (Node.Role == ERole::Text || Node.Role == ERole::Image)) return false;

	if (!Node.bPassword && (Node.Role == ERole::Edit || Node.Role == ERole::ComboBox || Node.Role == ERole::Slider))
	{
		Node.Value = Attribute(Element, "aria-valuetext");
		if (Node.Value.IsEmpty())
		{
			if (auto* Form = VaCuusCastFormControl(Element))
			{
				const Rml::String Value = Form->GetValue();
				Node.Value = UTF8_TO_TCHAR(Value.c_str());
			}
			else Node.Value = Attribute(Element, "aria-valuenow");
		}
	}
	Node.Id = Element.GetAccessibleId();
	Snapshot.AccessibleNodes.Add(MoveTemp(Node));
	return false;
}

void Activate(Rml::Context& Context, FIntPoint Position, uint64 Id)
{
	check(FVaCuusUIThread::IsInUIThread());
	if (!Id) return;
	// Never replay a physical press into a different control after a layout change.
	// A text child or image may sit above the labelled control at its centre.
	auto* Target = Context.GetElementAtPoint({float(Position.X), float(Position.Y)});
	while (Target && Target->GetAccessibleId() != Id)
		Target = Target->GetParentNode();
	if (!Target) return;
	const auto Role = RoleOf(*Target);
	if (!Role.IsSet() || Role.GetValue() == ERole::Text || Role.GetValue() == ERole::Image) return;
	for (auto* Parent = Target; Parent; Parent = Parent->GetParentNode())
		if (Hidden(*Parent) || Disabled(*Parent)) return;
	// Focus listeners may remove the element synchronously.
	auto Live = Target->GetObserverPtr();
	Target->Focus(true);
	if (Live && Live->GetContext() == &Context && !Disabled(*Live.get()) && !Hidden(*Live.get()))
		Live->Click();
}
}
