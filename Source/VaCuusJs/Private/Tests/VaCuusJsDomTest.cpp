// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "VaCuusJsDomTestRig.h"
#include "Misc/ScopeExit.h"

#include <RmlUi/Core/Factory.h>

/*
 * THE DOM FACADE, END TO END (M4 Task 4 spec 3.9 / plan 4.2): every RmlUi call
 * the facade makes is UI-thread-only, so unlike the pump's library-level tests
 * these all boot the REAL UI thread with a REAL Rml::Context and document --
 * the M3b probe-host pattern (VaCuusModelTestHost.h) -- and drive JS through
 * closures executed at the top of the script host's PumpFrame, ON that thread.
 * The test thread only enqueues closures and reads results after the
 * closure-serial handshake (FDomTestRig::RunOnUI, VaCuusJsDomTestRig.h --
 * scaffolding shared with the Task 5 event tests) has ordered them.
 */

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusJsDomFacadeTest, "VaCuus.Js.Dom.Facade",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusJsDomCreateElementLowercaseTest, "VaCuus.Js.Dom.CreateElementLowercase",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusJsDomScrollIntoViewTest, "VaCuus.Js.Dom.ScrollIntoView",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusJsDomScrollOffsetTest, "VaCuus.Js.Dom.ScrollOffset",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusJsDomFocusTest, "VaCuus.Js.Dom.Focus",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusJsDomTwoViewIsolationTest, "VaCuus.Js.Dom.TwoViewIsolation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusJsDomReceiverDestroyedTest, "VaCuus.Js.Dom.ReceiverDestroyedMidCall",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusJsDomCacheHygieneTest, "VaCuus.Js.Dom.CacheHygiene",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusJsDomGeometryTest, "VaCuus.Js.Dom.Geometry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusJsDomGeometryFlushTest, "VaCuus.Js.Dom.GeometryFlush",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/**
 * The facade surface on one real document: identity (`===` across lookups),
 * traversal, attributes, the classList staleness trap observed from BOTH
 * sides, the style proxy's copy-at-once get and parse-success set, the two
 * querySelector deviations, the full detached lifecycle
 * (createElement -> configure -> append -> removeChild -> re-append), and
 * dead handles reading null/false/undefined -- never throwing -- after
 * remove() and after an innerRML subtree replacement.
 */
bool FVaCuusJsDomFacadeTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusJsDomTest;

	FDomTestRig Rig;
	const FDomTestRig::EBoot Boot = Rig.Boot(*this);
	if (Boot != FDomTestRig::EBoot::Ok)
	{
		return Boot == FDomTestRig::EBoot::Skip;
	}

	// No text nodes anywhere, so no font is needed and no layout warning can
	// fire; single-line body so the tree is exactly the elements named.
	static const TCHAR* GDocument = TEXT(R"(<rml>
<head><style>body { display: block; } div { display: block; }</style></head>
<body><div id="root" class="rootclass"><div id="kid" class="a"><div id="grandkid" class="deep"/></div><div id="sib"/></div></body>
</rml>)");

	FDomProbeHost* Probe = nullptr;
	const uint32 ViewId = Rig.AddViewWithDocument(Probe, TEXT("vacuus_jsdom_facade"), GDocument);

	// Bind the real document to the view's context through the test-only host
	// entry (production wiring is Task 6's OnDocumentReady).
	bool bBound = false;
	Rig.RunOnUI([&bBound, Probe, ViewId]()
		{
			Rml::ElementDocument* Document = Probe->GetDocument();
			bBound = Document != nullptr;
			FWrappedDomHost::Inner->BindDocumentForTest(ViewId, Document);
		});
	if (!TestTrue(TEXT("the document loaded and bound"), bBound))
	{
		return false;
	}

	// A: identity and traversal. getElementById twice ==='s, querySelector of
	// the same node is the same wrapper, parentNode of a top-level element IS
	// the document wrapper, and document.body === document (the RmlUi collapse).
	TestEqual(TEXT("identity + traversal"),
		Rig.Eval(ViewId,
			"const root = document.getElementById('root');"
			"const again = document.getElementById('root');"
			"const viaQ = document.querySelector('#root');"
			"[root === again, root === viaQ, root.tagName, root.id,"
			" root.parentNode === document, document.body === document,"
			" root.children.length, root.children[0].id,"
			" root.children[0] === document.getElementById('kid'),"
			" document.getElementById('nope')].map(String).join('|')"),
		FString(TEXT("true|true|div|root|true|true|2|kid|true|null")));

	// B: classList over SetClass/IsClassSet -- and the class ATTRIBUTE going
	// stale, observed from JS. The C++ half below observes the same divergence
	// through GetClassNames() vs GetAttribute("class") (Element.cpp:258-276).
	TestEqual(TEXT("classList vs the stale class attribute"),
		Rig.Eval(ViewId,
			"const kid = document.getElementById('kid');"
			"kid.classList.add('marked');"
			"const r = [kid.classList.contains('marked'), kid.getAttribute('class')];"
			"r.push(kid.classList.toggle('marked'));"	 // off -> false
			"r.push(kid.classList.toggle('marked'));"	 // on -> true
			"kid.classList.remove('a');"
			"r.push(kid.classList.contains('a'), kid.getAttribute('class'));"
			"r.map(String).join('|')"),
		FString(TEXT("true|a|false|true|false|a")));

	FString ClassNamesSeen, ClassAttributeSeen;
	Rig.RunOnUI([&ClassNamesSeen, &ClassAttributeSeen, Probe]()
		{
			Rml::Element* Kid = Probe->GetDocument()->GetElementById("kid");
			ClassNamesSeen = UTF8_TO_TCHAR(Kid->GetClassNames().c_str());
			ClassAttributeSeen = UTF8_TO_TCHAR(Kid->GetAttribute<Rml::String>("class", "<none>").c_str());
		});
	TestEqual(TEXT("GetClassNames tells the truth (a removed, marked on)"), ClassNamesSeen, FString(TEXT("marked")));
	TestEqual(TEXT("the class attribute is stale -- BOTH sides of the trap observed"), ClassAttributeSeen,
		FString(TEXT("a")));

	// C: the style proxy. The first read is copied at once (Element.h:187-193's
	// invalidation contract): a later write -- an RmlUi call that invalidates
	// the Property* -- must not reach back into the already-returned string.
	// setProperty returns parse success; the failed parse also logs RmlUi's
	// syntax-error warning, expected exactly once.
	AddExpectedMessagePlain(TEXT("Syntax error parsing inline property declaration"), ELogVerbosity::Warning,
		EAutomationExpectedMessageFlags::Contains, 1);
	TestEqual(TEXT("style: copy-at-once get, parse-success set"),
		Rig.Eval(ViewId,
			"kid.style.width = '123px';"
			"const w = kid.style.width;"
			"kid.style.width = '55px';"
			"const ok = kid.style.setProperty('height', '10px');"
			"const bad = kid.style.setProperty('width', 'garbage-value');"
			"kid.style.removeProperty('height');"
			"[w, kid.style.width, ok, bad].map(String).join('|')"),
		FString(TEXT("123px|55px|true|false")));

	FString WidthViaDom;
	Rig.RunOnUI([&WidthViaDom, Probe]()
		{
			// The DOM-side read of the same property -- copied at once, same rule.
			Rml::Element* Kid = Probe->GetDocument()->GetElementById("kid");
			const Rml::Property* Width = Kid->GetProperty("width");
			WidthViaDom = Width != nullptr ? UTF8_TO_TCHAR(Width->ToString().c_str()) : TEXT("<null>");
		});
	TestEqual(TEXT("the DOM probe agrees with the proxy"), WidthViaDom, FString(TEXT("55px")));

	// D: the two documented deviations, pinned. querySelector never matches the
	// element itself (Element.cpp:1540-1546 recurses over children only);
	// closest starts at the PARENT (Element.cpp:1077-1090), so an element never
	// closest-matches its own selector the way DOM's closest() would.
	TestEqual(TEXT("querySelector/closest deviations"),
		Rig.Eval(ViewId,
			"[root.querySelector('#root'),"			// self: never matches -> null
			" root.querySelector('#kid') === kid,"
			" kid.closest('#kid'),"					// self: excluded -> null
			" kid.closest('#root') === root,"
			" kid.closest('div') === root,"			// first div ANCESTOR, not kid itself
			" root.querySelectorAll('div').length].map(String).join('|')"),
		FString(TEXT("null|true|null|true|true|3")));

	// E: the detached lifecycle. createElement owns; configuring a detached
	// node works; appendChild moves ownership into the parent and returns the
	// SAME wrapper; removeChild returns it OWNING again (still fully alive);
	// re-appending elsewhere works; insertBefore orders; and the cycle guard
	// refuses ancestor-into-descendant as null.
	TestEqual(TEXT("detached lifecycle"),
		Rig.Eval(ViewId,
			"const fresh = document.createElement('div');"
			"fresh.id = 'fresh';"
			"fresh.setAttribute('data-x', '1');"
			"fresh.style.width = '10px';"
			"const r0 = [fresh.parentNode, document.getElementById('fresh')];"
			"const ret = root.appendChild(fresh);"
			"const r1 = [ret === fresh, fresh.parentNode === root,"
			"            document.getElementById('fresh') === fresh, root.children.length];"
			"const back = root.removeChild(fresh);"
			"const r2 = [back === fresh, fresh.parentNode, document.getElementById('fresh'),"
			"            fresh.id, fresh.getAttribute('data-x'), fresh.style.width];"
			"const sib = document.getElementById('sib');"
			"sib.appendChild(fresh);"
			"const r3 = [fresh.parentNode === sib, sib.children[0] === fresh];"
			"const first = document.createElement('div'); first.id = 'first';"
			"root.insertBefore(first, kid);"
			"const r4 = [root.children[0] === first, root.children.length];"
			"const r5 = [root.appendChild(root.parentNode), kid.appendChild(root)];"	 // cycles: refused as null
			"r0.concat(r1, r2, r3, r4, r5).map(String).join('|')"),
		FString(TEXT("null|null|true|true|true|3|true|null|null|fresh|1|10px|true|true|true|3|null|null")));

	// F: innerRML set destroys the replaced children synchronously
	// (Element.cpp:1167-1177 discards each RemoveChild return;
	// rmlui-scripting.md section 6): the grandkid wrapper reads dead through
	// its ENTIRE surface before the setter even returns, and nothing throws.
	TestEqual(TEXT("dead handles after innerRML replacement -- null everywhere, no throw"),
		Rig.Eval(ViewId,
			"const g = document.getElementById('grandkid');"
			"kid.innerRML = '<div id=\"newkid\"/>';"
			"const dead = [g.id, g.tagName, g.parentNode, g.innerRML, g.getAttribute('class'),"
			" g.classList.contains('deep'), g.style.width, g.querySelector('div'),"
			" g.querySelectorAll('div').length, g.closest('div'),"
			" g.appendChild(document.createElement('div')), g.removeChild(kid), g.children.length];"
			"let threw = 'no-throw';"
			"try { g.remove(); g.setAttribute('a','b'); g.removeAttribute('a'); g.style.width = '5px';"
			"      g.classList.add('x'); g.id = 'zz'; g.innerRML = 'x'; }"
			"catch (e) { threw = 'threw:' + e; }"
			"const after = [kid.children.length, kid.children[0] === document.getElementById('newkid'),"
			"               kid.innerRML.includes('newkid')];"
			"dead.concat([threw], after).map(String).join('|')"),
		FString(TEXT("null|null|null|null|null|false|null|null|0|null|null|null|0|no-throw|1|true|true")));

	// G: remove() kills -- the element, its subtree (fresh lives inside sib),
	// and every lookup path to them.
	TestEqual(TEXT("remove() kills the subtree and its handles"),
		Rig.Eval(ViewId,
			"sib.remove();"
			"[sib.id, document.getElementById('sib'), fresh.id, root.children.length].map(String).join('|')"),
		FString(TEXT("null|null|null|2")));

	TestEqual(TEXT("no JS error anywhere in the run"), FWrappedDomHost::Inner->GetRuntime()->GetNumErrors(), uint64(0));
	return true;
}

