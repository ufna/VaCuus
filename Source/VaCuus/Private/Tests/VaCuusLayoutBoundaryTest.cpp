// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "VaCuusEngine.h"

#include <RmlUi/Core.h>

#if WITH_DEV_AUTOMATION_TESTS

/**
 * PATCH #25 — `layout-boundary: on` LAYS OUT ONE SUBTREE, NOT THE DOCUMENT. Without it any layout change anywhere
 * re-formats the document from its root (ElementDocument::UpdateLayout), so a live dialog over a list of a few
 * hundred rows paid the list's full layout on every change in the dialog: about 14 ms a pass
 * (docs/buyer/perf-guide.md, "Layout boundaries").
 *
 * THE OBSERVABLE is ElementDocument::GetLayoutBoundaryStats: full passes, boundary-only passes, and escalations from
 * a boundary-only pass to a full one. Boxes are read too, so a boundary pass that skipped the work it owed fails here,
 * not just one that did too much.
 *
 * RESTORE THE BUG, each seen failing 2026-12-06 (Win64, UE 5.8):
 * - Make Element::DirtyLayout forward straight to the document again, child insertion and removal through it too.
 *   Step 1 reports full +1, boundary +0, and every escalation assertion reads 0: nothing is ever queued.
 * - Make ElementDocument::FormatLayoutBoundary skip SameOutputs. Step 3 reports full +0, boundary +1: #shrink grew to
 *   120px inside a parent that placed it at 50px, and nothing laid the parent out again.
 * - Make FormattingContext::RecordLayoutBoundary ask the layout box for its shrink-to-fit width again. Every #centered
 *   assertion reads 0,0: the measuring re-format overwrote the real layout.
 */
namespace VaCuusLayoutBoundaryTest
{
static const char* GContextName = "vacuus_layout_boundary_test";

class FLayoutCallback final : public Rml::Element
{
public:
	explicit FLayoutCallback(const Rml::String& Tag) : Rml::Element(Tag) {}

