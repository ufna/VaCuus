// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "HAL/PlatformTime.h"
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/EventListener.h>
#include <RmlUi/Core/Input.h>

class FVaCuusBoundModel;

namespace VaCuusAgent
{
// One active recording per UI thread. Listen in capture phase so a handler
// replacing its own button cannot erase the target before its ID is sampled.
class FRecorder final : public Rml::EventListener
{
	static constexpr Rml::EventId Events[] = {Rml::EventId::Click, Rml::EventId::Keydown,
		Rml::EventId::Textinput, Rml::EventId::Dragstart, Rml::EventId::Dragdrop};
	Rml::ElementDocument* Document = nullptr;
	uint32 ViewId = 0;
	double Started = 0;
	int32 Tick = 0;
	int32 Skipped = 0;
	FString DragId;
	FString Failure;
	TSharedPtr<FJsonObject> Previous;
	int32 ModelBytes = 0;
	TArray<TSharedPtr<FJsonValue>> Steps;
	static FString Target(Rml::Element* Node)
	{
		while (Node && Node->GetId().empty()) Node = Node->GetParentNode();
		return Node ? UTF8_TO_TCHAR(Node->GetId().c_str()) : FString();
	}

	static FString KeyName(const Rml::Event& Event)
	{
		using namespace Rml::Input;
		switch (Event.GetParameter<int>("key_identifier", 0))
		{
			case KI_TAB: return Event.GetParameter<int>("shift_key", 0) ? TEXT("shift+tab") : TEXT("tab");
			case KI_RETURN: return TEXT("enter");
			case KI_ESCAPE: return TEXT("escape");
			case KI_LEFT: return TEXT("left");
			case KI_RIGHT: return TEXT("right");
			case KI_UP: return TEXT("up");
			case KI_DOWN: return TEXT("down");
			case KI_BACK: return TEXT("backspace");
			case KI_DELETE: return TEXT("delete");
			case KI_SPACE: return TEXT("space");
			case KI_HOME: return TEXT("home");
			case KI_END: return TEXT("end");
			case KI_PRIOR: return TEXT("pageup");
			case KI_NEXT: return TEXT("pagedown");
			default: return {};
		}
	}

	void Push(const FString& Op, TSharedPtr<FJsonValue> Arg)
	{
		const auto Step = MakeShared<FJsonObject>();
		Step->SetField(Op, Arg);
		Steps.Add(MakeShared<FJsonValueObject>(Step));
	}

public:
	bool bInAgentAction = false;

	bool Active(uint32 View) const { return Document && View == ViewId; }

	static bool Protected(Rml::Element* Node)
	{
		for (; Node; Node = Node->GetParentNode())
			if (Node->GetAttribute<Rml::String>("type", "") == "password" || Node->HasAttribute("data-record-ignore")) return true;
		return false;
	}

	bool Start(uint32 View, Rml::ElementDocument& Doc, TSharedPtr<FJsonObject> Initial = {})
	{
		if (Document) return false;
		Steps.Reset();
		Previous = MoveTemp(Initial);
		ModelBytes = 0;
		Failure.Reset();
		DragId.Reset();
		Tick = Skipped = 0;
		Document = &Doc;
		ViewId = View;
		Started = FPlatformTime::Seconds();
		for (auto Id : Events) Doc.AddEventListener(Id, this, true);
		return true;
	}

	void OnDetach(Rml::Element* Element) override
	{
		if (Element == Document)
		{
			Document = nullptr;
			Previous.Reset();
		}
	}

	FString Stop(uint32 View, FJsonObject& Out)
	{
		if (!Active(View)) return TEXT("No recording on this document");
		auto* Owner = Document;
		for (auto Id : Events) Owner->RemoveEventListener(Id, this, true);
		Document = nullptr;
		Previous.Reset();
		if (!Failure.IsEmpty()) return Failure;
		if (Steps.IsEmpty()) return TEXT("No supported actions recorded");
		Push(TEXT("wait"), MakeShared<FJsonValueNumber>(4));
		Out.SetArrayField(TEXT("scenario"), MoveTemp(Steps));
		Out.SetNumberField(TEXT("skipped"), Skipped);
		return {};
	}

	void Append(const FString& Op, TSharedPtr<FJsonValue> Arg)
	{
		if (!Failure.IsEmpty()) return;
		const double Elapsed = (FPlatformTime::Seconds() - Started) * 60;
		if (Elapsed > 3596 || Steps.Num() > 509)
		{
			Failure = TEXT("Recording exceeds the 512 step / 3600 tick scenario limit");
			return;
		}
		const int32 Now = FMath::Max(3, FMath::RoundToInt(Elapsed));
		if (Now > Tick) Push(TEXT("wait"), MakeShared<FJsonValueNumber>(Now - Tick));
		Tick = Now;
		Push(Op, Arg);
	}

	void RecordState(uint32 View, const FVaCuusBoundModel& Model);

	void Skip() { ++Skipped; }

	void ProcessEvent(Rml::Event& Event) override
	{
		if (!Document || bInAgentAction) return;
		auto* Node = Event.GetTargetElement();
		const auto Id = Event.GetId();
		if (Id == Rml::EventId::Dragstart) DragId.Reset();
		if (Protected(Node)) { Skip(); return; }
		if (Id == Rml::EventId::Dragstart) { DragId = Target(Node); return; }
		if (Id == Rml::EventId::Dragdrop)
		{
			const FString To = Target(Node);
			if (DragId.IsEmpty() || To.IsEmpty()) { Skip(); return; }
			auto Pair = MakeShared<FJsonObject>();
			Pair->SetStringField(TEXT("from"), DragId);
			Pair->SetStringField(TEXT("to"), To);
			Append(TEXT("drag"), MakeShared<FJsonValueObject>(Pair));
			DragId.Reset();
			return;
		}
		if (Id == Rml::EventId::Click && !Event.GetParameters().count("button")) return;
		const bool bKey = Id == Rml::EventId::Keydown, bText = Id == Rml::EventId::Textinput;
		const FString Value = bKey ? KeyName(Event) : bText ?
			FString(UTF8_TO_TCHAR(Event.GetParameter<Rml::String>("text", "").c_str())) : Target(Node);
		if (Value.IsEmpty() || Value.Len() > 4096) { if (!bKey) Skip(); return; }
		Append(bKey ? TEXT("key") : bText ? TEXT("text") : TEXT("click"), MakeShared<FJsonValueString>(Value));
	}
};
}
