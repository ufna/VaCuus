// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
#include "VaCuusAgent.h"

#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
#include "VaCuus.h"
#include "VaCuusUIThread.h"
#include "VaCuusUIQueues.h"
#include "VaCuusDocumentHost.h"
#include "VaCuusBoundModel.h"
#include "VaCuusStyleSet.h"
#include "VaCuusAgentRecorder.h"
#include "VaCuusAgentSnapshot.h"
#include "VaCuusScenario.h"
#include "VaCuusInputDevice.h"
#include "Containers/Ticker.h"
#include "Dom/JsonObject.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "UnrealClient.h"
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Elements/ElementFormControl.h>
#include <RmlUi/Core/PropertiesIteratorView.h>

namespace VaCuusAgent
{
using FObject = TSharedRef<FJsonObject>;
using FArray = TArray<TSharedPtr<FJsonValue>>;

static FString Encode(const FObject& Object)
{
	FString Out;
	auto Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
	FJsonSerializer::Serialize(Object, Writer);
	return Out;
}

static FRecorder& CurrentRecorder()
{
	static thread_local FRecorder Instance;
	return Instance;
}

// ApplyModelUpdates runs after queued input and before agent requests
// (VaCuusUIThread.cpp:1403-1498). Sample only the UI shadow at that boundary,
// so a faster producer never records changes that the player did not see.
void FRecorder::RecordState(uint32 View, const FVaCuusBoundModel& Model)
{
	if (!Active(View) || !Previous || !Failure.IsEmpty()) return;
	const FString& Name = Model.GetModelNameString();
	const TSharedPtr<FJsonObject>* Old = nullptr;
	auto Fields = MakeShared<FJsonObject>();
	FSnapshot Snapshot;
	if (!Previous->TryGetObjectField(Name, Old) || !Old || !Old->IsValid() ||
		!Snapshot.Read(Model.GetLayout(), Model.GetUIShadow().GetData(), Fields) ||
		Fields->Values.Num() != (*Old)->Values.Num())
	{
		Failure = TEXT("Cannot replay missing, resized schema or invalid model: ") + Name;
		return;
	}
	auto Changes = MakeShared<FJsonObject>();
	for (const auto& Entry : Fields->Values)
	{
		const auto* Before = (*Old)->Values.Find(Entry.Key);
		if (!Before)
		{
			Failure = TEXT("Model schema changed during recording: ") + Name;
			return;
		}
		if (**Before != *Entry.Value) Changes->SetField(Entry.Key, Entry.Value);
	}
	if (Changes->Values.IsEmpty()) return;
	auto Patch = MakeShared<FJsonObject>();
	Patch->SetStringField(TEXT("name"), Name);
	Patch->SetObjectField(TEXT("values"), Changes);
	ModelBytes += FTCHARToUTF8(*Encode(Patch)).Length();
	if (ModelBytes > 1024 * 1024)
	{
		Failure = TEXT("State recording exceeds 1 MiB. Shorten the capture.");
		return;
	}
	Previous->SetObjectField(Name, Fields);
	Append(TEXT("model"), MakeShared<FJsonValueObject>(Patch));
}

static FString String(const Rml::String& S) { return UTF8_TO_TCHAR(S.c_str()); }
static FString Field(const FJsonObject& Object, const TCHAR* Key)
{
	FString Out;
	Object.TryGetStringField(Key, Out);
	return Out;
}

static FObject Describe(Rml::Context& Context, Rml::Element* Node, bool bText)
{
	auto Out = MakeShared<FJsonObject>();
	Rml::Rectanglef Box{};
	Out->SetBoolField(TEXT("exists"), Node != nullptr);
	Out->SetBoolField(TEXT("visible"), VaCuusScenario::Visible(Node, Context, Box));
	if (!Node) return Out;
	Out->SetStringField(TEXT("id"), String(Node->GetId()));
	Out->SetStringField(TEXT("tag"), String(Node->GetTagName()));
	Out->SetStringField(TEXT("class"), String(Node->GetClassNames()));
	Out->SetBoolField(TEXT("focused"), Context.GetFocusElement() == Node);
	Out->SetBoolField(TEXT("disabled"), Node->HasAttribute("disabled"));
	Out->SetNumberField(TEXT("x"), Box.Position().x);
	Out->SetNumberField(TEXT("y"), Box.Position().y);
	Out->SetNumberField(TEXT("width"), Box.Size().x);
	Out->SetNumberField(TEXT("height"), Box.Size().y);
	const bool bPassword = Node->GetAttribute<Rml::String>("type", "") == "password";
	if (bText && !bPassword)
	{
		Rml::String Text;
		VaCuusScenario::Text(*Node, Text);
		Out->SetStringField(TEXT("text"), String(Text).Left(16384));
		if (auto* Form = rmlui_dynamic_cast<Rml::ElementFormControl*>(Node))
			Out->SetStringField(TEXT("value"), String(Form->GetValue()).Left(16384));
	}
	return Out;
}

static void Collect(Rml::Context& Context, Rml::Element& Node, int32 Parent, FArray& Tree)
{
	const int32 Index = Tree.Num();
	auto Entry = Describe(Context, &Node, Node.GetNumChildren() == 0);
	Entry->SetNumberField(TEXT("parent"), Parent);
	Tree.Add(MakeShared<FJsonValueObject>(Entry));
	if (Node.GetAttribute<Rml::String>("type", "") == "password") return;
	for (int I = 0; I < Node.GetNumChildren() && Tree.Num() < 4096; ++I)
		Collect(Context, *Node.GetChild(I), Index, Tree);
}

static FObject Styles(Rml::Element& Node)
{
	auto Out = MakeShared<FJsonObject>();
	for (auto* Owner = &Node; Owner; Owner = Owner->GetParentNode())
	{
		for (auto It = Owner->IterateLocalProperties(Owner == &Node ? nullptr : &Node); !It.AtEnd(); ++It)
		{
			const auto [Name, Declaration] = *It;
			const FString Key = String(Name);
			if (Out->HasField(Key)) continue;
			auto Rule = MakeShared<FJsonObject>();
			Rule->SetStringField(TEXT("value"), String(Declaration.ToString()));
			Rule->SetBoolField(TEXT("inherited"), Owner != &Node);
			if (const auto& Src = Declaration.source)
			{
				Rule->SetStringField(TEXT("file"), String(Src->path));
				Rule->SetNumberField(TEXT("line"), Src->line_number);
				Rule->SetStringField(TEXT("selector"), String(Src->rule_name));
			}
			Out->SetObjectField(Key, Rule);
		}
	}
	return Out;
}

static Rml::ElementDocument* VisibleDocument(Rml::Context& Context)
{
	for (int I = Context.GetNumDocuments() - 1; I >= 0; --I)
	{
		auto* Candidate = Context.GetDocument(I);
		if (Candidate && Candidate->IsVisible(true)) return Candidate;
	}
	return nullptr;
}

static FString Perform(const FJsonObject& Action, FObject Out, Rml::Context& Context, uint32 View,
	IVaCuusScriptHost* Script, IVaCuusDocumentHost& Host)
{
	const FString Op = Field(Action, TEXT("op"));
	const FString Arg = Field(Action, TEXT("arg"));
	auto* Doc = VisibleDocument(Context);
	if (!Doc) return TEXT("No visible document");
	auto Flush = [&] { if (Script) Script->FlushAgentJobs(View); };
	if (Op == TEXT("tree"))
	{
		FArray Tree;
		Collect(Context, *Doc, -1, Tree);
		Out->SetArrayField(TEXT("elements"), Tree);
		Out->SetBoolField(TEXT("atLimit"), Tree.Num() >= 4096);
		return {};
	}
	if (Op == TEXT("expect"))
	{
		const TSharedPtr<FJsonObject>* Expected = nullptr;
		if (!Action.TryGetObjectField(TEXT("arg"), Expected)) return TEXT("Expected assertion object");
		const FString Id = Field(**Expected, TEXT("id"));
		Out->SetObjectField(TEXT("actual"), Describe(Context, Doc->GetElementById(TCHAR_TO_UTF8(*Id)), true));
		Out->SetObjectField(TEXT("expect"), *Expected);
		return {};
	}
	if ((Arg.IsEmpty() && Op != TEXT("drag")) || Arg.Len() > 4096) return TEXT("Missing or oversized argument");
	const Rml::String Value(TCHAR_TO_UTF8(*Arg));
	if (Op == TEXT("styles"))
	{
		auto* Node = Doc->GetElementById(Value);
		if (!Node) return TEXT("Unknown element");
		Out->SetObjectField(TEXT("styles"), Styles(*Node));
		Out->SetObjectField(TEXT("element"), Describe(Context, Node, true));
		return {};
	}
	if (Op == TEXT("drag"))
	{
		const TSharedPtr<FJsonObject>* Pair = nullptr;
		if (!Action.TryGetObjectField(TEXT("arg"), Pair)) return TEXT("Missing drag endpoints");
		const FString From = Field(**Pair, TEXT("from")), To = Field(**Pair, TEXT("to"));
		if (From.IsEmpty() || To.IsEmpty() || !VaCuusScenario::Drag(Context, *Doc, TCHAR_TO_UTF8(*From), TCHAR_TO_UTF8(*To)))
			return TEXT("Drag target unavailable");
	}
	else if (Op == TEXT("device"))
	{
		if (Arg != TEXT("gamepad") && Arg != TEXT("touch") && Arg != TEXT("keyboard")) return TEXT("Invalid device");
		if (Script) Script->OnInputDevice(View, Arg == TEXT("gamepad") ? EVaCuusInputDevice::Gamepad :
			Arg == TEXT("touch") ? EVaCuusInputDevice::Touch : EVaCuusInputDevice::Keyboard);
	}
	else if (Op == TEXT("key"))
	{
		if (Value == "back")
		{
			if (auto* Focus = Context.GetFocusElement(); Focus && Focus->DispatchEvent("vacuusback", {}))
				Doc->Focus();
		}
		else if (!VaCuusScenario::Key(Context, Value)) return TEXT("Unknown key");
	}
	else if (Op == TEXT("text"))
	{
		if (!Context.GetFocusElement()) return TEXT("No focus");
		Context.ProcessTextInput(Value);
	}
	else if (Op == TEXT("focus") || Op == TEXT("activate") || Op == TEXT("click") || Op == TEXT("hover"))
	{
		Rml::Rectanglef Box{};
		auto* Node = Doc->GetElementById(Value);
		if (!VaCuusScenario::Visible(Node, Context, Box) || Node->HasAttribute("disabled")) return TEXT("Target unavailable");
		if (Op == TEXT("focus"))
		{
			if (!Node->Focus(true)) return TEXT("Focus rejected");
		}
		else if (Op == TEXT("activate")) Node->Click();
		else
		{
			const auto Middle = Box.Position() + Box.Size() * 0.5f;
			const int X = FMath::FloorToInt(Middle.x), Y = FMath::FloorToInt(Middle.y);
			auto Original = Node->GetObserverPtr();
			Context.ProcessMouseMove(X, Y, 0);
			Flush();
			Context.Update();
			auto* Hit = Context.GetElementAtPoint({float(X),float(Y)});
			while (Hit && Hit != Original.get()) Hit = Hit->GetParentNode();
			if (!Hit || Hit->HasAttribute("disabled") || Hit->GetId() != Value) return TEXT("Pointer cannot reach target");
			if (Op == TEXT("click"))
			{
				Context.ProcessMouseButtonDown(0,0);
				Context.ProcessMouseButtonUp(0,0);
			}
		}
	}
	else return TEXT("Unknown operation");

	// Update transforms for a subsequent action at this same fixed tick. Never advance rAF here.
	Flush();
	Host.RequestFrame();
	if (Host.HasView()) Host.RecordAndPublishFrame();
	if (auto* Focus = Context.GetFocusElement()) Out->SetStringField(TEXT("focus"), String(Focus->GetId()));
	return {};
}
}

