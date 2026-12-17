// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusLiveState.h"

#if WITH_EDITOR
#include "VaCuusDocumentHost.h"
#include "VaCuusRmlCasts.h"
#include "VaCuusScriptHost.h"
#include "VaCuusUIThread.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Elements/ElementFormControl.h>
#include <RmlUi/Core/Elements/ElementFormControlSelect.h>
#include <RmlUi/Core/StringUtilities.h>

namespace VaCuusLiveState
{
using FTarget = Rml::ObserverPtr<Rml::Element>;
using FIndex = Rml::UnorderedMap<Rml::String, FTarget>;

// Byte-exact ids. An ambiguous key stays poisoned even when one occurrence opts out.
static FIndex IndexDocument(Rml::ElementDocument& Document)
{
	FIndex Index;
	TArray<Rml::Element*> Pending{&Document};
	while (!Pending.IsEmpty())
	{
		Rml::Element* Node = Pending.Pop(EAllowShrinking::No);
		if (!Node->GetId().empty())
		{
			auto Entry = Index.emplace(Node->GetId(), Node->GetObserverPtr());
			if (!Entry.second)
			{
				Entry.first->second.reset();
			}
		}
		for (int I = Node->GetNumChildren() - 1; I >= 0; --I)
		{
			Pending.Add(Node->GetChild(I));
		}
	}
	return Index;
}

static bool Eligible(Rml::Element& Node)
{
	for (auto* Parent = &Node; Parent; Parent = Parent->GetParentNode())
	{
		const auto Completion = Rml::StringUtilities::ToLower(Parent->GetAttribute<Rml::String>("autocomplete", ""));
		if (Completion == "off" || Completion.find("password") != Rml::String::npos ||
			Completion.find("one-time-code") != Rml::String::npos || Completion.find("cc-") != Rml::String::npos ||
			Parent->HasAttribute("vacuus-reload-reset") || Parent->HasAttribute("disabled") ||
			Parent->HasAttribute("readonly") || Parent->IsClassSet("password") ||
			Rml::StringUtilities::ToLower(Parent->GetAttribute<Rml::String>("type", "")) == "password")
		{
			return false;
		}
	}
	return true;
}

static Rml::String Type(Rml::Element& Node)
{
	return Node.GetAttribute<Rml::String>("type", Node.GetTagName() == "input" ? "text" : "");
}

enum class EField : uint8 { None, Value, Check, Select };

static EField FieldKind(Rml::Element& Node)
{
	// A data binding owns its value and can echo a synthetic change back to the game.
	if (Node.HasAttribute("data-value") || Node.HasAttribute("data-checked") ||
		Node.HasAttribute("data-attr-value") || Node.HasAttribute("data-attr-checked") ||
		!VaCuusCastFormControl(Node))
	{
		return EField::None;
	}
	if (Node.GetTagName() == "textarea")
	{
		return EField::Value;
	}
	if (Node.GetTagName() == "select")
	{
		return EField::Select;
	}
	if (Node.GetTagName() == "input")
	{
		const auto InputType = Type(Node);
		if (InputType == "text" || InputType == "range")
		{
			return EField::Value;
		}
		if (InputType == "checkbox")
		{
			return EField::Check;
		}
	}
	return EField::None;
}

struct FEntry
{
	Rml::String Id, Tag, InputType, Name, Value;
	EField Kind = EField::None;
	bool bChecked = false;
	bool bFocused = false;
	float Left = 0;
	float Top = 0;

