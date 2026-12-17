// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "VaCuusJsDomTestRig.h"
#include "VaCuusRmlCasts.h"
#include "Misc/ScopeExit.h"
#include <RmlUi/Core/Elements/ElementFormControl.h>

namespace VaCuusPreserveTest
{
// Replace just the disk read. The real queue, Rml parsing, JS lifecycle and editor
// scope run in the inline worker so a test can change the file between two frames.
class FHost final : public FVaCuusTestDocumentHost
{
public:
	FHost() : FVaCuusTestDocumentHost(TEXT("Preserve"), "unused.rml", Rml::FocusFlag::Document) {}

	FString Source;
	TFunction<void(Rml::ElementDocument&, Rml::Context&)> Inspect;

	virtual void LoadDocumentFromFile(const FString& Path, uint64 Serial) override
	{
		check(FVaCuusUIThread::IsInUIThread());
		AdoptDocument(Source.IsEmpty() ? nullptr :
			Context->LoadDocumentFromMemory(TCHAR_TO_UTF8(*Source), TCHAR_TO_UTF8(*Path)), Serial);
	}

	virtual void OnDocumentAdopted() override
	{
		FVaCuusUIThread::GetActiveScriptHost()->OnDocumentReady(ViewId, RmlDocument);
	}

	virtual void OnDocumentClosing() override
	{
		if (auto* Scripts = FVaCuusUIThread::GetActiveScriptHost())
		{
			Scripts->OnDocumentClosing(ViewId);
		}
	}

	virtual void SetVisible(bool bVisible) override
	{
		if (!bVisible) RmlDocument->Hide();
	}