/**
 * E1, RESTORE-THE-BUG (spec 3.9 / rmlui-scripting.md section 2): instancer
 * names are registered lowercased but looked up verbatim (Factory.cpp:297 vs
 * :302), and the Element ctor's lowercase assert (Element.cpp:76) is compiled
 * out under NDEBUG -- so an uppercase tag silently instances a generic element
 * that no RCSS rule ever matches. Green half: the facade's createElement('DIV')
 * lowercases, and the `div { width: 123px; }` rule applies -- observed through
 * a property the rule sets, read back through GetProperty on both sides of the
 * seam. Red half: the SAME element instanced with the lowercase dropped --
 * Factory::InstanceElement("DIV") directly, exactly what createElement would do
 * without its ToLower line -- and the style does NOT apply.
 */
bool FVaCuusJsDomCreateElementLowercaseTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusJsDomTest;

	FDomTestRig Rig;
	const FDomTestRig::EBoot Boot = Rig.Boot(*this);
	if (Boot != FDomTestRig::EBoot::Ok)
	{
		return Boot == FDomTestRig::EBoot::Skip;
	}

	static const TCHAR* GDocument = TEXT(R"(<rml>
<head><style>body { display: block; } div { display: block; width: 123px; }</style></head>
<body><div id="mount"/></body>
</rml>)");

	FDomProbeHost* Probe = nullptr;
	const uint32 ViewId = Rig.AddViewWithDocument(Probe, TEXT("vacuus_jsdom_e1"), GDocument);

	bool bBound = false;
	Rig.RunOnUI([&bBound, Probe, ViewId]()
		{
			Rml::ElementDocument* Document = Probe->GetDocument();
			bBound = Document != nullptr;
			FWrappedDomHost::Inner->BindDocumentForTest(ViewId, Document);
		});
	if (!TestTrue(TEXT("the document loaded and bound"), bBound))
	{
		return false;
	}

	// GREEN: through the facade, with the deliberately-wrong case.
	TestEqual(TEXT("the facade lowercased the tag"),
		Rig.Eval(ViewId,
			"const el = document.createElement('DIV');"
			"el.id = 'green';"
			"document.getElementById('mount').appendChild(el);"
			"el.tagName"),
		FString(TEXT("div")));

	// RED: the lowercase dropped -- the raw Factory call createElement wraps
	// (ElementDocument.cpp:427-430), fed the tag verbatim. No assert fires
	// (NDEBUG); the element simply exists with tag "DIV".
	Rig.RunOnUI([Probe]()
		{
			Rml::ElementPtr Raw = Rml::Factory::InstanceElement(nullptr, "DIV", "DIV", Rml::XMLAttributes());
			Raw->SetId("red");
			Probe->GetDocument()->GetElementById("mount")->AppendChild(std::move(Raw));
		});

	// One recorded frame has passed per closure (the record loop's
	// Context::Update follows the pump in the same frame), so both elements'
	// style definitions are resolved by now. Probe both sides.
	FString GreenTag, RedTag, GreenWidth, RedWidth;
	Rig.RunOnUI([&, Probe]()
		{
			Rml::ElementDocument* Document = Probe->GetDocument();
			Rml::Element* Green = Document->GetElementById("green");
			Rml::Element* Red = Document->GetElementById("red");
			if (Green != nullptr)
			{
				GreenTag = UTF8_TO_TCHAR(Green->GetTagName().c_str());
				const Rml::Property* Width = Green->GetProperty("width");
				GreenWidth = Width != nullptr ? UTF8_TO_TCHAR(Width->ToString().c_str()) : TEXT("<null>");
			}
			if (Red != nullptr)
			{
				RedTag = UTF8_TO_TCHAR(Red->GetTagName().c_str());
				const Rml::Property* Width = Red->GetProperty("width");
				RedWidth = Width != nullptr ? UTF8_TO_TCHAR(Width->ToString().c_str()) : TEXT("<null>");
			}
		});

	TestEqual(TEXT("green: tag is lowercase"), GreenTag, FString(TEXT("div")));
	TestEqual(TEXT("green: the div rule applied"), GreenWidth, FString(TEXT("123px")));
	TestEqual(TEXT("green via the proxy too"), Rig.Eval(ViewId, "document.getElementById('green').style.width"),
		FString(TEXT("123px")));

	TestEqual(TEXT("red: the uppercase tag survived instancing verbatim"), RedTag, FString(TEXT("DIV")));
	TestNotEqual(TEXT("red: the SAME rule does NOT apply -- the E1 silent miss, observed"), RedWidth,
		FString(TEXT("123px")));
	AddInfo(FString::Printf(TEXT("red element's width resolved to '%s' (the rule's value is 123px)"), *RedWidth));

	TestEqual(TEXT("no JS error anywhere in the run"), FWrappedDomHost::Inner->GetRuntime()->GetNumErrors(), uint64(0));
	return true;
}

/**
 * scrollIntoView over a real scroll container: the DOM defaults, the boolean
 * overload, "nearest" leaving an already-visible element alone, an unknown
 * keyword falling back instead of throwing, a throwing getter propagating, and
 * a dead handle staying a no-op.
 *
 * The context's default scroll behavior is forced to Instant for the duration:
 * "auto" defers to it (that IS the mapping under test), and RmlUi's own default
 * is smooth, which would make every offset below a function of wall time.
 */
