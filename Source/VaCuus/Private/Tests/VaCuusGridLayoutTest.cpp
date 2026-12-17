// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "VaCuusEngine.h"

#include <RmlUi/Core.h>

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusGridLayoutTest, "VaCuus.Core.Layout.GridCalc",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusGridLayoutTest::RunTest(const FString& Parameters)
{
	FVaCuusEngine& Engine = FVaCuusEngine::Get();
	if (!TestFalse(TEXT("RmlUi is down before the test"), Engine.IsInitialized()) || !TestTrue(TEXT("Initialized"), Engine.Initialize()))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		Engine.Shutdown();
	};

	Rml::Context* Context = Rml::CreateContext("grid-layout", Rml::Vector2i(400, 300));
	if (!TestNotNull(TEXT("Context"), Context))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		Rml::RemoveContext("grid-layout");
	};

	const char* Markup = R"(<rml>
<head><style>
body { display: block; width: 100%; height: 100%; font-size: 10px; --pad: 10dp; }
#board { display: grid; width: calc(100% - var(--pad) * 2);
    grid-template-columns: 60px 1fr 2fr; grid-template-rows: 40px 30px; gap: 5px 10px; grid-auto-rows: 20px; }
#pinned { grid-column: 2 / span 2; grid-row: 1; }
#footer { grid-column: 1 / -1; height: calc(100% - 2px); }
#mixed { display: block; width: calc((100% - 2em) / 2); height: calc(2 * 5dp + 50%); }
#cards { display: grid; width: 100%; grid-template-columns: repeat(auto-fit, minmax(100px, 1fr)); gap: 10px; }
#short { height: 30px; }
#tall { height: 50px; }
#reserve { display: grid; width: 100%; grid-template-columns: repeat(2, 1fr); grid-auto-rows: 20px; }
#double { grid-row: span 2; }
#last { grid-column: 2; grid-row: 1; }
#transpose { display: grid; grid-auto-flow: column; grid-template-rows: repeat(2, 20px);
    grid-auto-columns: calc(25% + 10px); column-gap: calc(1% + 1px); }
#anchor { width: 40px; height: 10px; justify-self: end; align-self: center; }
#named { display: grid; width: 100%; font-size: 16px; --boost: 2dp; gap: 4px 10px;
    grid-template-areas: "head head head" "rail view view" "rail end end";
    grid-template-rows: 24px 40px 32px; grid-template-columns: [edge] 80px [middle] 1fr 1fr [finish]; }
#view { grid-area: view; font-size: calc(125% + var(--boost)); line-height: calc(150% + 1px);
    letter-spacing: calc(1em - 20px); border-width: calc(1dp + 2px); border-radius: calc(1em / 2); }
#head { grid-area: head; }
#rail { grid-area: rail; }
#end { grid-area: end; }
#badge { grid-area: 2 / 1 / 4 / 4; grid-column-start: middle; grid-column-end: finish;
    place-self: center start; width: 12px; height: 12px; }