	virtual void RecordAndPublishFrame() override
	{
		check(FVaCuusUIThread::IsInUIThread());
		Context->Update();
		if (Inspect)
		{
			Inspect(*RmlDocument, *Context);
		}
	}
};

static FString Value(Rml::ElementDocument& Doc, const char* Id)
{
	if (auto* Element = Doc.GetElementById(Id))
	{
		if (auto* Control = VaCuusCastFormControl(*Element))
		{
			return UTF8_TO_TCHAR(Control->GetValue().c_str());
		}
	}
	return TEXT("<missing>");
}

static const TCHAR* Initial = TEXT(R"RML(<rml><head>
<style>body {font-family: LatoLatin;} #list {display:block; width:100px; height:40px; overflow:auto;}</style>
<script>
globalThis.page = 17;
globalThis.calls = 0;
vacuus.saveReloadState = () => ({page: page + calls++, note: '船'});
vacuus.onUnload = () => { page = 99; };
</script></head><body>
<input id="draft" type="text"/><input id="toggle" type="checkbox"/>
<div id="list"><div style="display:block;width:300px;height:400px;"/></div>
<input id="secret" type="password" value="old"/><input id="swap" value="old"/>
<input id="missing" value="old"/><input id="ambiguous" value="old"/><input id="ambiguous" value="old"/>
<input id="more" value="old"/><div vacuus-reload-reset="true"><input id="reset" value="old"/></div>
<input id="fixed" value="old"/><textarea id="memo"/><input id="otp" autocomplete="one-time-code" value="old"/>
<select id="pick"><option value="x">X</option><option value="y" selected="true">Y</option></select>
</body></rml>)RML");

static const TCHAR* Changed = TEXT(R"RML(<rml><head>
<style>body {font-family: LatoLatin;} #list {display:block; width:100px; height:40px; overflow:auto;}</style>
<script>
globalThis.received = vacuus.reloadState ? vacuus.reloadState.page + ':' + vacuus.reloadState.note : 'cold';
vacuus.saveReloadState = () => ({page: 23, note: 'retry'});
</script></head><body>
<div id="list"><div style="display:block;width:300px;height:100px;"/></div>
<input id="toggle" type="checkbox"/><input id="draft" type="text" value="fresh"/>
<input id="secret" type="password" value="new"/><input id="swap" type="password" value="new"/>
<input id="added" value="new"/><input id="ambiguous" value="new"/>
<input id="more" value="new"/><input id="more" value="new"/><input id="reset" value="new"/>
<input id="fixed" readonly="true" value="new"/><textarea id="memo"/><input id="otp" value="new"/>
<select id="pick"><option value="y">Y</option><option value="x" selected="true">X</option></select>
</body></rml>)RML");
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusPreserveStateTest, "VaCuus.LiveReload.PreserveState",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusPreserveStateTest::RunTest(const FString&)
{
	using namespace VaCuusPreserveTest;
	if (!TestFalse(TEXT("Rml is available for the test"), FVaCuusEngine::Get().IsInitialized()))
	{
		return false;
	}
	IConsoleVariable* Enable = IConsoleManager::Get().FindConsoleVariable(TEXT("vacuus.Js.Enable"));
	const int32 Previous = Enable->GetInt();
	Enable->Set(1, ECVF_SetByCode);
	ON_SCOPE_EXIT { Enable->Set(Previous, ECVF_SetByCode); };

	FVaCuusJsScriptHost* Script = nullptr;
	FVaCuusUIThread Worker(FVaCuusEngine::Get(), [&]() -> TUniquePtr<IVaCuusScriptHost>
	{
		auto Result = MakeUnique<FVaCuusJsScriptHost>();
		Script = Result.Get();
		return Result;
	});
	if (!TestTrue(TEXT("Inline worker"), Worker.StartInline()) || !TestNotNull(TEXT("JS enabled"), Script))
	{
		return false;
	}

	auto Owned = MakeUnique<FHost>();
	auto* Host = Owned.Get();
	auto Status = MakeShared<FVaCuusViewStatus>();
	const uint32 Id = Worker.AllocateViewId();
	Worker.EnqueueAddView(Id, MoveTemp(Owned), FIntPoint(640, 480), Status);
	uint64 Serial = 0;
	const auto Load = [&](const TCHAR* Source, bool bPreserve, const TCHAR* File = TEXT("panel.rml"))
	{
		Host->Source = Source;
		const auto Enqueue = [&]()
		{
			Worker.EnqueueLoadDocumentFile(Id, File, ++Serial);
			return 1;
		};
		if (bPreserve) FVaCuusUIThread::WithLiveReloadState(Enqueue);
		else Enqueue();
		Worker.RunFrameInline();
		TestEqual(TEXT("Load completed"), Status->LoadCompletedSerial.load(), Serial);
	};
	const auto Eval = [&](const char* Expression) { return VaCuusJsDomTest::EvalString(*Script, Id, Expression); };
	Host->Inspect = [&](Rml::ElementDocument& Doc, Rml::Context&)
	{
		auto* Draft = Doc.GetElementById("draft");
		auto* List = Doc.GetElementById("list");
		auto* Toggle = Doc.GetElementById("toggle");
		auto* Memo = Doc.GetElementById("memo");
		if (!Draft || !List || !Toggle || !Memo)
		{
			AddError(TEXT("Missing initial controls"));
			return;
		}
		Draft->SetAttribute("value", Rml::String("edited"));
		Memo->SetAttribute("value", Rml::String("notes"));
		Toggle->SetAttribute("checked", Rml::String());
		TestTrue(TEXT("Initial focus"), Draft->Focus());
		List->SetScrollTop(120);
		List->SetScrollLeft(21);
		TestEqual(TEXT("Initial scroll"), List->GetScrollTop(), 120.f);
	};
	Load(Initial, false);

	Host->Inspect = [&](Rml::ElementDocument& Doc, Rml::Context&)
	{
		TestEqual(TEXT("Rejected file keeps the draft"), Value(Doc, "draft"), FString(TEXT("edited")));
		TestEqual(TEXT("Rejected file never invokes save"), Eval("calls"), FString(TEXT("0")));
	};
	Load(TEXT(""), true);
	TestEqual(TEXT("Rejected load reported"), Status->LoadResult.load(), uint8(EVaCuusLoadResult::Failed));

	Host->Inspect = [&](Rml::ElementDocument& Doc, Rml::Context& Context)
	{
		TestEqual(TEXT("Saved before unload, available at startup"), Eval("received"), FString(TEXT("17:船")));
		TestEqual(TEXT("Fresh globals"), Eval("typeof page"), FString(TEXT("undefined")));
		TestEqual(TEXT("Text follows id across reorder"), Value(Doc, "draft"), FString(TEXT("edited")));
		TestEqual(TEXT("Textarea"), Value(Doc, "memo"), FString(TEXT("notes")));
		auto* Toggle = Doc.GetElementById("toggle");
		TestTrue(TEXT("Checkbox restored"), Toggle && Toggle->HasAttribute("checked"));
		TestTrue(TEXT("Focus follows id"), Context.GetFocusElement() == Doc.GetElementById("draft"));
		if (auto* List = Doc.GetElementById("list"))
		{
			TestEqual(TEXT("Horizontal offset"), List->GetScrollLeft(), 21.f);
			TestEqual(TEXT("Vertical offset clamps after style change"),
				List->GetScrollTop(), List->GetScrollHeight() - List->GetClientHeight());
		}
		else AddError(TEXT("Missing scroller"));
		TestEqual(TEXT("Selection follows value across reordering"), Value(Doc, "pick"), FString(TEXT("y")));
		for (const char* Key : {"secret", "swap", "added", "ambiguous", "more", "reset", "fixed", "otp"})
		{
			TestEqual(FString::Printf(TEXT("Fresh value for %s"), UTF8_TO_TCHAR(Key)), Value(Doc, Key), FString(TEXT("new")));
		}
	};
	Load(Changed, true);

	Host->Inspect = nullptr;
	AddExpectedError(TEXT("broken-edit"), EAutomationExpectedErrorFlags::Contains, 1);
	Load(TEXT("<rml><head><script>throw new Error('broken-edit');</script></head><body/></rml>"), true);
	FString Seen;
	Host->Inspect = [&](Rml::ElementDocument&, Rml::Context&) { Seen = Eval("received"); };
	Load(Changed, true);
	TestEqual(TEXT("Correcting an invalid script recovers the last good JSON"), Seen, FString(TEXT("23:retry")));
	Load(Changed, false);
	TestEqual(TEXT("No state outside the watcher scope"), Seen, FString(TEXT("cold")));
	Load(Changed, true, TEXT("other.rml"));
	TestEqual(TEXT("No cross-file state"), Seen, FString(TEXT("cold")));

	Worker.EnqueueExecuteScript(Id, TEXT("vacuus.saveReloadState = () => { const x = {}; x.x = x; return x; };"),
		TEXT("circular.js"));
	Load(Changed, true, TEXT("other.rml"));
	TestEqual(TEXT("Cyclic JSON safely starts cold"), Seen, FString(TEXT("cold")));

	// Simulate the old sheet in memory. The file in DevUI has a 120px box.
	const TCHAR* File = TEXT("Tests/idle_gate_reload.rml");
	Host->Inspect = nullptr;
	Load(TEXT("<rml><head><style>#box{display:block;width:40px;}</style><script>var alive = 42;</script></head>")
		TEXT("<body><div id=\"box\"/></body></rml>"), false, File);
	TestFalse(TEXT("Navigation cannot enter the style path"), Worker.TryEnqueueStyleRefresh(Id, File));
	FVaCuusUIThread::WithLiveReloadState([&]()
	{
		Worker.EnqueueClearAssetCaches();
		TestTrue(TEXT("Stylesheet change stays in place"), Worker.TryEnqueueStyleRefresh(Id, File));
		return 1;
	}, true);
	bool bInspected = false;
	Host->Inspect = [&](Rml::ElementDocument& Doc, Rml::Context&)
	{
		bInspected = true;
		auto* Box = Doc.GetElementById("box");
		if (TestNotNull(TEXT("Existing box"), Box))
		{
			TestEqual(TEXT("Fresh RCSS geometry on the live node"), Box->GetOffsetWidth(), 120.f);
		}
		TestEqual(TEXT("Existing JS realm after CSS save"), Eval("typeof alive === 'number' ? alive : 0"), FString(TEXT("42")));
	};
	Worker.RunFrameInline();
	TestTrue(TEXT("Style update publishes a frame"), bInspected);
	TestEqual(TEXT("No new load completion"), Status->LoadCompletedSerial.load(), Serial);
	return true;
}
#endif