bool FVaCuusJsDomScrollIntoViewTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusJsDomTest;

	FDomTestRig Rig;
	const FDomTestRig::EBoot Boot = Rig.Boot(*this);
	if (Boot != FDomTestRig::EBoot::Ok)
	{
		return Boot == FDomTestRig::EBoot::Skip;
	}

	// Six 50px rows in a 100px scroll box: content 300, so the offset saturates
	// at 200 and every expectation below is arithmetic, not a measurement.
	// No text nodes anywhere, so no font is needed and no layout warning fires.
	static const TCHAR* GDocument = TEXT(R"(<rml>
<head><style>
body { display: block; }
#box { display: block; height: 100px; overflow-y: auto; }
div.row { display: block; height: 50px; }
#hbox { display: block; width: 100px; height: 50px; overflow-x: auto; white-space: nowrap; }
span.col { display: inline-block; width: 50px; height: 50px; }
</style></head>
<body><div id="box"><div class="row" id="r0"/><div class="row" id="r1"/><div class="row" id="r2"/><div class="row" id="r3"/><div class="row" id="r4"/><div class="row" id="r5"/></div>
<div id="hbox"><span class="col" id="c0"/><span class="col" id="c1"/><span class="col" id="c2"/><span class="col" id="c3"/><span class="col" id="c4"/><span class="col" id="c5"/></div></body>
</rml>)");

	FDomProbeHost* Probe = nullptr;
	const uint32 ViewId = Rig.AddViewWithDocument(Probe, TEXT("vacuus_jsdom_scroll"), GDocument);

	bool bBound = false;
	Rig.RunOnUI([&bBound, Probe, ViewId]()
		{
			Rml::ElementDocument* Document = Probe->GetDocument();
			bBound = Document != nullptr;
			if (Rml::Context* Context = Probe->GetContext())
			{
				Context->SetDefaultScrollBehavior(Rml::ScrollBehavior::Instant, 1.0f);
			}
			FWrappedDomHost::Inner->BindDocumentForTest(ViewId, Document);
		});
	if (!TestTrue(TEXT("the document loaded and bound"), bBound))
	{
		return false;
	}

	// The layout has to exist before any of this means anything: a box whose
	// content is not taller than itself cannot scroll, and the assertions would
	// all pass for the wrong reason.
	float ScrollHeight = 0.0f;
	const auto ReadScrollTop = [&Rig, Probe]() -> float
	{
		float Top = -1.0f;
		Rig.RunOnUI([&Top, Probe]()
			{
				Rml::Element* Box = Probe->GetDocument()->GetElementById("box");
				Top = Box != nullptr ? Box->GetScrollTop() : -1.0f;
			});
		return Top;
	};
	const auto ReadScrollLeft = [&Rig, Probe]() -> float
	{
		float Left = -1.0f;
		Rig.RunOnUI([&Left, Probe]()
			{
				Rml::Element* Box = Probe->GetDocument()->GetElementById("hbox");
				Left = Box != nullptr ? Box->GetScrollLeft() : -1.0f;
			});
		return Left;
	};
	Rig.RunOnUI([&ScrollHeight, Probe]()
		{
			Rml::Element* Box = Probe->GetDocument()->GetElementById("box");
			ScrollHeight = Box != nullptr ? Box->GetScrollHeight() : 0.0f;
		});
	if (!TestEqual(TEXT("the box really is a scroll container (300 of content in 100)"), ScrollHeight, 300.0f))
	{
		return false;
	}
	TestEqual(TEXT("nothing has scrolled yet"), ReadScrollTop(), 0.0f);

	// The default alignment is "start", and the offset saturates: r5 starts at
	// 250, the maximum offset is 300 - 100.
	TestEqual(TEXT("scrollIntoView() returns undefined"),
		Rig.Eval(ViewId, "String(document.getElementById('r5').scrollIntoView())"), FString(TEXT("undefined")));
	TestEqual(TEXT("block defaults to start, clamped to the maximum offset"), ReadScrollTop(), 200.0f);

	Rig.Eval(ViewId, "document.getElementById('r0').scrollIntoView({block: 'start'})");
	TestEqual(TEXT("back to the top"), ReadScrollTop(), 0.0f);

	// The boolean overload: false means "align with the bottom edge", so r2
	// (100..150) ends flush with the bottom of the 100-tall box.
	Rig.Eval(ViewId, "document.getElementById('r2').scrollIntoView(false)");
	TestEqual(TEXT("scrollIntoView(false) aligns with the bottom"), ReadScrollTop(), 50.0f);

	// undefined is the no-argument call, NOT the falsy overload: r2 aligns to
	// the top again rather than staying where the bottom alignment left it.
	Rig.Eval(ViewId, "document.getElementById('r2').scrollIntoView(undefined)");
	TestEqual(TEXT("undefined reads as the default, not as false"), ReadScrollTop(), 100.0f);

	// null is the no-argument call as well: WebIDL resolves a (dictionary or boolean) union's null to the
	// DICTIONARY, every member absent -- which is why a browser scrolls null to "start", not to the bottom.
	Rig.Eval(ViewId, "document.getElementById('r2').scrollIntoView(false)");
	Rig.Eval(ViewId, "document.getElementById('r2').scrollIntoView(null)");
	TestEqual(TEXT("null reads as the dictionary, not as false"), ReadScrollTop(), 100.0f);

	Rig.Eval(ViewId, "document.getElementById('r2').scrollIntoView(false)");
	Rig.Eval(ViewId, "document.getElementById('r2').scrollIntoView({block: 'nearest'})");
	TestEqual(TEXT("nearest leaves an already-visible element alone"), ReadScrollTop(), 50.0f);

	// The documented deviation: an unknown keyword falls back to the default
	// where the DOM would throw a TypeError.
	Rig.Eval(ViewId, "document.getElementById('r2').scrollIntoView({block: 'bogus'})");
	TestEqual(TEXT("an unknown keyword falls back to start"), ReadScrollTop(), 100.0f);

	// THE OTHER TWO KEYWORDS. 'center' and 'end' never appeared above, so the middle two rows of
	// the alignment table (VaCuusJsDom.cpp:248-249) could be deleted or swapped with nothing
	// failing. From scrollTop 100 the four keywords are all distinct on r2 (100..150 in a 100-tall
	// box): start 100, center 75, end 50 -- and nearest 100, because from there r2 is already
	// fully visible. That last pair is the point: the 'nearest' assertion above sits at an offset
	// where End, Nearest and Adaptive all return the same delta (Element.cpp:53-64), so it pins
	// nothing on its own.
	Rig.Eval(ViewId, "document.getElementById('r2').scrollIntoView({block: 'center'})");
	TestEqual(TEXT("center puts the row in the middle of the box"), ReadScrollTop(), 75.0f);

	Rig.Eval(ViewId, "document.getElementById('r2').scrollIntoView({block: 'start'})");
	TestEqual(TEXT("back to start before the nearest/end pair"), ReadScrollTop(), 100.0f);

	Rig.Eval(ViewId, "document.getElementById('r2').scrollIntoView({block: 'nearest'})");
	TestEqual(TEXT("nearest does not move a row that is already fully visible"), ReadScrollTop(), 100.0f);

	Rig.Eval(ViewId, "document.getElementById('r2').scrollIntoView({block: 'end'})");
	TestEqual(TEXT("end moves the same row that nearest left alone"), ReadScrollTop(), 50.0f);

	Rig.Eval(ViewId, "document.getElementById('r2').scrollIntoView({block: 'start'})");
	TestEqual(TEXT("back to start before the inline leg"), ReadScrollTop(), 100.0f);

	// THE INLINE AXIS, which #box cannot observe at all: it declares only overflow-y, so
	// scrollable_box_x is false and Element.cpp:1304 hands the horizontal component the constant
	// 0 -- options.horizontal is never read, and the whole `inline` mapping could be deleted,
	// misspelled or pointed at Options.vertical with every assertion above still passing. #hbox
	// is the same fixture one axis over.
	float HScrollWidth = 0.0f;
	Rig.RunOnUI([&HScrollWidth, Probe]()
		{
			Rml::Element* Box = Probe->GetDocument()->GetElementById("hbox");
			HScrollWidth = Box != nullptr ? Box->GetScrollWidth() : 0.0f;
		});
	if (!TestEqual(TEXT("the horizontal box really scrolls (300 of content in 100)"), HScrollWidth, 300.0f))
	{
		return false;
	}
	TestEqual(TEXT("nothing has scrolled horizontally yet"), ReadScrollLeft(), 0.0f);

	Rig.Eval(ViewId, "document.getElementById('c5').scrollIntoView({inline: 'start'})");
	TestEqual(TEXT("inline start scrolls the horizontal axis, clamped"), ReadScrollLeft(), 200.0f);

	Rig.Eval(ViewId, "document.getElementById('c0').scrollIntoView({inline: 'start'})");
	TestEqual(TEXT("and back to the left edge"), ReadScrollLeft(), 0.0f);

	// THE AXES ARE NOT CROSSED, and it takes an ALREADY-VISIBLE column to show it. Off-screen,
	// Start and Nearest agree -- both bring the column to the same edge -- so scrolling c5 proves
	// only that something moved the axis, not that `inline` is what did. c1 (50..100) is fully
	// visible from scrollLeft 0, where Nearest does not move and Start aligns it with the left
	// edge. So this one assertion fails if "inline" is mapped to Options.vertical, if its key is
	// misspelled, or if the line is deleted -- each of which leaves horizontal at its Nearest
	// default (VaCuusJsDom.cpp:1108) and the offset at 0.
	Rig.Eval(ViewId, "document.getElementById('c1').scrollIntoView({inline: 'start'})");
	TestEqual(TEXT("inline start moves a column that inline nearest would have left alone"), ReadScrollLeft(), 50.0f);
	TestEqual(TEXT("and the vertical box is where the block leg left it"), ReadScrollTop(), 100.0f);

	// A throwing getter on the options object is the SCRIPT's throw and must
	// propagate -- and nothing may scroll before it does.
	const FString Thrown = Rig.Eval(ViewId,
		"document.getElementById('r5').scrollIntoView({get block() { throw new Error('nope'); }})");
	TestTrue(TEXT("a throwing getter propagates"), Thrown.Contains(TEXT("nope")));
	TestEqual(TEXT("and nothing scrolled on the way out"), ReadScrollTop(), 100.0f);

	// A getter that destroys the element mid-call. The element is resolved twice on purpose -- once for the
	// dead-handle check, once after the options are read -- because this is the one place where arbitrary script
	// runs between the two, and RemoveThunk frees the element there and then rather than merely detaching it.
	TestEqual(TEXT("an element removed by its own options getter is a no-op, not a use-after-free"),
		Rig.Eval(ViewId,
			"const victim = document.getElementById('r3');"
			"String(victim.scrollIntoView({get block() { victim.remove(); return 'start'; }}))"),
		FString(TEXT("undefined")));

	// A dead handle: no-op, no throw, like every other member.
	TestEqual(TEXT("a dead handle scrolls nothing and throws nothing"),
		Rig.Eval(ViewId,
			"const doomed = document.getElementById('r4');"
			"doomed.remove();"
			"String(doomed.scrollIntoView({block: 'start'}))"),
		FString(TEXT("undefined")));

	TestEqual(TEXT("no JS error anywhere in the run"), FWrappedDomHost::Inner->GetRuntime()->GetNumErrors(), uint64(0));
	return true;
}

/**
 * focus(): what it returns, what it refuses, what `:focus-visible` does, and the ancestor walk the
 * boolean exists for.
 *
 * THE REFUSAL IS THE LOAD-BEARING CASE. Element::Focus has no tab-index gate, so the easy
 * implementation -- pass the call through -- focuses a plain `<div>` and reports success. Drop
 * CanScriptFocus from the thunk and steps 3, 4 and 5 all fail together: the div answers true, the
 * walk parks the highlight on a span, and the row never gets it.
 *
 * The context's focus is read on the UI side as well as through the facade, so an assertion cannot
 * pass by the script agreeing with itself about a call that never reached RmlUi.
 */
bool FVaCuusJsDomFocusTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusJsDomTest;

	FDomTestRig Rig;
	const FDomTestRig::EBoot Boot = Rig.Boot(*this);
	if (Boot != FDomTestRig::EBoot::Ok)
	{
		return Boot == FDomTestRig::EBoot::Skip;
	}

	// Three shapes, one per question. `#btn` is plainly focusable. `#wrap` is a plain div holding a
	// `#label` span -- nothing in that subtree is focusable, which is what an ungated focus() gets
	// wrong. `#row` is the same shape with `tab-index: auto` on the wrapper, which is how a list row
	// is built. No text nodes anywhere, so no font is needed and no layout warning fires.
	static const TCHAR* GDocument = TEXT(R"(<rml>
<head><style>
body { display: block; }
div { display: block; }
span { display: inline-block; width: 40px; height: 20px; }
button { display: block; tab-index: auto; width: 100px; height: 40px; }
#plain { width: 100px; height: 40px; }
#row { tab-index: auto; width: 100px; height: 40px; }
</style></head>
<body><button id="btn"/><div id="wrap"><span id="label"/></div><div id="plain"/><div id="row"><span id="row-label"/></div><div style="display: none;"><button id="hidden-btn"/></div></body>
</rml>)");

	FDomProbeHost* Probe = nullptr;
	const uint32 ViewId = Rig.AddViewWithDocument(Probe, TEXT("vacuus_jsdom_focus"), GDocument);

	bool bBound = false;
	Rig.RunOnUI([&bBound, Probe, ViewId]()
		{
			Rml::ElementDocument* Document = Probe->GetDocument();
			bBound = Document != nullptr;
			FWrappedDomHost::Inner->BindDocumentForTest(ViewId, Document);
		});
	if (!TestTrue(TEXT("the document loaded and bound"), bBound))
	{
		return false;
	}

	// RmlUi's own answer, not the facade's: the id of whatever the CONTEXT thinks holds focus.
	const auto ReadFocusId = [&Rig, Probe]() -> FString
	{
		FString Id;
		Rig.RunOnUI([&Id, Probe]()
			{
				Rml::Element* const Focus = Probe->GetContext() != nullptr ? Probe->GetContext()->GetFocusElement() : nullptr;
				Id = Focus != nullptr ? FString(UTF8_TO_TCHAR(Focus->GetId().c_str())) : FString();
			});
		return Id;
	};

	// 1. A focusable element takes focus, and says so. The boolean is the whole addition.
	TestEqual(TEXT("focus() on a focusable element returns true"),
		Rig.Eval(ViewId, "String(document.getElementById('btn').focus())"), FString(TEXT("true")));
	TestEqual(TEXT("...and RmlUi's own focus moved to it"), ReadFocusId(), FString(TEXT("btn")));

	// 2. :focus-visible is opt-in. Default false, as for a pointer press; true is what a key or a
	// pad press means, which is the case this method exists for.
	//
	// ON A DIFFERENT ELEMENT THAN STEP 1, and that is a property of RmlUi rather than tidiness:
	// OnFocusChange dispatches Blur and Focus over the SET DIFFERENCE of the old and new focus
	// chains (Context.cpp:1723-1730, :2110-2118), so re-focusing the element that already holds focus dispatches
	// nothing at all -- and the pseudo classes are set from the Focus event's target phase
	// (Element.cpp:2071-2085). Options therefore only land on a focus that actually moves.
	Rig.Eval(ViewId, "document.getElementById('row').focus({focusVisible: true})");
	bool bFocusVisible = false;
	Rig.RunOnUI([&bFocusVisible, Probe]()
		{
			Rml::Element* const Row = Probe->GetDocument()->GetElementById("row");
			bFocusVisible = Row != nullptr && Row->IsPseudoClassSet("focus-visible");
		});
	TestTrue(TEXT("focus({focusVisible: true}) sets :focus-visible"), bFocusVisible);

	// And the default does not: back to the button, which is a move, so the options are read.
	Rig.Eval(ViewId, "document.getElementById('btn').focus()");
	bool bStillFocusVisible = false;
	Rig.RunOnUI([&bStillFocusVisible, Probe]()
		{
			Rml::Element* const Button = Probe->GetDocument()->GetElementById("btn");
			bStillFocusVisible = Button != nullptr && Button->IsPseudoClassSet("focus-visible");
		});
	TestFalse(TEXT("focus() with no options leaves :focus-visible alone"), bStillFocusVisible);

	// 3. THE GATE, and the assertion that fails if it is dropped: a plain div has no `tab-index:
	// auto`, so navigation cannot reach it and neither may a script -- even though RmlUi's own
	// Element::Focus would take it, which is exactly why the facade does not call it unguarded. A
	// refusal is false, not a throw, and must not move the focus that is already placed.
	TestEqual(TEXT("focus() on an element with no tab-index returns false"),
		Rig.Eval(ViewId, "String(document.getElementById('plain').focus())"), FString(TEXT("false")));
	TestEqual(TEXT("...and the focus did not move"), ReadFocusId(), FString(TEXT("btn")));

	// 4. THE REASON THE BOOLEAN IS RETURNED: walking up from a non-focusable descendant until one
	// ancestor accepts. `#label` is a span inside a plain `#wrap` -- the shape a pointer lands on
	// when a row's label is under it -- and neither is focusable, so the walk runs off the top of
	// the tree rather than parking the highlight on a span. A caller then leaves the focus alone,
	// which is the correct outcome and the one an ungated focus() would make impossible.
	TestEqual(TEXT("the ancestor walk finds nothing focusable above a label in a plain wrapper"),
		Rig.Eval(ViewId,
			"(function(){ let el = document.getElementById('label');"
			" while (el && !el.focus()) { el = el.parentNode; }"
			" return el ? String(el.id || el.tagName) : 'none'; })()"),
		FString(TEXT("none")));
	TestEqual(TEXT("...and the walk left the existing focus where it was"), ReadFocusId(), FString(TEXT("btn")));

	// 5. The same walk from a label that DOES sit inside a focusable row ends on the row, which is
	// the case the method exists for.
	TestEqual(TEXT("the walk stops at the focusable ancestor"),
		Rig.Eval(ViewId,
			"(function(){ let el = document.getElementById('row-label');"
			" while (el && !el.focus()) { el = el.parentNode; }"
			" return el ? String(el.id) : 'none'; })()"),
		FString(TEXT("row")));
	TestEqual(TEXT("...and RmlUi agrees the row holds the focus"), ReadFocusId(), FString(TEXT("row")));

	// 6. A throwing getter on the options object is the SCRIPT's throw and must propagate.
	const FString Thrown = Rig.Eval(ViewId,
		"document.getElementById('btn').focus({get focusVisible() { throw new Error('nope'); }})");
	TestTrue(TEXT("a throwing getter propagates"), Thrown.Contains(TEXT("nope")));
	TestTrue(TEXT("a throwing getter is read before refusing an unfocusable receiver"),
		Rig.Eval(ViewId, "document.getElementById('plain').focus({get focusVisible() { throw new Error('plain-nope'); }})")
			.Contains(TEXT("plain-nope")));

	TestEqual(TEXT("a button under a hidden panel cannot take script focus"),
		Rig.Eval(ViewId, "String(document.getElementById('hidden-btn').focus())"), FString(TEXT("false")));
	TestEqual(TEXT("hidden panel refusal leaves focus on the row"), ReadFocusId(), FString(TEXT("row")));
	Rig.Eval(ViewId, "document.getElementById('row').focus()");

	// The pool can reuse the removed button's slot for another button. Resolve its styles
	// synchronously inside the getter so this does not rely on a later frame or stale properties.
	static Rml::Context* FocusTestContext = nullptr;
	ON_SCOPE_EXIT { FocusTestContext = nullptr; };
	Rig.RunOnUI([Probe, ViewId]()
		{
			FocusTestContext = Probe->GetContext();
			JSContext* Js = FWrappedDomHost::Inner->FindViewContext(ViewId)->GetContext();
			JSValue Global = JS_GetGlobalObject(Js);
			JS_SetPropertyStr(Js, Global, "flushFocusTestStyles", JS_NewCFunction(Js,
				[](JSContext*, JSValueConst, int, JSValueConst*) -> JSValue
				{
					check(FVaCuusUIThread::IsInUIThread());
					check(FocusTestContext != nullptr);
					FocusTestContext->Update();
					return JS_UNDEFINED;
				}, "flushFocusTestStyles", 0));
			JS_FreeValue(Js, Global);
		});
	TestEqual(TEXT("a getter removing its receiver cannot focus the replacement button"),
		Rig.Eval(ViewId,
			"globalThis.focusVictim = document.getElementById('btn');"
			"globalThis.focusCanary = null;"
			"const focusResult = focusVictim.focus({get focusVisible() {"
			" focusVictim.remove(); focusCanary = document.createElement('button');"
			" focusCanary.id = 'replacement'; document.getElementById('wrap').appendChild(focusCanary);"
			" flushFocusTestStyles(); return true; }});"
			"[String(focusResult), String(focusVictim.id), focusCanary.id].join('|')"),
		FString(TEXT("false|null|replacement")));
	TestEqual(TEXT("removal in the getter leaves focus on the original row"), ReadFocusId(), FString(TEXT("row")));
	TestEqual(TEXT("no JS error anywhere in the run"), FWrappedDomHost::Inner->GetRuntime()->GetNumErrors(), uint64(0));
	return true;
}

/**
 * scrollTop and scrollLeft over the ScrollIntoView fixture: reads, writes, RmlUi's round and
 * clamp, the CSSOM's non-finite normalisation, the synchronous `scroll` dispatch, a throwing
 * valueOf propagating, and dead handles. Every write is also read back on the C++ side, so an
 * assertion cannot pass by the getter agreeing with a setter that never reached the element.
 */
bool FVaCuusJsDomScrollOffsetTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusJsDomTest;

	FDomTestRig Rig;
	const FDomTestRig::EBoot Boot = Rig.Boot(*this);
	if (Boot != FDomTestRig::EBoot::Ok)
	{
		return Boot == FDomTestRig::EBoot::Skip;
	}

	// Six 50px rows in a 100px box, and the same one axis over: content 300 in 100, so both
	// offsets saturate at 200. #flat has no overflow at all. No text nodes, so no font is needed.
	static const TCHAR* GDocument = TEXT(R"(<rml>
<head><style>
body { display: block; }
#box { display: block; height: 100px; overflow-y: auto; }
div.row { display: block; height: 50px; }
#hbox { display: block; width: 100px; height: 50px; overflow-x: auto; white-space: nowrap; }
span.col { display: inline-block; width: 50px; height: 50px; }
#flat { display: block; height: 50px; }
</style></head>
<body><div id="box"><div class="row"/><div class="row"/><div class="row"/><div class="row"/><div class="row"/><div class="row"/></div>
<div id="hbox"><span class="col"/><span class="col"/><span class="col"/><span class="col"/><span class="col"/><span class="col"/></div>
<div id="flat"><div class="row"/></div></body>
</rml>)");

	FDomProbeHost* Probe = nullptr;
	const uint32 ViewId = Rig.AddViewWithDocument(Probe, TEXT("vacuus_jsdom_scroll_offset"), GDocument);

	bool bBound = false;
	Rig.RunOnUI([&bBound, Probe, ViewId]()
		{
			Rml::ElementDocument* Document = Probe->GetDocument();
			bBound = Document != nullptr;
			FWrappedDomHost::Inner->BindDocumentForTest(ViewId, Document);
		});
	if (!TestTrue(TEXT("the document loaded and bound"), bBound))
	{
		return false;
	}

	const auto ReadOffset = [&Rig, Probe](const char* Id, bool bLeft) -> float
	{
		float Offset = -1.0f;
		Rig.RunOnUI([&Offset, Probe, Id, bLeft]()
			{
				Rml::Element* Element = Probe->GetDocument()->GetElementById(Id);
				Offset = Element == nullptr ? -1.0f : (bLeft ? Element->GetScrollLeft() : Element->GetScrollTop());
			});
		return Offset;
	};
	const auto ReadTop = [&ReadOffset]() { return ReadOffset("box", false); };

	// A box that cannot scroll clamps every write to 0, so every assertion below would pass
	// for the wrong reason without a real layout.
	float ScrollHeight = 0.0f;
	float ScrollWidth = 0.0f;
	Rig.RunOnUI([&ScrollHeight, &ScrollWidth, Probe]()
		{
			Rml::ElementDocument* Document = Probe->GetDocument();
			Rml::Element* Box = Document->GetElementById("box");
			Rml::Element* HBox = Document->GetElementById("hbox");
			ScrollHeight = Box != nullptr ? Box->GetScrollHeight() : 0.0f;
			ScrollWidth = HBox != nullptr ? HBox->GetScrollWidth() : 0.0f;
		});
	if (!TestEqual(TEXT("the box really is a scroll container (300 of content in 100)"), ScrollHeight, 300.0f)
		|| !TestEqual(TEXT("so is the horizontal one"), ScrollWidth, 300.0f))
	{
		return false;
	}

	Rig.Eval(ViewId,
		"globalThis.box = document.getElementById('box');"
		"globalThis.hbox = document.getElementById('hbox');"
		"globalThis.flat = document.getElementById('flat');"
		"'ok'");

	TestEqual(TEXT("scrollTop reads 0 before anything scrolled"), Rig.Eval(ViewId, "String(box.scrollTop)"),
		FString(TEXT("0")));

	Rig.Eval(ViewId, "box.scrollTop = 120");
	TestEqual(TEXT("a write in range lands on the element"), ReadTop(), 120.0f);
	TestEqual(TEXT("and reads back through the getter"), Rig.Eval(ViewId, "String(box.scrollTop)"),
		FString(TEXT("120")));

	Rig.Eval(ViewId, "box.scrollTop = 1000");
	TestEqual(TEXT("a write past the end clamps to the maximum offset"), ReadTop(), 200.0f);

	Rig.Eval(ViewId, "box.scrollTop = -50");
	TestEqual(TEXT("a negative write clamps to 0"), ReadTop(), 0.0f);

	Rig.Eval(ViewId, "box.scrollTop = 33.6");
	TestEqual(TEXT("offsets are whole pixels (Element.cpp:1020 rounds)"), ReadTop(), 34.0f);

	Rig.Eval(ViewId, "box.scrollTop = '75'");
	TestEqual(TEXT("a string coerces like any DOM number"), ReadTop(), 75.0f);

	Rig.Eval(ViewId, "box.scrollTop = 1e300");
	TestEqual(TEXT("a finite value beyond float's range clamps instead of overflowing"), ReadTop(), 200.0f);

	// NON-FINITE WRITES 0, which is only observable from a non-zero offset: from 0, "ignored"
	// and "written as 0" look the same. Unguarded, NaN would pass RmlUi's clamp and land in the
	// offset, and Infinity would saturate at 200 instead of writing 0.
	Rig.Eval(ViewId, "box.scrollTop = 100; box.scrollTop = NaN");
	TestEqual(TEXT("NaN writes 0"), ReadTop(), 0.0f);
	Rig.Eval(ViewId, "box.scrollTop = 100; box.scrollTop = Infinity");
	TestEqual(TEXT("Infinity writes 0"), ReadTop(), 0.0f);
	Rig.Eval(ViewId, "box.scrollTop = 100; box.scrollTop = -Infinity");
	TestEqual(TEXT("-Infinity writes 0"), ReadTop(), 0.0f);

	// THE HORIZONTAL AXIS, on the box that has one. #box declares only overflow-y, so it
	// could not tell scrollLeft wired to the vertical offset from scrollLeft wired correctly.
	Rig.Eval(ViewId, "hbox.scrollLeft = 70");
	TestEqual(TEXT("scrollLeft lands on the horizontal offset"), ReadOffset("hbox", true), 70.0f);
	TestEqual(TEXT("and leaves the vertical one alone"), ReadOffset("hbox", false), 0.0f);
	TestEqual(TEXT("scrollLeft reads back"), Rig.Eval(ViewId, "String(hbox.scrollLeft)"), FString(TEXT("70")));
	Rig.Eval(ViewId, "hbox.scrollLeft = 1000");
	TestEqual(TEXT("scrollLeft clamps like scrollTop"), ReadOffset("hbox", true), 200.0f);

	Rig.Eval(ViewId, "flat.scrollTop = 40");
	TestEqual(TEXT("an element without overflow stays at 0"), ReadOffset("flat", false), 0.0f);

	// `scroll` is dispatched INSIDE the assignment (Element.cpp:1027) -- earlier than a browser,
	// which queues it for the next frame -- and only when the offset actually moved.
	TestEqual(TEXT("a write that moves the offset dispatches scroll synchronously, a write that does not, does not"),
		Rig.Eval(ViewId,
			"(() => { box.scrollTop = 0;"
			"let seen = [];"
			"const onScroll = () => { seen.push(box.scrollTop); };"
			"box.addEventListener('scroll', onScroll);"
			"box.scrollTop = 10;"
			"const during = seen.join(',');"
			"box.scrollTop = 10;"
			"box.removeEventListener('scroll', onScroll);"
			"return [during, seen.length].join('|'); })()"),
		FString(TEXT("10|1")));

	// A valueOf that throws is the script's throw: it propagates, and nothing moves.
	Rig.Eval(ViewId, "box.scrollTop = 50");
	const FString Thrown = Rig.Eval(ViewId, "box.scrollTop = { valueOf() { throw new Error('nope'); } }");
	TestTrue(TEXT("a throwing valueOf propagates"), Thrown.Contains(TEXT("nope")));
	TestEqual(TEXT("and nothing scrolled on the way out"), ReadTop(), 50.0f);

	// A valueOf that destroys the receiver. The element is resolved again after the conversion
	// (GetLiveElement's contract). This case pins no-throw only: the pooled slot the victim frees
	// goes to a replacement that has never been laid out, so a write through the stale pointer
	// would clamp to 0 there and look exactly like no write at all.
	TestEqual(TEXT("an element removed by its own valueOf is a no-op, not a use-after-free"),
		Rig.Eval(ViewId,
			"(() => { const victim = document.createElement('div');"
			"box.appendChild(victim);"
			"victim.scrollTop = { valueOf() { victim.remove(); return 40; } };"
			"return String(victim.scrollTop); })()"),
		FString(TEXT("null")));

	// A dead handle: the getter reads null, the setter no-ops, and neither throws.
	TestEqual(TEXT("a dead handle reads null and ignores writes"),
		Rig.Eval(ViewId,
			"(() => { const doomed = document.createElement('div');"
			"box.appendChild(doomed);"
			"doomed.remove();"
			"doomed.scrollTop = 5; doomed.scrollLeft = 5;"
			"return [doomed.scrollTop, doomed.scrollLeft].map(String).join('|'); })()"),
		FString(TEXT("null|null")));
	TestEqual(TEXT("and the live box never moved for it"), ReadTop(), 50.0f);

	TestEqual(TEXT("no JS error anywhere in the run"), FWrappedDomHost::Inner->GetRuntime()->GetNumErrors(), uint64(0));
	return true;
}

/**
 * Two JS views on one UI thread, two documents: each context's `document`
 * global sees only its own tree -- lookups cross neither the id namespace nor
 * the wrapper caches.
 */
bool FVaCuusJsDomTwoViewIsolationTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusJsDomTest;

	FDomTestRig Rig;
	const FDomTestRig::EBoot Boot = Rig.Boot(*this);
	if (Boot != FDomTestRig::EBoot::Ok)
	{
		return Boot == FDomTestRig::EBoot::Skip;
	}

	static const TCHAR* GDocumentAlpha = TEXT(R"(<rml>
<head><style>body { display: block; } div { display: block; }</style></head>
<body><div id="whoami" v="alpha"/><div id="only-alpha"/></body>
</rml>)");
	static const TCHAR* GDocumentBeta = TEXT(R"(<rml>
<head><style>body { display: block; } div { display: block; }</style></head>
<body><div id="whoami" v="beta"/><div id="only-beta"/></body>
</rml>)");

	FDomProbeHost* ProbeAlpha = nullptr;
	FDomProbeHost* ProbeBeta = nullptr;
	const uint32 ViewAlpha = Rig.AddViewWithDocument(ProbeAlpha, TEXT("vacuus_jsdom_alpha"), GDocumentAlpha);
	const uint32 ViewBeta = Rig.AddViewWithDocument(ProbeBeta, TEXT("vacuus_jsdom_beta"), GDocumentBeta);

	bool bBoundAlpha = false;
	bool bBoundBeta = false;
	Rig.RunOnUI([&]()
		{
			bBoundAlpha = ProbeAlpha->GetDocument() != nullptr;
			bBoundBeta = ProbeBeta->GetDocument() != nullptr;
			FWrappedDomHost::Inner->BindDocumentForTest(ViewAlpha, ProbeAlpha->GetDocument());
			FWrappedDomHost::Inner->BindDocumentForTest(ViewBeta, ProbeBeta->GetDocument());
		});
	if (!TestTrue(TEXT("both documents loaded and bound"), bBoundAlpha && bBoundBeta))
	{
		return false;
	}

	TestEqual(TEXT("alpha sees only its own document"),
		Rig.Eval(ViewAlpha,
			"[document.getElementById('whoami').getAttribute('v'),"
			" document.getElementById('only-beta'),"
			" document.getElementById('only-alpha') !== null].map(String).join('|')"),
		FString(TEXT("alpha|null|true")));

	TestEqual(TEXT("beta sees only its own document"),
		Rig.Eval(ViewBeta,
			"[document.getElementById('whoami').getAttribute('v'),"
			" document.getElementById('only-alpha'),"
			" document.getElementById('only-beta') !== null].map(String).join('|')"),
		FString(TEXT("beta|null|true")));

	const char* ReadView = "(({id, width, height}) => [id, width, height].join('|'))(vacuus.view)";
	TestEqual(TEXT("vacuus.view reports the initial bounds"), Rig.Eval(ViewAlpha, ReadView),
		FString::Printf(TEXT("%u|400|300"), ViewAlpha));

	Rig.Thread->EnqueueResize(ViewAlpha, FIntPoint(640, 360), 1.f, FIntVector4(4, 12, 8, 24));
	const char* ReadArea = "(({left,top,right,bottom}) => [left,top,right,bottom].join('|'))(vacuus.view.safeArea)";
	TestEqual(TEXT("Physical safe insets travel with this resize"), Rig.Eval(ViewAlpha, ReadArea), FString(TEXT("4|12|8|24")));
	TestEqual(TEXT("Insets stay local to their view"), Rig.Eval(ViewBeta, ReadArea), FString(TEXT("0|0|0|0")));
	TestEqual(TEXT("vacuus.view reports the resized bounds on the next read"), Rig.Eval(ViewAlpha, ReadView),
		FString::Printf(TEXT("%u|640|360"), ViewAlpha));
	TestEqual(TEXT("the other view keeps its own id and bounds"), Rig.Eval(ViewBeta, ReadView),
		FString::Printf(TEXT("%u|400|300"), ViewBeta));

	TestEqual(TEXT("no JS error anywhere in the run"), FWrappedDomHost::Inner->GetRuntime()->GetNumErrors(), uint64(0));
	return true;
}