void FVaCuusUIThread::EnqueueAgent(uint32 ViewId, TSharedRef<FVaCuusAgentQuery> Query)
{
	check(IsInGameThread());
	FVaCuusUICommand Command;
	Command.Kind = EVaCuusCommandKind::Agent;
	Command.ViewId = ViewId;
	Command.AgentQuery = Query;
	Enqueue(MoveTemp(Command));
}

void FVaCuusUIThread::RecordAgentModel(uint32 ViewId, const FVaCuusBoundModel& Model)
{
	check(IsInUIThread());
	VaCuusAgent::CurrentRecorder().RecordState(ViewId, Model);
}

void FVaCuusUIThread::AnswerAgent(uint32 ViewId, FVaCuusAgentQuery& Query)
{
	check(IsInUIThread());
	using namespace VaCuusAgent;
	TSharedPtr<FJsonObject> Action;
	auto Out = MakeShared<FJsonObject>();
	FString Error;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Query.Request), Action) || !Action)
		Error = TEXT("Malformed action");
	else if (Field(*Action, TEXT("op")) == TEXT("views"))
	{
		FArray List;
		for (auto& Pair : Hosts)
		{
			if (auto* Context = Pair.Value->GetContext())
			{
				auto Item = MakeShared<FJsonObject>();
				Item->SetNumberField(TEXT("view"), Pair.Key);
				Item->SetNumberField(TEXT("width"), Context->GetDimensions().x);
				Item->SetNumberField(TEXT("height"), Context->GetDimensions().y);
				Item->SetNumberField(TEXT("documents"), Context->GetNumDocuments());
				List.Add(MakeShared<FJsonValueObject>(Item));
			}
		}
		Out->SetArrayField(TEXT("views"), List);
	}
	else
	{
		if (!ViewId && Hosts.Num() == 1) ViewId = Hosts.CreateConstIterator().Key();
		FRecorder& Recorder = CurrentRecorder();
		const FString Op = Field(*Action, TEXT("op"));
		auto* Host = FindHost(ViewId);
		if (!Host || !Host->GetContext()) Error = TEXT("Select a live view with views");
		else if (Op == TEXT("capture") || Op == TEXT("record_start"))
		{
			auto& Context = *Host->GetContext();
			auto* Doc = VisibleDocument(Context);
			if (!Doc) Error = TEXT("No visible document");
			else
			{
				Out->SetNumberField(TEXT("view"), ViewId);
				Out->SetStringField(TEXT("document"), String(Doc->GetSourceURL()));
				Out->SetNumberField(TEXT("width"), Context.GetDimensions().x);
				Out->SetNumberField(TEXT("height"), Context.GetDimensions().y);
				Out->SetNumberField(TEXT("dpi"), Context.GetDensityIndependentPixelRatio());
				auto Data = MakeShared<FJsonObject>();
				FSnapshot Snapshot;
				if (const auto* Bound = Models.Find(ViewId))
				{
					for (const auto& Model : *Bound)
					{
						const FString& Name = Model->GetModelNameString();
						auto Fields = MakeShared<FJsonObject>();
						if (!Snapshot.Read(Model->GetLayout(), Model->GetUIShadow().GetData(), Fields))
						{
							Error = TEXT("Model not ready, oversized or non-finite: ") + Name;
							break;
						}
						Data->SetObjectField(Name, Fields);
					}
				}
				if (Error.IsEmpty())
				{
					Out->SetObjectField(TEXT("models"), Data);
					if (Op == TEXT("record_start"))
					{
						bool bState = false;
						if (Action->HasField(TEXT("state")) && !Action->TryGetBoolField(TEXT("state"), bState))
							Error = TEXT("state must be boolean");
						else if (!Recorder.Start(ViewId, *Doc, bState ? TSharedPtr<FJsonObject>(Data) : nullptr))
							Error = TEXT("A recording is already active");
					}
				}
			}
		}
		else if (Op == TEXT("record_stop"))
		{
			Error = Recorder.Stop(ViewId, *Out);
			if (Error.IsEmpty() && FTCHARToUTF8(*Encode(Out)).Length() > 1024 * 1024)
			{
				Out->RemoveField(TEXT("scenario"));
				Error = TEXT("Recording exceeds 1 MiB. Shorten the capture.");
			}
		}
		else if (Op == TEXT("models"))
		{
			auto Data = MakeShared<FJsonObject>();
			if (const auto* Bound = Models.Find(ViewId))
			{
				for (const auto& Model : *Bound)
				{
					auto Fields = MakeShared<FJsonObject>();
					if (const void* Base = Model->GetUIShadow().GetData())
						for (const auto& Entry : Model->GetLayout().GetFields())
							Fields->SetStringField(Entry.WireName, Entry.DescribeValue(Base).Left(4096));
					Data->SetObjectField(Model->GetModelNameString(), Fields);
				}
			}
			Out->SetObjectField(TEXT("models"), Data);
		}
		else
		{
			auto& Context = *Host->GetContext();
			const bool bSensitive = (Op == TEXT("text") || Op == TEXT("key")) && FRecorder::Protected(Context.GetFocusElement());
			// Keep the original MCP action (e.g. drag), not the events it synthesizes.
			TGuardValue<bool> InAction(Recorder.bInAgentAction, true);
			Error = Perform(*Action, Out, Context, ViewId, ScriptHost.Get(), *Host);
			if (Error.IsEmpty() && Recorder.Active(ViewId) && Op != TEXT("styles") &&
				Op != TEXT("tree") && Action->HasField(TEXT("arg")))
			{
				if (bSensitive) Recorder.Skip();
				else Recorder.Append(Op, Action->TryGetField(TEXT("arg")));
			}
		}
	}
	if (Action)
	{
		for (const TCHAR* Key : {TEXT("op"), TEXT("step"), TEXT("tick")})
			if (Action->HasField(Key)) Out->SetField(Key, Action->TryGetField(Key));
	}
	Out->SetBoolField(TEXT("ok"), Error.IsEmpty());
	if (!Error.IsEmpty()) Out->SetStringField(TEXT("error"), Error);
	Query.Response = Encode(Out);
	Query.Ready.store(true, std::memory_order_release);
}