	Rml::Element* RemoveOnNextLayout = nullptr;

protected:
	virtual void OnLayout() override
	{
		if (Rml::Element* Child = RemoveOnNextLayout)
		{
			RemoveOnNextLayout = nullptr;
			Child->GetParentNode()->RemoveChild(Child);
		}
	}
};

/**
 * #backdrop is the modal backdrop shape: absolute, pinned to all four edges, so its box never depends on what is
 * inside it. #shrink is absolute with an auto width, so its box is its content's: a change inside must escalate.
 * #flexdrop is a modal backdrop centring its dialog: flex, edge-pinned, auto width.
 * #static is a boundary that cannot be one: in flow, not absolute or fixed. It warns once
 * and lays out the whole document on every change.
 */
static const char* GDocument = R"(<rml>
<head><style>
body { display: block; width: 100%; height: 100%; font-family: LatoLatin; }
#list { display: block; width: 100%; }
.row { display: block; height: 20px; }
.slab { display: block; height: 40px; }
#backdrop { display: block; position: absolute; top: 0px; right: 0px; bottom: 0px; left: 0px; layout-boundary: on; }
#grow { display: block; width: 100px; }
#after { display: block; height: 10px; }
#shrink { display: block; position: absolute; top: 0px; left: 0px; layout-boundary: on; }
#wide { display: block; width: 50px; height: 10px; }
#static { display: block; height: 50px; layout-boundary: on; }
#static-inner { display: block; }
#flexdrop { display: flex; position: absolute; top: 0px; right: 0px; bottom: 0px; left: 0px; align-items: center; justify-content: center; layout-boundary: on; }
#centered { display: block; width: 100px; height: 20px; }
#hidden-wrap { display: block; }
#nested { display: block; position: absolute; top: 0px; left: 0px; width: 100px; height: 60px; layout-boundary: on; }
#nested-child { display: block; width: 20px; height: 20px; }
layout-callback { display: flow-root; }
</style></head>
<body>
	<div id="list">
		<div class="row" id="row0">row 0</div>
		<div class="row" id="row1">row 1</div>
		<div class="row" id="row2">row 2</div>
	</div>
	<div id="backdrop">
		<div id="hidden-wrap"><div id="nested"><div id="nested-child"/></div></div>
		<div id="grow"/><div id="after"/><layout-callback id="callback"/>
	</div>
	<div id="shrink"><div id="wide"/></div>
	<div id="static"><div id="static-inner"/></div>
	<div id="flexdrop"><div id="centered"/></div>
</body>
</rml>)";
}	 // namespace VaCuusLayoutBoundaryTest

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusLayoutBoundaryTest, "VaCuus.Core.Layout.Boundary",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusLayoutBoundaryTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusLayoutBoundaryTest;

	if (!TestFalse(TEXT("RmlUi is down before the test"), FVaCuusEngine::Get().IsInitialized()))
	{
		return false;
	}

	Rml::ElementInstancerGeneric<FLayoutCallback> CallbackInstancer;
	FVaCuusEngine& Engine = FVaCuusEngine::Get();
	if (!TestTrue(TEXT("Initialized"), Engine.Initialize()))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		Engine.Shutdown();
	};

	Rml::Factory::RegisterElementInstancer("layout-callback", &CallbackInstancer);
	Rml::Context* Context = Rml::CreateContext(GContextName, Rml::Vector2i(400, 300));
	if (!TestNotNull(TEXT("Context"), Context))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		Rml::RemoveContext(GContextName);
	};

	// #static, once, at its first full pass; not again on the full passes after it.
	AddExpectedMessagePlain(TEXT("layout-boundary ignored"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);

	Rml::ElementDocument* Document = Context->LoadDocumentFromMemory(GDocument, "vacuus://layout_boundary.rml");
	if (!TestNotNull(TEXT("Document"), Document))
	{
		return false;
	}
	Document->Show();
	Context->Update();
	Context->Update();

	const auto FindElement = [this, Document](const char* Id) -> Rml::Element*
	{
		Rml::Element* Found = Document->GetElementById(Id);
		if (!Found)
		{
			AddError(FString::Printf(TEXT("no element '%s': the fixture document did not load as written"), UTF8_TO_TCHAR(Id)));
		}
		return Found;
	};

	Rml::Element* List = FindElement("list");
	Rml::Element* Grow = FindElement("grow");
	Rml::Element* After = FindElement("after");
	Rml::Element* Shrink = FindElement("shrink");
	Rml::Element* Wide = FindElement("wide");
	Rml::Element* StaticInner = FindElement("static-inner");
	Rml::Element* Row0 = FindElement("row0");
	Rml::Element* Centered = FindElement("centered");
	Rml::Element* HiddenWrap = FindElement("hidden-wrap");
	Rml::Element* NestedChild = FindElement("nested-child");
	FLayoutCallback* LayoutCallback = static_cast<FLayoutCallback*>(FindElement("callback"));
	if (!List || !Grow || !After || !Shrink || !Wide || !StaticInner || !Row0 || !Centered || !HiddenWrap || !NestedChild || !LayoutCallback)
	{
		return false;
	}

	// ---- 0. A FULL PASS LEAVES A FLEX BOUNDARY'S CONTENT WHERE FLEX PUT IT. ----
	//
	// A modal backdrop centring its dialog: flex, edge-pinned, auto width. Recording it once asked for
	// its shrink-to-fit width, which re-formatted the subtree in a 10000px measuring root after the real layout and
	// left #centered at the container's start: every dialog in the game drawn top-left.
	const auto TestCentered = [this, Centered](const TCHAR* What)
	{
		const Rml::Vector2f Offset = Centered->GetAbsoluteOffset(Rml::BoxArea::Border);
		TestEqual(FString::Printf(TEXT("%s: #centered x is centred in 400px (25)"), What), Offset.x, 150.0f);
		TestEqual(FString::Printf(TEXT("%s: #centered y is centred in 300px (25)"), What), Offset.y, 140.0f);
	};
	TestCentered(TEXT("after the first full pass"));

	using FStats = Rml::ElementDocument::LayoutBoundaryStats;
	const auto Report = [this](const TCHAR* Step, const FStats& Before, const FStats& Now)
	{
		AddInfo(FString::Printf(TEXT("%s: full +%d, boundary +%d, escalations +%d"), Step, Now.full_passes - Before.full_passes,
			Now.boundary_passes - Before.boundary_passes, Now.escalations - Before.escalations));
	};

	// ---- 1. A CHANGE INSIDE AN EDGE-PINNED BOUNDARY: that boundary alone. ----
	{
		const FStats Before = Document->GetLayoutBoundaryStats();
		const float AfterTop = After->GetAbsoluteOffset(Rml::BoxArea::Border).y;

		Grow->SetInnerRML("<div class=\"slab\"/>");
		Context->Update();

		const FStats Now = Document->GetLayoutBoundaryStats();
		Report(TEXT("inside #backdrop"), Before, Now);
		TestEqual(TEXT("inside #backdrop: (25) no full pass"), Now.full_passes, Before.full_passes);
		TestEqual(TEXT("inside #backdrop: one boundary pass"), Now.boundary_passes, Before.boundary_passes + 1);
		TestEqual(TEXT("inside #backdrop: no escalation"), Now.escalations, Before.escalations);
		// The work was done, not skipped: #grow took its new child's height, and its sibling moved down by it.
		TestEqual(TEXT("inside #backdrop: #grow is as tall as its new child"), Grow->GetBox().GetSize().y, 40.0f);
		TestEqual(TEXT("inside #backdrop: #after moved down by that height"), After->GetAbsoluteOffset(Rml::BoxArea::Border).y, AfterTop + 40.0f);
	}

	// ---- 2. A CHANGE OUTSIDE EVERY BOUNDARY: the whole document, as before the patch. ----
	{
		const FStats Before = Document->GetLayoutBoundaryStats();

		Row0->SetInnerRML("row 0, changed");
		Context->Update();

		const FStats Now = Document->GetLayoutBoundaryStats();
		Report(TEXT("outside"), Before, Now);
		TestEqual(TEXT("outside: one full pass"), Now.full_passes, Before.full_passes + 1);
		TestEqual(TEXT("outside: no boundary pass"), Now.boundary_passes, Before.boundary_passes);
	}

	// ---- 3. A CHANGE INSIDE A CONTENT-SIZED BOUNDARY: its box moved, so the whole document. ----
	{
		const FStats Before = Document->GetLayoutBoundaryStats();

		Wide->SetProperty("width", "120px");
		Context->Update();

		const FStats Now = Document->GetLayoutBoundaryStats();
		Report(TEXT("inside #shrink"), Before, Now);
		TestEqual(TEXT("inside #shrink: (25) escalates once"), Now.escalations, Before.escalations + 1);
		TestEqual(TEXT("inside #shrink: (25) escalates to one full pass"), Now.full_passes, Before.full_passes + 1);
		TestEqual(TEXT("inside #shrink: #shrink is as wide as its new content"), Shrink->GetBox().GetSize().x, 120.0f);
	}

	// ---- 4. A CHANGE INSIDE AN UNPOSITIONED BOUNDARY: never recorded, so the whole document. ----
	{
		const FStats Before = Document->GetLayoutBoundaryStats();

		StaticInner->SetInnerRML("<div class=\"slab\"/>");
		Context->Update();

		const FStats Now = Document->GetLayoutBoundaryStats();
		Report(TEXT("inside #static"), Before, Now);
		TestEqual(TEXT("inside #static: escalates once"), Now.escalations, Before.escalations + 1);
		TestEqual(TEXT("inside #static: one full pass"), Now.full_passes, Before.full_passes + 1);
		TestEqual(TEXT("inside #static: #static-inner laid out"), StaticInner->GetBox().GetSize().y, 40.0f);
	}

	// ---- 5. A CHANGE INSIDE AND ONE OUTSIDE IN THE SAME FRAME: one full pass covers both. ----
	{
		const FStats Before = Document->GetLayoutBoundaryStats();

		Grow->SetInnerRML("");
		Row0->SetInnerRML("row 0");
		Context->Update();

		const FStats Now = Document->GetLayoutBoundaryStats();
		Report(TEXT("inside and outside"), Before, Now);
		TestEqual(TEXT("inside and outside: one full pass"), Now.full_passes, Before.full_passes + 1);
		TestEqual(TEXT("inside and outside: no boundary pass"), Now.boundary_passes, Before.boundary_passes);
		TestEqual(TEXT("inside and outside: #grow emptied"), Grow->GetBox().GetSize().y, 0.0f);
	}

	// ---- 6. A CHANGE INSIDE A FLEX BOUNDARY: that boundary alone, its content still centred. ----
	{
		const FStats Before = Document->GetLayoutBoundaryStats();

		// 20px, as tall as #centered: nothing overflows, so #flexdrop's outputs stay put.
		Centered->SetInnerRML("<div class=\"row\"/>");
		Context->Update();

		const FStats Now = Document->GetLayoutBoundaryStats();
		Report(TEXT("inside #flexdrop"), Before, Now);
		TestEqual(TEXT("inside #flexdrop: (25) no full pass"), Now.full_passes, Before.full_passes);
		TestEqual(TEXT("inside #flexdrop: one boundary pass"), Now.boundary_passes, Before.boundary_passes + 1);
		TestCentered(TEXT("after a boundary pass"));
	}

	// Hiding the wrapper only formats the outer boundary, so the nested boundary still has a record
	// with the current document generation. A later update must still skip the hidden subtree.
	{
		const FStats BeforeHide = Document->GetLayoutBoundaryStats();
		HiddenWrap->SetProperty("display", "none");
		Context->Update();

		const FStats BeforeChange = Document->GetLayoutBoundaryStats();
		TestEqual(TEXT("hiding the nested boundary uses the outer boundary"), BeforeChange.boundary_passes, BeforeHide.boundary_passes + 1);
		TestEqual(TEXT("hiding the nested boundary keeps the full-pass generation"), BeforeChange.full_passes, BeforeHide.full_passes);
		TestEqual(TEXT("nested child starts 20px wide"), NestedChild->GetBox().GetSize().x, 20.0f);

		NestedChild->SetProperty("width", "35px");
		Context->Update();
		const FStats Now = Document->GetLayoutBoundaryStats();
		TestEqual(TEXT("hidden nested boundary is skipped"), Now.boundary_passes, BeforeChange.boundary_passes);
		TestEqual(TEXT("hidden nested boundary needs no full pass"), Now.full_passes, BeforeChange.full_passes);
		TestEqual(TEXT("hidden nested child keeps its previous geometry"), NestedChild->GetBox().GetSize().x, 20.0f);

		HiddenWrap->RemoveProperty("display");
		Context->Update();
		TestEqual(TEXT("showing the nested boundary applies its new geometry"), NestedChild->GetBox().GetSize().x, 35.0f);
	}

	// A native layout callback can change the DOM outside the formatted subtree.
	{
		const FStats Before = Document->GetLayoutBoundaryStats();
		TestEqual(TEXT("outside list starts with three rows"), List->GetBox().GetSize().y, 60.0f);
		LayoutCallback->RemoveOnNextLayout = Row0;
		Grow->SetInnerRML("<div class=\"slab\"/>");
		Context->Update();

		const FStats Now = Document->GetLayoutBoundaryStats();
		TestEqual(TEXT("layout callback removed an outside row"), List->GetNumChildren(), 2);
		TestEqual(TEXT("the outside invalidation causes a full pass"), Now.full_passes, Before.full_passes + 1);
		TestEqual(TEXT("the outside list has the geometry of two rows"), List->GetBox().GetSize().y, 40.0f);
	}

	return true;
}

#endif	// WITH_DEV_AUTOMATION_TESTS