/**
 * The wrapper cache does not grow monotonically (spec section 5's leak
 * observable: wrapper-cache sizes are among the counters checked back to
 * zero at teardown -- this test proves the two exits that keep them there),
 * via the context's cache-size observable -- the invariant given an
 * observable, per the house rule. Both exits proven: the DESTROY path (an innerRML clear
 * erases the dead children's entries synchronously, before any GC) and the
 * FINALIZER path (wrappers trapped in a reference cycle survive the refcount
 * and leave only when the cycle collector runs -- an explicit collection,
 * because the rig parks the frame GC trigger out of reach).
 */
bool FVaCuusJsDomCacheHygieneTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusJsDomTest;

	// The frame GC point must never fire on its own here, or the
	// "still-cached-before-GC" assertion races it: park the growth step at the
	// int32 ceiling (~2 TB) so the ONLY collection is the explicit one below.
	FVaCuusJsScriptHost::FParams Params;
	Params.RuntimeParams.GCStepKB = MAX_int32;

	FDomTestRig Rig;
	const FDomTestRig::EBoot Boot = Rig.Boot(*this, Params);
	if (Boot != FDomTestRig::EBoot::Ok)
	{
		return Boot == FDomTestRig::EBoot::Skip;
	}

	static const TCHAR* GDocument = TEXT(R"(<rml>
<head><style>body { display: block; } div { display: block; }</style></head>
<body><div id="pool"/></body>
</rml>)");

	FDomProbeHost* Probe = nullptr;
	const uint32 ViewId = Rig.AddViewWithDocument(Probe, TEXT("vacuus_jsdom_cache"), GDocument);

	bool bBound = false;
	Rig.RunOnUI([&bBound, Probe, ViewId]()
		{
			Rml::ElementDocument* Document = Probe->GetDocument();
			bBound = Document != nullptr;
			FWrappedDomHost::Inner->BindDocumentForTest(ViewId, Document);
		});
	if (!TestTrue(TEXT("the document loaded and bound"), bBound))
	{
		return false;
	}

	const auto CacheSize = [&Rig, ViewId]() -> int32
	{
		int32 Size = -1;
		Rig.RunOnUI([&Size, ViewId]()
			{ Size = FWrappedDomHost::Inner->FindViewContext(ViewId)->GetWrapperCacheSize(); });
		return Size;
	};

	// Baseline: the document wrapper (BindDocumentForTest) + pool.
	Rig.Eval(ViewId, "globalThis.poolRef = document.getElementById('pool'); 'ok'");
	TestEqual(TEXT("baseline: document + pool"), CacheSize(), 2);

	// THE DESTROY PATH. Eight children wrapped and referenced; clearing the
	// subtree kills the elements, and the OnElementDestroy probe erases their
	// entries INSIDE the innerRML call -- the cache is back at baseline while
	// the eight dead wrappers still sit referenced in globalThis.kids.
	Rig.Eval(ViewId,
		"poolRef.innerRML = '<div id=\"c0\"/><div id=\"c1\"/><div id=\"c2\"/><div id=\"c3\"/>'"
		"                 + '<div id=\"c4\"/><div id=\"c5\"/><div id=\"c6\"/><div id=\"c7\"/>';"
		"globalThis.kids = [];"
		"for (let i = 0; i < 8; i++) kids.push(document.getElementById('c' + i));"
		"'ok'");
	TestEqual(TEXT("eight children wrapped"), CacheSize(), 10);

	TestEqual(TEXT("the subtree clear left dead-but-referenced wrappers"),
		Rig.Eval(ViewId, "poolRef.innerRML = ''; [kids.length, kids[0].id].map(String).join('|')"),
		FString(TEXT("8|null")));
	TestEqual(TEXT("destroy path: erased at death, no GC needed"), CacheSize(), 2);

	// THE FINALIZER PATH. New children wrapped into a reference CYCLE, then
	// unrooted: refcounting alone cannot reclaim a cycle, so the entries stay
	// -- proving the cache holds no strong refs but also frees none early --
	// until the cycle collector runs.
	Rig.Eval(ViewId,
		"globalThis.kids = null;"
		"poolRef.innerRML = '<div id=\"d0\"/><div id=\"d1\"/><div id=\"d2\"/><div id=\"d3\"/>'"
		"                 + '<div id=\"d4\"/><div id=\"d5\"/><div id=\"d6\"/><div id=\"d7\"/>';"
		"globalThis.cyc = { kids: [], self: null };"
		"cyc.self = cyc;"
		"for (let i = 0; i < 8; i++) cyc.kids.push(document.getElementById('d' + i));"
		"'ok'");
	TestEqual(TEXT("eight live wrappers in the cycle"), CacheSize(), 10);

	Rig.Eval(ViewId, "globalThis.cyc = null; 'ok'");
	TestEqual(TEXT("unrooted but uncollected: the cycle pins the wrappers, the cache keeps their entries"),
		CacheSize(), 10);

	// The explicit collection (plan 4.3: CollectGarbage called explicitly).
	// JS_RunGC directly: the host's CollectGarbage would decline -- its growth
	// gate is parked at the ceiling, by this test's own design.
	Rig.RunOnUI([]() { JS_RunGC(FWrappedDomHost::Inner->GetRuntime()->GetRuntime()); });
	TestEqual(TEXT("finalizer path: the collection returned the cache to baseline"), CacheSize(), 2);

	TestEqual(TEXT("no JS error anywhere in the run"), FWrappedDomHost::Inner->GetRuntime()->GetNumErrors(), uint64(0));
	return true;
}


/**
 * EVERY THUNK THAT CONVERTS AN ARGUMENT CAN HAVE ITS RECEIVER DESTROYED BEFORE IT USES IT.
 *
 * ToRmlString is a bare JS_ToCStringLen, so it runs the value's toString; the facade's remove()
 * DESTROYS rather than detaches. A raw Rml::Element* taken before the conversion is therefore
 * freed memory afterwards, while the handle's ObserverPtr would have noticed. See GetLiveElement.
 *
 * THE OBSERVABLE, because a setter returns undefined either way and freed memory does not
 * announce itself: RmlUi hands destroyed elements back to a pool
 * (ElementInstancer.cpp:25-28, pool_element.DestroyAndDeallocate). So the toString destroys the
 * receiver AND THEN ALLOCATES A REPLACEMENT, which takes the slot just freed. A write through the
 * stale pointer lands in the REPLACEMENT, where script can read it back. Post-fix the replacement
 * is untouched; pre-fix it carries the write meant for a dead element.
 *
 * The canary is asserted to exist and to be reachable before each case, so a case cannot pass by
 * the replacement having failed to allocate.
 */
bool FVaCuusJsDomReceiverDestroyedTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusJsDomTest;

	FDomTestRig Rig;
	const FDomTestRig::EBoot Boot = Rig.Boot(*this);
	if (Boot != FDomTestRig::EBoot::Ok)
	{
		return Boot == FDomTestRig::EBoot::Skip;
	}

	static const TCHAR* GDocument = TEXT(R"(<rml>
<head><style>body { display: block; } div { display: block; }</style></head>
<body><div id="wrap"/></body>
</rml>)");

	FDomProbeHost* Probe = nullptr;
	const uint32 ViewId = Rig.AddViewWithDocument(Probe, TEXT("vacuus_jsdom_uaf"), GDocument);

	bool bBound = false;
	Rig.RunOnUI([&bBound, Probe, ViewId]()
		{
			Rml::ElementDocument* Document = Probe->GetDocument();
			bBound = Document != nullptr;
			FWrappedDomHost::Inner->BindDocumentForTest(ViewId, Document);
		});
	if (!TestTrue(TEXT("the document loaded and bound"), bBound))
	{
		return false;
	}

	// One helper per case: make a victim, and a toString that kills it and mints the replacement
	// that inherits its pooled slot. `probe` reads whatever the stale write would have landed on.
	Rig.Eval(ViewId,
		"globalThis.wrap = document.getElementById('wrap');"
		"globalThis.mk = function(body, withSpan) {"
		"  globalThis.victim = document.createElement('div');"
		"  wrap.appendChild(victim);"
		"  globalThis.canary = null;"
		"  const killer = { toString() {"
		"      victim.remove();"
		"      canary = document.createElement('div');"
		"      wrap.appendChild(canary);"
		"      if (withSpan) { canary.appendChild(document.createElement('span')); }"
		"      return body; } };"
		"  return killer;"
		"};"
		"'ok'");

	const auto Case = [&Rig, ViewId, this](const TCHAR* What, const char* Script, const TCHAR* Expected)
	{
		const FString Got = Rig.Eval(ViewId, Script);
		TestEqual(What, Got, FString(Expected));
	};

	// setAttribute: the name's toString kills the receiver, the value is written afterwards.
	Case(TEXT("setAttribute's name toString cannot write into the recycled slot"),
		"(() => { const k = mk('id');"
		"victim.setAttribute(k, 'boom');"
		"return [canary !== null, canary.getAttribute('id')].join('|'); })()",
		TEXT("true|"));

	// The id setter.
	Case(TEXT("the id setter's toString cannot write into the recycled slot"),
		"(() => { const k = mk('boom');"
		"victim.id = k;"
		"return [canary !== null, canary.id].join('|'); })()",
		TEXT("true|"));

	// innerRML: the worst of the writes -- it parses RML into whatever it is pointed at.
	Case(TEXT("the innerRML setter's toString cannot build a subtree in the recycled slot"),
		"(() => { const k = mk('<div id=\"planted\"/>');"
		"victim.innerRML = k;"
		"return [canary !== null, canary.innerRML.length].join('|'); })()",
		TEXT("true|0"));

	// classList.
	Case(TEXT("classList.add's toString cannot class the recycled slot"),
		"(() => { const k = mk('hot');"
		"victim.classList.add(k);"
		"return [canary !== null, canary.classList.contains('hot')].join('|'); })()",
		TEXT("true|false"));

	// style, both conversion points: the property name and the value.
	Case(TEXT("style.setProperty's name toString cannot style the recycled slot"),
		"(() => { const k = mk('width');"
		"victim.style.setProperty(k, '42px');"
		"return [canary !== null, String(canary.style.width)].join('|'); })()",
		TEXT("true|auto"));

	Case(TEXT("style.setProperty's value toString cannot style the recycled slot"),
		"(() => { const k = mk('42px');"
		"victim.style.setProperty('width', k);"
		"return [canary !== null, String(canary.style.width)].join('|'); })()",
		TEXT("true|auto"));

	// querySelector only READS, so the canary cannot show it; its observable is the answer
	// shape. A destroyed receiver must read as a dead handle, which is null.
	Case(TEXT("querySelector's toString cannot search the recycled slot's subtree"),
		"(() => { const k = mk('span', true);"
		"return String(victim.querySelector(k)); })()",
		TEXT("null"));

	// The text-node setter, whose recycled slot is another text node.
	Case(TEXT("the text data setter's toString cannot write into the recycled slot"),
		"(() => { globalThis.tv = document.createTextNode('old');"
		"wrap.appendChild(tv);"
		"globalThis.tc = null;"
		"const k = { toString() { tv.remove();"
		"                         tc = document.createTextNode('untouched');"
		"                         wrap.appendChild(tc);"
		"                         return 'boom'; } };"
		"tv.data = k;"
		"return [tc !== null, tc.data].join('|'); })()",
		TEXT("true|untouched"));

	// The attributes getter is the ODD ONE OUT: what would dangle is the range-for's iterator
	// into the element's attribute map, not just the pointer, so the fix is a snapshot taken
	// before any JS runs rather than a re-acquire. Script gets in through JS_SetPropertyStr
	// walking the prototype chain to a setter planted on Object.prototype.
	Case(TEXT("the attributes getter reports the victim's own attributes, not the recycled slot's"),
		"(() => { globalThis.av = document.createElement('div');"
		"av.setAttribute('mine', 'yes');"
		"wrap.appendChild(av);"
		"let fired = false;"
		"Object.defineProperty(Object.prototype, 'name', { configurable: true,"
		"  set(v) { if (fired) return; fired = true;"
		"           av.remove();"
		"           const c = document.createElement('div');"
		"           c.setAttribute('theirs', 'no');"
		"           wrap.appendChild(c); } });"
		"let out;"
		"try { out = av.attributes.map(a => a.value).join(','); }"
		"finally { delete Object.prototype.name; }"
		"return [fired, out].join('|'); })()",
		TEXT("true|yes"));

	TestEqual(TEXT("no JS error anywhere in the run"), FWrappedDomHost::Inner->GetRuntime()->GetNumErrors(), uint64(0));
	return true;
}