	bool Matches(const FTarget& Target, Rml::ElementDocument& Document) const
	{
		return Target && Target->GetOwnerDocument() == &Document && Target->GetId() == Id &&
			Target->GetTagName() == Tag && Type(*Target.get()) == InputType &&
			Target->GetAttribute<Rml::String>("name", "") == Name && Eligible(*Target.get());
	}
};

static TArray<FEntry> Capture(Rml::ElementDocument& Document, Rml::Element* Focus)
{
	TArray<FEntry> Entries;
	for (const auto& Pair : IndexDocument(Document))
	{
		const FTarget& Target = Pair.second;
		if (!Target || !Eligible(*Target.get()))
		{
			continue;
		}
		const EField Kind = FieldKind(*Target.get());
		const float Left = Target->GetScrollLeft();
		const float Top = Target->GetScrollTop();
		if (Kind == EField::None && Target != Focus && Left == 0 && Top == 0)
		{
			continue;
		}

		FEntry& Entry = Entries.AddDefaulted_GetRef();
		Entry.Id = Pair.first;
		Entry.Tag = Target->GetTagName();
		Entry.Name = Target->GetAttribute<Rml::String>("name", "");
		Entry.InputType = Type(*Target.get());
		Entry.bFocused = Target == Focus;
		Entry.Left = Left;
		Entry.Top = Top;
		Entry.Kind = Kind;
		Entry.bChecked = Target->HasAttribute("checked");
		if (Kind == EField::Value || Kind == EField::Select)
		{
			Entry.Value = VaCuusCastFormControl(*Target.get())->GetValue();
		}
	}
	return Entries;
}

static void RestoreField(Rml::Element& Node, const FEntry& Entry)
{
	if (Entry.Kind == EField::None || FieldKind(Node) != Entry.Kind)
	{
		return;
	}

	if (Entry.Kind == EField::Check)
	{
		if (Entry.bChecked != Node.HasAttribute("checked"))
		{
			if (Entry.bChecked)
			{
				Node.SetAttribute("checked", Rml::String());
			}
			else
			{
				Node.RemoveAttribute("checked");
			}
		}
		return;
	}

	auto* Control = VaCuusCastFormControl(Node);
	if (Control->GetValue() == Entry.Value)
	{
		return;
	}
	if (Entry.Kind == EField::Select)
	{
		// Unmatched values can become markup (WidgetDropDown.cpp:92-110). Transfer only a
		// unique, enabled option in the new control, even if options have been reordered.
		if (auto* Select = rmlui_dynamic_cast<Rml::ElementFormControlSelect*>(&Node))
		{
			int Match = INDEX_NONE;
			for (int I = 0; I < Select->GetNumOptions(); ++I)
			{
				auto* Option = Select->GetOption(I);
				if (Option && Option->HasAttribute("value") && Option->GetAttribute<Rml::String>("value", "") == Entry.Value)
				{
					if (Match != INDEX_NONE || Option->HasAttribute("disabled"))
					{
						return;
					}
					Match = I;
				}
			}
			if (Match != INDEX_NONE)
			{
				Select->SetSelection(Match);
			}
		}
		return;
	}
	Control->SetValue(Entry.Value);
}

static void Restore(Rml::ElementDocument& Document, const TArray<FEntry>& Entries)
{
	// Scripts may have mounted an entirely new tree. Resolve ids after rendering the
	// component and keep weak handles because change, focus and scroll handlers may detach nodes.
	Document.UpdateDocument();
	const FIndex Index = IndexDocument(Document);
	const auto Find = [&](const FEntry& Entry) -> Rml::Element*
	{
		auto It = Index.find(Entry.Id);
		return It != Index.end() && Entry.Matches(It->second, Document) ? It->second.get() : nullptr;
	};

	for (const FEntry& Entry : Entries)
	{
		if (auto* Node = Find(Entry))
		{
			RestoreField(*Node, Entry);
		}
	}
	Document.UpdateDocument();
	for (const FEntry& Entry : Entries)
	{
		if (Entry.bFocused && Document.IsVisible())
		{
			if (auto* Node = Find(Entry); Node && Node->IsVisible(true))
			{
				Node->Focus();
			}
			break;
		}
	}
	// Both axes clamp to the new layout and synchronously fire events (Element.cpp:1020-1049).
	Document.UpdateDocument();
	for (const FEntry& Entry : Entries)
	{
		if (Entry.Left != 0 || Entry.Top != 0)
		{
			if (auto* Node = Find(Entry))
			{
				Node->SetScrollLeft(Entry.Left);
			}
			if (auto* Node = Find(Entry))
			{
				Node->SetScrollTop(Entry.Top);
			}
		}
	}
}

void Reload(IVaCuusDocumentHost& Host, IVaCuusScriptHost* Script, uint32 ViewId, const FString& Path, uint64 Serial)
{
	check(FVaCuusUIThread::IsInUIThread());
	const auto Load = [&]() { Host.LoadDocumentFromFile(Path, Serial); };
	auto* Context = Host.GetContext();
	auto* Old = Context && Context->GetNumDocuments() == 1 ? Context->GetDocument(0) : nullptr;
	// A failed navigation can leave the old document alive under a different requested path.
	// Match the spelling used by StreamFile.cpp:20-23 before allowing any script handoff.
	const Rml::String Url(TCHAR_TO_UTF8(*Path.Replace(TEXT(":"), TEXT("|"))));
	if (!Old || Url.empty() || Old->GetSourceURL() != Url)
	{
		Load();
		return;
	}

	const auto Original = Old->GetObserverPtr();
	const bool bVisible = Old->IsVisible();
	const TArray<FEntry> Entries = Capture(*Old, Context->GetFocusElement());
	if (Script)
	{
		Script->WithLiveReloadState(ViewId, Load);
	}
	else
	{
		Load();
	}

	// A rejected load retains the original. Never replay callbacks into that document.
	auto* Current = Context->GetNumDocuments() == 1 ? Context->GetDocument(0) : nullptr;
	if (Current && Original != Current && Current->GetSourceURL() == Url)
	{
		if (!bVisible)
		{
			Host.SetVisible(false);
		}
		if (!Entries.IsEmpty())
		{
			Restore(*Current, Entries);
		}
	}
}
}
#endif
