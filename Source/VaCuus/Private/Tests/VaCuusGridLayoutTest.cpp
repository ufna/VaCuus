// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.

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
</style></head>
<body>
<div id="board"><div id="first"/><div id="pinned"/><div/><div id="share"/><div id="footer"/></div>
<div id="mixed"/>
<div id="cards"><div id="short"/><div id="tall"/></div>
<div id="reserve"><div id="double"/><div id="middle"/><div id="last"/></div>
<div id="transpose"><div/><div/><div id="anchor"/></div>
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

	Context->SetDimensions(Rml::Vector2i(700, 500));
	Context->Update();
	CheckBox("share", 70, 45, 200, 30);
	CheckBox("mixed", 0, 100, 340, 260);
	CheckBox("tall", 355, 0, 345, 50);
	Context->SetDensityIndependentPixelRatio(2.f);
	Context->Update();
	CheckBox("board", 0, 0, 660, 100);
	CheckBox("mixed", 0, 100, 340, 270);
	Context->SetDimensions(Rml::Vector2i(180, 300));
	Context->Update();
	CheckBox("tall", 0, 40, 180, 50);

	if (Rml::Element* Board = Document->GetElementById("board"))
	{
		TestTrue(TEXT("Replace expression"), Board->SetProperty("width", "50%"));
		Context->Update();
		CheckBox("board", 0, 0, 90, 100);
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
	Reject("grid-row", "span 0");
	return true;
}

#endif