/**
 * GEOMETRY (CSSOM View): getBoundingClientRect, offsetParent, offset* and client*, each RmlUi's own
 * getter, read after a layout flush. Written for a game's tooltips, which stand off the pointer and so
 * have to turn the pointer's context pixels into their containing block's: an absolute box inside an
 * absolute box, with borders and padding on the outer one so border box, padding box and client size
 * all differ. #late is display: none until the script shows it, and is measured in the SAME script --
 * the flush is what makes that read anything but zeros.
 *
 * OUT OF THE TREE: RmlUi never clears an element's offset parent, so #kid, taken out of #host before
 * #host is destroyed, still points at #host -- offsetParent wrapped freed memory and the rect walked
 * through it. A handle keeps a removed element alive, so #kid and #leaf (inside the removed #box) read
 * as a browser's detached elements: offsetParent null, rect and metrics zeros. All three have lost their
 * owner document; the last case has not. #kid, put back under the body with `display: none` so that no
 * layout places it again, is in a document and still points at the destroyed #host -- only the walk up
 * its ancestors (IsPlaced) finds that its offset parent is not one of them.
 */
bool FVaCuusJsDomGeometryTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusJsDomTest;

	FDomTestRig Rig;
	const FDomTestRig::EBoot Boot = Rig.Boot(*this);
	if (Boot != FDomTestRig::EBoot::Ok)
	{
		return Boot == FDomTestRig::EBoot::Skip;
	}

	// #outer: border box 40,30 214x114 (200 + 2*5 padding + 2*2 border), padding box 42,32 210x110.
	// #inner: 52x22 border box, 10 off the padding box's right and 7 off its bottom: 190,113.
	static const TCHAR* GDocument = TEXT(R"(<rml>
<head><style>
body { display: block; margin: 0px; padding: 0px; }
#outer { display: block; position: absolute; left: 40px; top: 30px; width: 200px; height: 100px; padding: 5px; border: 2px #ffffff; }
#inner { display: block; position: absolute; right: 10px; bottom: 7px; width: 50px; height: 20px; border: 1px #ffffff; }
#late { display: none; position: absolute; left: 3px; top: 4px; width: 10px; height: 12px; }
#late.shown { display: block; }
#host, #box { display: block; position: absolute; left: 300px; top: 10px; width: 40px; height: 40px; }
#kid, #leaf { display: block; position: absolute; left: 1px; top: 2px; width: 5px; height: 6px; }
</style></head>
<body><div id="outer"><div id="inner"/></div><div id="late"/><div id="host"><div id="kid"/></div><div id="shelf"><div id="box"><div id="leaf"/></div></div></body>
</rml>)");

	FDomProbeHost* Probe = nullptr;
	const uint32 ViewId = Rig.AddViewWithDocument(Probe, TEXT("vacuus_jsdom_geometry"), GDocument);

	bool bBound = false;
	Rig.RunOnUI([&bBound, Probe, ViewId]()
		{
			Rml::ElementDocument* Document = Probe->GetDocument();
			bBound = Document != nullptr;
			FWrappedDomHost::Inner->BindDocumentForTest(ViewId, Document);
		});
	if (!TestTrue(TEXT("the document loaded and bound"), bBound))
	{
		return false;
	}

	Rig.Eval(ViewId,
		"globalThis.outer = document.getElementById('outer');"
		"globalThis.inner = document.getElementById('inner');"
		"globalThis.late = document.getElementById('late');"
		"globalThis.rect = (e) => { const r = e.getBoundingClientRect(); return [r.left, r.top, r.width, r.height, r.right, r.bottom, r.x, r.y].join(','); };"
		"'ok'");

	TestEqual(TEXT("the outer border box against the context"), Rig.Eval(ViewId, "rect(outer)"),
		FString(TEXT("40,30,214,114,254,144,40,30")));
	TestEqual(TEXT("a rect defines its own numeric fields without invoking inherited setters"),
		Rig.Eval(ViewId,
			"(() => { let calls = 0;"
			"Object.defineProperty(Object.prototype, 'x', { configurable: true, set() { ++calls; } });"
			"try { return [rect(outer), calls].join('|'); }"
			"finally { delete Object.prototype.x; } })()"),
		FString(TEXT("40,30,214,114,254,144,40,30|0")));
	TestEqual(TEXT("its client box: border widths, then the padding box"),
		Rig.Eval(ViewId, "[outer.clientLeft, outer.clientTop, outer.clientWidth, outer.clientHeight].join(',')"),
		FString(TEXT("2,2,210,110")));
	TestEqual(TEXT("the inner box, placed off the outer one's padding box"), Rig.Eval(ViewId, "rect(inner)"),
		FString(TEXT("190,113,52,22,242,135,190,113")));
	TestEqual(TEXT("an absolute box's offsetParent is its containing block"), Rig.Eval(ViewId, "String(inner.offsetParent === outer)"),
		FString(TEXT("true")));
	TestEqual(TEXT("offset* are border box against border box"),
		Rig.Eval(ViewId, "[inner.offsetLeft, inner.offsetTop, inner.offsetWidth, inner.offsetHeight].join(',')"),
		FString(TEXT("150,83,52,22")));

	TestEqual(TEXT("a box no layout has placed has no offsetParent"), Rig.Eval(ViewId, "String(late.offsetParent)"),
		FString(TEXT("null")));
	TestEqual(TEXT("shown and measured in the same script: the read lays the document out first"),
		Rig.Eval(ViewId, "late.classList.add('shown'); rect(late)"), FString(TEXT("3,4,10,12,13,16,3,4")));
	TestEqual(TEXT("hidden again in the tree, it keeps the parent of its last layout (a deviation)"),
		Rig.Eval(ViewId, "late.classList.remove('shown'); String(late.offsetParent !== null)"), FString(TEXT("true")));

	Rig.Eval(ViewId,
		"globalThis.host = document.getElementById('host');"
		"globalThis.kid = document.getElementById('kid');"
		"globalThis.shelf = document.getElementById('shelf');"
		"globalThis.box = document.getElementById('box');"
		"globalThis.leaf = document.getElementById('leaf');"
		"globalThis.detached = (e) => [String(e.offsetParent), rect(e), e.offsetLeft, e.offsetWidth, e.clientTop, e.clientHeight].join('|');"
		"'ok'");
	TestEqual(TEXT("laid out, #kid measures from #host"), Rig.Eval(ViewId, "String(kid.offsetParent === host)"), FString(TEXT("true")));
	TestEqual(TEXT("taken out and its old offset parent destroyed: a detached element, not freed memory"),
		Rig.Eval(ViewId, "host.removeChild(kid); host.remove(); detached(kid)"), FString(TEXT("null|0,0,0,0,0,0,0,0|0|0|0|0")));
	TestEqual(TEXT("the root of a removed subtree is detached"), Rig.Eval(ViewId, "shelf.removeChild(box); detached(box)"),
		FString(TEXT("null|0,0,0,0,0,0,0,0|0|0|0|0")));
	TestEqual(TEXT("and so is everything inside it, though its offset parent is alive and above it"), Rig.Eval(ViewId, "detached(leaf)"),
		FString(TEXT("null|0,0,0,0,0,0,0,0|0|0|0|0")));
	TestEqual(TEXT("back in the document but never laid out again: its offset parent is the destroyed #host, no ancestor of it"),
		Rig.Eval(ViewId, "kid.style.setProperty('display', 'none'); document.body.appendChild(kid); detached(kid)"),
		FString(TEXT("null|0,0,0,0,0,0,0,0|0|0|0|0")));

	TestEqual(TEXT("no JS error anywhere in the run"), FWrappedDomHost::Inner->GetRuntime()->GetNumErrors(), uint64(0));
	return true;
}

namespace VaCuusJsDomTest
{
/**
 * EvalString entered the way the host enters script, through FVaCuusJsEntryGuard -- EvalString itself is a bare
 * JS_Eval, and the guard is what moves the DOM-touch serial at a turn's start. The guard closes before the result is
 * read, as its usage contract asks. UI thread.
 */
static FString GuardedEvalString(uint32 ViewId, const char* Source)
{
	FVaCuusJsScriptHost& Host = *FWrappedDomHost::Inner;
	FVaCuusJsViewContext* View = Host.FindViewContext(ViewId);
	if (View == nullptr || !View->IsValid())
	{
		return TEXT("<no context>");
	}
	JSContext* Ctx = View->GetContext();

	JSValue Ret;
	{
		FVaCuusJsEntryGuard Guard(*Host.GetRuntime(), Ctx, TEXT("<dom-test-probe>"));
		Ret = JS_Eval(Ctx, Source, std::strlen(Source), "<dom-test-probe>", JS_EVAL_TYPE_GLOBAL);
	}

	FString Result(TEXT("<exception>"));
	if (JS_IsException(Ret))
	{
		JS_FreeValue(Ctx, JS_GetException(Ctx));
	}
	else if (const char* Utf8 = JS_ToCString(Ctx, Ret))
	{
		Result = UTF8_TO_TCHAR(Utf8);
		JS_FreeCString(Ctx, Utf8);
	}
	JS_FreeValue(Ctx, Ret);
	return Result;
}
}	 // namespace VaCuusJsDomTest

