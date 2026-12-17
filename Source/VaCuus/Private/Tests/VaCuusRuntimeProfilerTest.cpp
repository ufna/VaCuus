// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING && !UE_BUILD_TEST
#include "VaCuusEngine.h"
#include "VaCuusRuntimeProfiler.h"
#include "VaCuusTestDocumentHost.h"
#include "VaCuusUIThread.h"

namespace VaCuusProfilerTest
{
// Drive each outcome deterministically. Layout, focus, computed paint and the timing
// boundary still run on the real worker, without depending on an RHI or a panel clock.
class FHost final : public FVaCuusTestDocumentHost
{
public:
	FHost() : FVaCuusTestDocumentHost(TEXT("Profiler"), "profiler.rml", Rml::FocusFlag::Document) {}

	VaCuusProfile::FWindow Window;
	int32 Phase = 0;
	virtual void SetVisible(bool) override {}

	virtual void OnDocumentAdopted() override
	{
		check(FVaCuusUIThread::IsInUIThread());
		for (Phase = 0; Phase < 5; ++Phase)
		{
			if (Phase == 1)
			{
				if (auto* Panel = RmlDocument->GetElementById("panel"))
				{
					Panel->SetProperty("width", "85px");
					Panel->SetProperty("background-color", "#ff0000");
					Panel->Focus();
				}
				Window.Pending = VaCuusProfile::Input;
			}
			if (Phase == 2)
			{
				Window.Pending = VaCuusProfile::Model;
			}
			Window.Record(*this, *Status, true);
		}
	}

	virtual void RecordAndPublishFrame() override
	{
		check(FVaCuusUIThread::IsInUIThread());
		if (Phase < 3)
		{
			Context->Update();
			++Status->FramesRecorded;
			if (Phase < 2)
			{
				Status->LastPublishedCommands.store(12);
				Status->LastPublishedDrawCalls.store(3);
				++Status->FramesPublished;
			}
		}
		else if (Phase == 3)
		{
			++Status->FramesSlept;
		}
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusRuntimeProfilerTest, "VaCuus.Profile.Runtime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusRuntimeProfilerTest::RunTest(const FString&)
{
	using namespace VaCuusProfile;
	if (!TestFalse(TEXT("Rml is available for the test"), FVaCuusEngine::Get().IsInitialized()))
	{
		return false;
	}
	FVaCuusUIThread Worker(FVaCuusEngine::Get());
	if (!TestTrue(TEXT("Inline worker"), Worker.StartInline())) return false;

	const uint32 Id = Worker.AllocateViewId();
	auto Owned = MakeUnique<VaCuusProfilerTest::FHost>();
	auto* Host = Owned.Get();
	Worker.EnqueueAddView(Id, MoveTemp(Owned), FIntPoint(640, 480), MakeShared<FVaCuusViewStatus>());
	Worker.EnqueueLoadDocumentFromMemory(Id, TEXT(R"RML(<rml><head><style>
		body {font-family: LatoLatin;}
		#panel {display:block; width:60px; height:40px; tab-index:auto; background-color:#000000;}
		</style></head><body><div id="panel"/><input type="password" id="login" value="never-log-this"/></body></rml>)RML"), 1);
	Worker.RunFrameInline();
	if (!TestEqual(TEXT("All probe phases completed"), Host->Phase, 5)) return false;

	auto& Report = Host->Window;
	TestEqual(TEXT("Published frames"), Report.Published, 2);
	TestEqual(TEXT("Recorded without publishing"), Report.Withheld, 1);
	TestEqual(TEXT("Static sleep"), Report.Sleeping, 1);
	TestEqual(TEXT("Panel deferral"), Report.Deferred, 1);
	TestEqual(TEXT("Last published draw count"), Report.Draws, 3);
	TestEqual(TEXT("Last published command count"), Report.Commands, 12);
	TestTrue(TEXT("Timed call"), Report.TotalMs >= Report.PeakMs && Report.PeakMs > 0);
	TestTrue(TEXT("Recorded input on publish"), (Report.Signals & Input) != 0);
	TestTrue(TEXT("Unpublished signal excluded"), (Report.Signals & Model) == 0);
	TestTrue(TEXT("Box count includes the document"), Report.Boxes >= 3);
	const auto Rows = Report.Details();
	const FString Dump = FString::Join(Rows, TEXT("\n"));
	TestTrue(TEXT("Changed element is ranked first"), Rows.Num() > 1 && Rows[1].Contains(TEXT("div#panel")));
	TestTrue(TEXT("Geometry, focus and paint changes measured"),
		Dump.Contains(TEXT("85.0x40.0")) && Dump.Contains(TEXT("geometry")) && Dump.Contains(TEXT("paint")) &&
		Dump.Contains(TEXT("focused")));
	TestFalse(TEXT("No private field contents"), Dump.Contains(TEXT("never-log-this")));
	Report.ResetCounters();
	TestEqual(TEXT("New interval"), Report.Samples, 0);
	TestTrue(TEXT("Keep the last baseline without old change counts"),
		!Report.Elements.IsEmpty() && !Report.Elements.ContainsByPredicate([](const FElement& Row) { return Row.ChangedFrames != 0; }));
	return true;
}
#endif