#template { display: grid; grid: "title title" 32px "left right" 30px / 60px 1fr; gap: 5px; }
#right { grid-area: right; }
#title { grid-area: title; }
</style></head>
<body>
<div id="board"><div id="first"/><div id="pinned"/><div/><div id="share"/><div id="footer"/></div>
<div id="mixed"/>
<div id="cards"><div id="short"/><div id="tall"/></div>
<div id="reserve"><div id="double"/><div id="middle"/><div id="last"/></div>
<div id="transpose"><div/><div/><div id="anchor"/></div>
<div id="named"><div id="view"/><div id="head"/><div id="end"/><div id="rail"/><div id="badge"/></div>
<div id="template"><div id="right"/><div id="title"/></div>
</body></rml>)";

	Rml::ElementDocument* Document = Context->LoadDocumentFromMemory(Markup, "vacuus://grid_layout.rml");
	if (!TestNotNull(TEXT("Document"), Document))
	{
		return false;
	}
	Document->Show();
	const auto CheckBox = [this, Document](const char* Id, float X, float Y, float W, float H)
	{
		Rml::Element* Item = Document->GetElementById(Id);
		if (!TestNotNull(UTF8_TO_TCHAR(Id), Item))
		{
			return;
		}
		const Rml::Vector2f Offset = Item->GetRelativeOffset(Rml::BoxArea::Border);
		const Rml::Vector2f Size = Item->GetBox().GetSize();
		const FString Label(UTF8_TO_TCHAR(Id));
		TestEqual(Label + TEXT(" x"), Offset.x, X, 0.01f);
		TestEqual(Label + TEXT(" y"), Offset.y, Y, 0.01f);
		TestEqual(Label + TEXT(" width"), Size.x, W, 0.01f);
		TestEqual(Label + TEXT(" height"), Size.y, H, 0.01f);
	};
	Context->Update();
	Context->Update();
	CheckBox("board", 0, 0, 380, 100);
	CheckBox("first", 0, 0, 60, 40);
	CheckBox("pinned", 70, 0, 310, 40);
	CheckBox("share", 70, 45, 100, 30);
	CheckBox("footer", 0, 80, 380, 18);
	CheckBox("mixed", 0, 100, 190, 160);
	CheckBox("short", 0, 0, 195, 30);
	CheckBox("tall", 205, 0, 195, 50);
	CheckBox("double", 0, 0, 200, 40);
	CheckBox("middle", 200, 20, 200, 20);
	CheckBox("last", 200, 0, 200, 20);
	CheckBox("anchor", 185, 5, 40, 10);

	CheckBox("head", 0, 0, 400, 24);
	CheckBox("rail", 0, 28, 80, 76);
	CheckBox("end", 90, 72, 310, 32);
	CheckBox("view", 90, 28, 304, 34);
	CheckBox("badge", 90, 60, 12, 12);
	CheckBox("right", 65, 37, 335, 30);
	CheckBox("title", 0, 0, 400, 32);
	auto* Grid = Document->GetElementById("named");
	auto* View = Document->GetElementById("view");
	if (TestNotNull(TEXT("Named grid"), Grid) && TestNotNull(TEXT("Named item"), View))
	{
		const auto& Style = View->GetComputedValues();
		TestEqual(TEXT("Parent-relative font size"), Style.font_size(), 22.f);
		TestEqual(TEXT("Font-relative line height"), Style.line_height().value, 34.f);
		TestEqual(TEXT("Letter spacing"), Style.letter_spacing(), 2.f);
		TestEqual(TEXT("Border radius"), Style.border_top_left_radius(), 11.f);
		TestTrue(TEXT("Update font variable"), Grid->SetProperty("--boost", "4dp"));
		Context->Update();
		TestEqual(TEXT("Recompute font before dependent lengths"), Style.font_size(), 24.f);
		TestEqual(TEXT("Updated line height"), Style.line_height().value, 37.f);
		TestEqual(TEXT("Updated spacing"), Style.letter_spacing(), 4.f);
	}

	Context->SetDimensions(Rml::Vector2i(700, 500));
	Context->Update();
	CheckBox("share", 70, 45, 200, 30);
	CheckBox("mixed", 0, 100, 340, 260);
	CheckBox("tall", 355, 0, 345, 50);
	Context->SetDensityIndependentPixelRatio(2.f);
	Context->Update();
	CheckBox("board", 0, 0, 660, 100);
	CheckBox("mixed", 0, 100, 340, 270);
	CheckBox("view", 90, 28, 602, 32);
	if (View)
	{
		TestEqual(TEXT("DPI refreshes font calculation"), View->GetComputedValues().font_size(), 28.f);
		TestEqual(TEXT("DPI refreshes border"), View->GetComputedValues().border_left_width(), 4.f);
	}
	Context->SetDimensions(Rml::Vector2i(180, 300));
	Context->Update();
	CheckBox("tall", 0, 40, 180, 50);

	if (Rml::Element* Board = Document->GetElementById("board"))
	{
		TestTrue(TEXT("Two-axis content alignment"), Board->SetProperty("place-content", "end center"));
		TestTrue(TEXT("Percentage corner with offset"), Board->SetProperty("border-radius", "calc(50% - 1dp)"));
		Context->Update();
		TestTrue(TEXT("Content alignment expands in CSS order"),
			Board->GetComputedValues().align_content() == Rml::Style::AlignContent::FlexEnd &&
			Board->GetComputedValues().justify_content() == Rml::Style::JustifyContent::Center);
		TestEqual(TEXT("Radius uses short side"), Board->GetComputedValues().border_top_left_radius(), 48.f);
		TestTrue(TEXT("Replace expression"), Board->SetProperty("width", "50%"));
		Context->Update();
		CheckBox("board", 0, 0, 90, 100);
		TestEqual(TEXT("Radius follows width after resize"), Board->GetComputedValues().border_top_left_radius(), 43.f);
		TestTrue(TEXT("Restore fixed radius"), Board->SetProperty("border-radius", "4px"));
		TestTrue(TEXT("CSS border"), Board->SetProperty("border", "#fa0 solid 2px"));
		Context->Update();
		TestEqual(TEXT("Percentage no longer applies"), Board->GetComputedValues().border_top_left_radius(), 4.f);
		TestEqual(TEXT("Stroke applies"), Board->GetComputedValues().border_right_width(), 2.f);
		TestTrue(TEXT("Remove border"), Board->SetProperty("border", "none"));
		Context->Update();
		TestEqual(TEXT("Stroke removed"), Board->GetComputedValues().border_right_width(), 0.f);
	}

	const auto Reject = [this](const char* Name, const char* Value)
	{
		const Rml::PropertyDefinition* Definition = Rml::StyleSheetSpecification::GetProperty(Name);
		if (TestNotNull(UTF8_TO_TCHAR(Name), Definition))
		{
			Rml::Property Property;
			TestFalse(UTF8_TO_TCHAR(Value), Definition->ParseValue(Property, Value));
		}
	};
	Reject("width", "calc(50% / 0)");
	Reject("left", "calc(10px * 2px)");
	Reject("height", "calc(10px + 2)");
	Reject("grid-template-columns", "repeat(999999, 1fr)");
	Reject("grid-template-columns", "-25% 1fr");
	Reject("grid-template-rows", "minmax(10px, 20%)");
	Reject("grid-template-areas", "\"a a\" \"a .\"");
	Reject("grid-template-areas", "\"a b\" \"c\"");
	Reject("grid-column-start", "span 0");
	Reject("grid-template-columns", "[broken 1fr");
	Reject("letter-spacing", "calc(50% - 1px)");
	Reject("border-top-width", "calc(10% - 10% + 2px)");
	Reject("font-size", "calc(2em * 4dp)");
	Rml::PropertyDictionary Parsed;
	TestFalse(TEXT("Reject empty span"), Rml::StyleSheetSpecification::ParsePropertyDeclaration(Parsed, "grid-row", "span 0"));
	TestFalse(TEXT("Reject extra area edge"), Rml::StyleSheetSpecification::ParsePropertyDeclaration(Parsed, "grid-area", "1/2/3/4/5"));
	TestFalse(TEXT("Reject malformed last track"), Rml::StyleSheetSpecification::ParsePropertyDeclaration(Parsed, "grid-template", "22px / bad"));
	TestTrue(TEXT("Grid shorthand rejection is atomic"), Parsed.GetProperties().empty());
	TestFalse(TEXT("Reject unsupported border style"),
		Rml::StyleSheetSpecification::ParsePropertyDeclaration(Parsed, "border", "3px dashed red"));
	TestTrue(TEXT("Unsupported border leaves no partial width"), Parsed.GetProperties().empty());
	return true;
}

#endif
