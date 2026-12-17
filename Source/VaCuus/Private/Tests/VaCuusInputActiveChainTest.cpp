// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "VaCuusEngine.h"

#include <RmlUi/Core.h>

#if WITH_DEV_AUTOMATION_TESTS

/**
 * VaCuus patch #27 -- A PRESS WHOSE RELEASE NEVER ARRIVES MUST NOT LEAVE ITS ACTIVE CHAIN BEHIND.
 *
 * VaCuus's widget queues every press to RmlUi, and passes one over no interactive rect on to the game. A game that
 * turns its camera while the button is held captures the mouse, and the release goes to the game: RmlUi never hears
 * it. Upstream's ProcessMouseButtonDown appends the hover chain to the active chain and leaves the clearing to the
 * release, so the next press appended the same elements again. OnElementDetach erases a removed element from the
 * chain once, and the copy left behind was a freed element that the next release cleared :active on -- an editor
 * crash on the first click after two camera drags over a document that redraws its marks as the camera moves.
 *
 * WHAT IS OBSERVED, AND WHY IT IS THE REMOVED ELEMENT'S :active: the chain is private, and a freed element cannot be
 * looked at. The test keeps the element alive instead, held as the ElementPtr RemoveChild returns, and reads whether
 * the next click's release reached it: a chain that still held it clears its :active (ResetActiveChain), a chain that
 * let it go leaves the :active its press set.
 *
 * RESTORE THE BUG: drop the ResetActiveChain at the top of ProcessPointerButtonDown's primary branch, and
 * ActiveChainLostRelease reports both the removed #a cleared through the chain and #b still :active while #c is
 * pressed.
 */
namespace VaCuusInputActiveChainTest
{
static const char* GContextName = "vacuus_input_active_chain_test";

static const char* GDocument = R"(<rml>
<head><style>
body { display: block; width: 100%; height: 100%; }
div { display: block; position: absolute; left: 20px; width: 100px; height: 40px; }
#a { top: 20px; }
#b { top: 100px; }
#c { top: 180px; }
</style></head>
<body>
	<div id="a"/>
	<div id="b"/>
	<div id="c"/>
</body>
</rml>)";

/** The middle of each box above. */
static const Rml::Vector2i GAtA(70, 40);
static const Rml::Vector2i GAtB(70, 120);
static const Rml::Vector2i GAtC(70, 200);

/** Counts the clicks a document hears, by the id of the element clicked. */
class FClickCounter final : public Rml::EventListener
{
public:
	virtual void ProcessEvent(Rml::Event& Event) override
	{
		if (Rml::Element* Target = Event.GetTargetElement())
		{
			++Clicks.FindOrAdd(UTF8_TO_TCHAR(Target->GetId().c_str()));
		}
	}

	int32 Of(const TCHAR* Id) const
	{
		const int32* Count = Clicks.Find(Id);
		return Count != nullptr ? *Count : 0;
	}

private:
	TMap<FString, int32> Clicks;
};

/** A press the game took: RmlUi hears the button go down and never come up. */
static void PressLost(Rml::Context* Context, Rml::Vector2i At)
{
	Context->ProcessMouseMove(At.x, At.y, 0);
	Context->ProcessMouseButtonDown(0, 0);
}

static void Click(Rml::Context* Context, Rml::Vector2i At)
{
	Context->ProcessMouseMove(At.x, At.y, 0);
	Context->ProcessMouseButtonDown(0, 0);
	Context->ProcessMouseButtonUp(0, 0);
}
}	 // namespace VaCuusInputActiveChainTest

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusInputActiveChainLostReleaseTest, "VaCuus.Core.Input.ActiveChainLostRelease",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusInputActiveChainLostReleaseTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusInputActiveChainTest;

	// The precondition every test that takes the library states: a live UI thread owns RmlUi on its own thread.
	if (!TestFalse(TEXT("RmlUi is down before the test"), FVaCuusEngine::Get().IsInitialized()))
	{
		return false;
	}

	FVaCuusEngine& Engine = FVaCuusEngine::Get();
	if (!TestTrue(TEXT("Initialized"), Engine.Initialize()))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		Engine.Shutdown();
	};

	// Declared before the context, so the document that holds it as a listener is gone before it is.
	FClickCounter Clicks;

	Rml::Context* Context = Rml::CreateContext(GContextName, Rml::Vector2i(400, 300));
	if (!TestNotNull(TEXT("Context"), Context))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		Rml::RemoveContext(GContextName);
	};

	Rml::ElementDocument* Document = Context->LoadDocumentFromMemory(GDocument, "vacuus://input_active_chain.rml");
	if (!TestNotNull(TEXT("Document"), Document))
	{
		return false;
	}
	Document->Show();
	Context->Update();
	Document->AddEventListener(Rml::EventId::Click, &Clicks);

	Rml::Element* A = Document->GetElementById("a");
	Rml::Element* B = Document->GetElementById("b");
	Rml::Element* C = Document->GetElementById("c");
	if (!TestNotNull(TEXT("#a"), A) || !TestNotNull(TEXT("#b"), B) || !TestNotNull(TEXT("#c"), C))
	{
		return false;
	}

	// THE CRASH'S SEQUENCE: two camera drags started over #a, a redraw that takes #a out, a click on a button.
	PressLost(Context, GAtA);
	PressLost(Context, GAtA);
	TestTrue(TEXT("#a is :active from its presses"), A->IsPseudoClassSet("active"));

	Rml::ElementPtr RemovedA = A->GetParentNode()->RemoveChild(A);
	Context->Update();

	Click(Context, GAtB);
	TestEqual(TEXT("#b is clicked once"), Clicks.Of(TEXT("b")), 1);
	TestTrue(TEXT("the click's release left the removed #a alone: the chain no longer held it (#27)"),
		RemovedA->IsPseudoClassSet("active"));
	TestFalse(TEXT("#b's release cleared #b's own :active"), B->IsPseudoClassSet("active"));

	// A LOST RELEASE ENDS AT THE NEXT PRESS: #b's :active, set by a press the game took, goes when #c is pressed --
	// before #c's release, which is the first moment upstream cleared it.
	PressLost(Context, GAtB);
	TestTrue(TEXT("#b is :active from its press"), B->IsPseudoClassSet("active"));
	Context->ProcessMouseMove(GAtC.x, GAtC.y, 0);
	Context->ProcessMouseButtonDown(0, 0);
	TestFalse(TEXT("#c's press ends #b's lost one: #b is no longer :active (#27)"), B->IsPseudoClassSet("active"));
	TestTrue(TEXT("#c is :active from its own press"), C->IsPseudoClassSet("active"));
	Context->ProcessMouseButtonUp(0, 0);
	TestEqual(TEXT("#c is clicked once"), Clicks.Of(TEXT("c")), 1);
	TestEqual(TEXT("the lost press on #b adds no click to #b's earlier one"), Clicks.Of(TEXT("b")), 1);
	TestFalse(TEXT("#c's release cleared #c's :active"), C->IsPseudoClassSet("active"));

	return true;
}

#endif	// WITH_DEV_AUTOMATION_TESTS