namespace VaCuusAgent
{
static FTSTicker::FDelegateHandle Handle;
static FString Directory, PendingId, Screenshot;
static TSharedPtr<FVaCuusAgentQuery> Pending;
static double Deadline;

static void Reply(const FString& Payload)
{
	const FString File = Directory / (PendingId + TEXT(".response"));
	const FString Temp = File + TEXT(".tmp");
	if (FFileHelper::SaveStringToFile(Payload, *Temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		IFileManager::Get().Move(*File, *Temp);
	Pending.Reset();
	PendingId.Reset();
	Screenshot.Reset();
}

static bool Poll(float)
{
	check(IsInGameThread());
	auto& Files = IFileManager::Get();
	if (!PendingId.IsEmpty())
	{
		if (Pending && Pending->Ready.load(std::memory_order_acquire)) Reply(Pending->Response);
		else if (!Screenshot.IsEmpty() && !FScreenshotRequest::IsScreenshotRequested() && Files.FileSize(*Screenshot) > 0)
			Reply(TEXT("{\"ok\":true}"));
		else if (FPlatformTime::Seconds() > Deadline)
			Reply(TEXT("{\"ok\":false,\"error\":\"Game did not complete request\"}"));
		return true;
	}

	TArray<FString> Names;
	Files.FindFiles(Names, *(Directory / TEXT("*.request")), true, false);
	for (const auto& Name : Names)
	{
		const FString Token = FPaths::GetBaseFilename(Name);
		FGuid Guid;
		if (!FGuid::ParseExact(Token, EGuidFormats::Digits, Guid)) continue;
		const FString Path = Directory / Name;
		FString Raw;
		TSharedPtr<FJsonObject> Action;
		const auto Age = (FDateTime::UtcNow() - Files.GetTimeStamp(*Path)).GetTotalSeconds();
		const bool bValid = Age < 10 && Age > -2 && Files.FileSize(*Path) <= 65536 &&
			FFileHelper::LoadFileToString(Raw, *Path) &&
			FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Raw), Action) && Action.IsValid();
		if (!Files.Delete(*Path, true, false, true)) continue;
		if (!bValid) continue;
		PendingId = Token;
		Deadline = FPlatformTime::Seconds() + 10;
		if (Field(*Action, TEXT("op")) == TEXT("materials"))
		{
			// Registration is game-thread state and predates the first view.
			const FString Catalog = FVaCuusStyleRegistry::GetMaterialCatalogJson_GameThread();
			Reply(TEXT("{\"ok\":true,\"catalog\":") + Catalog + TEXT("}"));
		}
		else if (Field(*Action, TEXT("op")) == TEXT("screenshot"))
		{
			if (FScreenshotRequest::IsScreenshotRequested())
				Reply(TEXT("{\"ok\":false,\"error\":\"Screenshot already pending\"}"));
			else
			{
				Screenshot = Directory / (Token + TEXT(".png"));
				FScreenshotRequest::RequestScreenshot(Screenshot, true, false);
			}
		}
		else if (auto* Thread = FVaCuusModule::Get().GetUIThread())
		{
			uint32 ViewId = 0;
			Action->TryGetNumberField(TEXT("view"), ViewId);
			Pending = MakeShared<FVaCuusAgentQuery>();
			Pending->Request = MoveTemp(Raw);
			Thread->EnqueueAgent(ViewId, Pending.ToSharedRef());
		}
		else Reply(TEXT("{\"ok\":false,\"error\":\"UI thread not running\"}"));
		break;
	}
	return true;
}

void Startup()
{
	FString Session;
	if (!FParse::Value(FCommandLine::Get(), TEXT("VaCuusAgent="), Session) || Session.IsEmpty() || Session.Len() > 48) return;
	for (TCHAR Ch : Session)
		if (!(Ch >= 'a' && Ch <= 'z') && !(Ch >= '0' && Ch <= '9') && Ch != '-' && Ch != '_') return;
	Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("VaCuus/Agent") / Session);
	if (IFileManager::Get().MakeDirectory(*Directory, true))
		Handle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Poll), 0.03f);
}

void Shutdown()
{
	if (Handle.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(Handle);
	Handle.Reset();
	Pending.Reset();
	PendingId.Reset();
	Screenshot.Reset();
}
}
#endif