/**
 * ONE FLUSH FOR A RUN OF READS (FVaCuusJsRuntime::GetDomTouchSerial). A flush is ElementDocument::UpdateDocument, a walk
 * of the whole tree whether anything is dirty or not, and a tooltip placing itself reads eight metrics in a row: they
 * share the flush the first of them ran. What may NOT share it, each its own way to measure a stale tree:
 *  - a read after a script write in the same turn: the write's facade call moves the serial;
 *  - a read in the next turn after the tree changed with no script at all -- here a property set from C++, standing for
 *    :hover, the data apply and the animations -- in the SAME UI frame, so no Context::Update lays it out in between:
 *    the host's entry guard moves the serial.
 */
bool FVaCuusJsDomGeometryFlushTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusJsDomTest;

	FDomTestRig Rig;
	const FDomTestRig::EBoot Boot = Rig.Boot(*this);
	if (Boot != FDomTestRig::EBoot::Ok)
	{
		return Boot == FDomTestRig::EBoot::Skip;
	}

	// #outer: border box 40,30 214x114, padding box 42,32 210x110. #inner: 52x22 border box (50x20 and a 1px border).
	static const TCHAR* GDocument = TEXT(R"(<rml>
<head><style>
body { display: block; margin: 0px; padding: 0px; }
#outer { display: block; position: absolute; left: 40px; top: 30px; width: 200px; height: 100px; padding: 5px; border: 2px #ffffff; }
#inner { display: block; position: absolute; right: 10px; bottom: 7px; width: 50px; height: 20px; border: 1px #ffffff; }
#focus-probe { display: block; tab-index: auto; width: 20px; height: 10px; }
#focus-probe:focus { width: 30px; }
</style></head>
<body><div id="outer"><div id="inner"/></div><button id="focus-probe"/><select id="measure-select"/></body>
</rml>)");

	FDomProbeHost* Probe = nullptr;
	const uint32 ViewId = Rig.AddViewWithDocument(Probe, TEXT("vacuus_jsdom_geometry_flush"), GDocument);

	bool bBound = false;
	Rig.RunOnUI([&bBound, Probe, ViewId]()
		{
			Rml::ElementDocument* Document = Probe->GetDocument();
			bBound = Document != nullptr;
			FWrappedDomHost::Inner->BindDocumentForTest(ViewId, Document);
		});
	if (!TestTrue(TEXT("the document loaded and bound"), bBound))
	{
		return false;
	}

	const FVaCuusJsRuntime& Runtime = *FWrappedDomHost::Inner->GetRuntime();
	FString Read;
	uint64 Flushes = 0;
	const auto RunGuarded = [&Rig, &Read, &Flushes, &Runtime, ViewId](const char* Source)
	{
		Rig.RunOnUI([&Read, &Flushes, &Runtime, ViewId, Source]()
			{
				const uint64 Before = Runtime.GetNumLayoutFlushes();
				Read = GuardedEvalString(ViewId, Source);
				Flushes = Runtime.GetNumLayoutFlushes() - Before;
			});
	};

	RunGuarded("globalThis.outer = document.getElementById('outer'); globalThis.inner = document.getElementById('inner'); 'ok'");

	RunGuarded("(() => { const r = outer.getBoundingClientRect(); return [r.left, r.top, outer.clientLeft, outer.clientTop, "
		"outer.clientWidth, outer.clientHeight, inner.offsetWidth, inner.offsetHeight, String(inner.offsetParent === outer)].join(','); })()");
	TestEqual(TEXT("a tooltip's run of reads measures the tree"), Read, FString(TEXT("40,30,2,2,210,110,52,22,true")));
	TestEqual(TEXT("eight reads in a row lay the document out once"), Flushes, uint64(1));

	RunGuarded("(() => { const before = inner.offsetWidth; inner.style.setProperty('width', '60px'); return [before, inner.offsetWidth].join(','); })()");
	TestEqual(TEXT("a script write between two reads is measured"), Read, FString(TEXT("52,62")));
	TestEqual(TEXT("by a second flush: the write moved the serial"), Flushes, uint64(2));

	FString BeforeHostWrite;
	FString AfterHostWrite;
	uint64 HostWriteFlushes = 0;
	Rig.RunOnUI([&BeforeHostWrite, &AfterHostWrite, &HostWriteFlushes, &Runtime, Probe, ViewId]()
		{
			const uint64 Before = Runtime.GetNumLayoutFlushes();
			BeforeHostWrite = GuardedEvalString(ViewId, "String(inner.offsetWidth)");
			if (Rml::Element* Inner = Probe->GetDocument()->GetElementById("inner"))
			{
				Inner->SetProperty("width", "70px");
			}
			AfterHostWrite = GuardedEvalString(ViewId, "String(inner.offsetWidth)");
			HostWriteFlushes = Runtime.GetNumLayoutFlushes() - Before;
		});
	TestEqual(TEXT("read in one turn"), BeforeHostWrite, FString(TEXT("62")));
	TestEqual(TEXT("changed from C++ in the same UI frame and read in the next turn: the new box"), AfterHostWrite, FString(TEXT("72")));
	TestEqual(TEXT("each turn laid the document out: the entry moved the serial"), HostWriteFlushes, uint64(2));

	FString PathGetterRead;
	Rig.RunOnUI([&PathGetterRead, Probe, ViewId]()
		{
			GuardedEvalString(ViewId,
				"globalThis.pathGetterRead = '';"
				"Object.defineProperty(globalThis, 'measureWidth', { get() {"
				"  pathGetterRead = String(inner.offsetWidth); return () => {};"
				"} }); String(inner.offsetWidth)");
			Probe->GetDocument()->GetElementById("inner")->SetProperty("width", "74px");
			FWrappedDomHost::Inner->FindViewContext(ViewId)->CallFunction(TEXT("measureWidth"), {});
			PathGetterRead = GuardedEvalString(ViewId, "pathGetterRead");
		});
	TestEqual(TEXT("a native function-path getter sees fresh geometry before the call guard"), PathGetterRead, FString(TEXT("76")));

	FString AnimationRead;
	uint64 AnimationFlushes = 0;
	bool bAnimated = false;
	Rig.RunOnUI([&AnimationRead, &AnimationFlushes, &bAnimated, &Runtime, Probe, ViewId]()
		{
			GuardedEvalString(ViewId,
				"globalThis.animationRead = '';"
				"outer.addEventListener('animationend', () => {"
				"  inner.style.setProperty('width', '80px');"
				"  animationRead = String(inner.offsetWidth);"
				"}); 'ok'");
			Rml::ElementDocument* Document = Probe->GetDocument();
			Rml::Element* Outer = Document->GetElementById("outer");
			// Start in the past so the next normal document update completes the animation synchronously.
			bAnimated = Outer->Animate("width", Rml::Property(201.0f, Rml::Unit::PX), 0.01f, Rml::Tween{}, 1, false, -1.0f);
			const uint64 Before = Runtime.GetNumLayoutFlushes();
			Document->UpdateDocument();
			AnimationFlushes = Runtime.GetNumLayoutFlushes() - Before;
			AnimationRead = GuardedEvalString(ViewId, "[animationRead, inner.offsetWidth].join(',')");
		});
	TestTrue(TEXT("started an animation on the outer element"), bAnimated);
	TestEqual(TEXT("the animation listener sees the last box and the next turn sees its write"), AnimationRead, FString(TEXT("76,82")));
	TestEqual(TEXT("an animation listener does not reenter the document update"), AnimationFlushes, uint64(0));

	RunGuarded("(() => {"
		"let duringConversion;"
		"inner.style.setProperty('width', { toString() { duringConversion = inner.offsetWidth; return '90px'; } });"
		"return [duringConversion, inner.offsetWidth].join(','); })()");
	TestEqual(TEXT("a facade write after argument coercion invalidates the layout read during coercion"), Read, FString(TEXT("82,92")));

	RunGuarded("(() => {"
		"const button = document.getElementById('focus-probe');"
		"let inListener;"
		"button.addEventListener('focus', () => { inListener = button.offsetWidth; });"
		"return [button.focus(), inListener, button.offsetWidth].join(','); })()");
	TestEqual(TEXT("focus styling applied after the listener is visible to the next read"), Read, FString(TEXT("true,20,30")));

	FString SelectChangeRead;
	uint64 SelectChangeFlushes = 0;
	Rig.RunOnUI([&SelectChangeRead, &SelectChangeFlushes, &Runtime, Probe, ViewId]()
		{
			GuardedEvalString(ViewId,
				"globalThis.selectChangeRead = '';"
				"document.getElementById('measure-select').addEventListener('change', () => {"
				"  inner.style.setProperty('width', '100px');"
				"  selectChangeRead = String(inner.offsetWidth);"
				"}); 'ok'");
			Rml::ElementDocument* Document = Probe->GetDocument();
			Rml::ElementPtr Option = Document->CreateElement("option");
			Option->SetAttribute("value", "first");
			Document->GetElementById("measure-select")->AppendChild(std::move(Option));
			// The widget selects its first option and dispatches change during the tree update
			// (RmlUi WidgetDropDown.cpp:59-89, 257-283, 311-316).
			const uint64 Before = Runtime.GetNumLayoutFlushes();
			Probe->GetContext()->Update();
			SelectChangeFlushes = Runtime.GetNumLayoutFlushes() - Before;
			SelectChangeRead = GuardedEvalString(ViewId, "[selectChangeRead, inner.offsetWidth].join(',')");
		});
	TestEqual(TEXT("a select change during update reads the last box and its write is visible afterwards"), SelectChangeRead, FString(TEXT("92,102")));
	TestEqual(TEXT("a select change listener does not reenter the tree update"), SelectChangeFlushes, uint64(0));

	TestEqual(TEXT("no JS error anywhere in the run"), Runtime.GetNumErrors(), uint64(0));
	return true;
}

#endif	  // WITH_DEV_AUTOMATION_TESTS
