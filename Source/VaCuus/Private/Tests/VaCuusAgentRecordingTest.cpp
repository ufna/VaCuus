// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING && !UE_BUILD_TEST
#include "VaCuus.h"
#include "VaCuusInputEvent.h"
#include "VaCuusBoundModel.h"
#include "VaCuusModelLayoutTestTypes.h"
#include "VaCuusTestClock.h"
#include "VaCuusUIThread.h"
#include "VaCuusTestDocumentHost.h"
#include "VaCuusViewStatus.h"
#include "Misc/ScopeExit.h"
#include "Serialization/JsonSerializer.h"
#include "InputCoreTypes.h"

namespace VaCuusAgentTest
{
class FInputHost final : public FVaCuusTestDocumentHost
{
public:
	FInputHost() : FVaCuusTestDocumentHost(TEXT("Recorder"), "Tests/Recorder.rml", Rml::FocusFlag::Document) {}
	void SetVisible(bool) override {}
	void RecordAndPublishFrame() override
	{
		check(FVaCuusUIThread::IsInUIThread());
		GetContext()->Update();
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusRecorderTest, "VaCuus.Agent.RecordActions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusRecorderTest::RunTest(const FString& Parameters)
{
	// Keep the failed load and the score change in one UI frame (VaCuusUIThread.cpp:1032-1041).
	VaCuusTestClock::SetPreviewTick(0);
	ON_SCOPE_EXIT { VaCuusTestClock::SetPreviewTick(-1); };
	auto& Module = FVaCuusModule::Get();
	auto* Thread = Module.GetOrStartUIThread();
	if (!Thread) return false;
	ON_SCOPE_EXIT { Module.StopUIThread(); };
	const auto Id = Thread->AllocateViewId();
	Thread->EnqueueAddView(Id, MakeUnique<VaCuusAgentTest::FInputHost>(), FIntPoint(480, 360), MakeShared<FVaCuusViewStatus>());
	const auto Model = MakeShared<FVaCuusBoundModel>(TEXT("stats"), FVaCuusArrayTestModel::StaticStruct());
	Thread->EnqueueBindModel(Id, Model);
	FVaCuusArrayTestModel Data;
	Data.Scalar = 5;
	Data.Numbers = { 7, 8 };
	auto Publish = [&]
	{
		Model->Sample(FVaCuusArrayTestModel::StaticStruct(), &Data);
		Model->PublishPending();
	};
	Publish();
	Thread->EnqueueLoadDocumentFromMemory(Id,
		TEXT(R"(<rml><body style="display:block;width:480px;height:360px;margin:0;">
		<button id="go" style="display:block;width:200px;height:90px;"/>
		<input id="pin" type="password" style="display:block;width:180px;height:30px;"/>
		</body></rml>)"), 1);
	auto Frame = [&]
	{
		const auto Next = Thread->GetFrameCount() + 1;
		Thread->Trigger();
		return Thread->WaitForFrameCount(Next, 5.);
	};
	auto Query = [&](const TCHAR* Request)
	{
		auto Q = MakeShared<FVaCuusAgentQuery>();
		Q->Request = Request;
		Thread->EnqueueAgent(Id, Q);
		for (int I = 0; I < 5 && !Q->Ready.load(std::memory_order_acquire); ++I)
			if (!Frame()) break;
		if (!Q->Ready.load(std::memory_order_acquire))
		{
			AddError(TEXT("No response"));
			return FString();
		}
		TestTrue(*Q->Response, Q->Response.Contains(TEXT("\"ok\":true")));
		return Q->Response;
	};
	if (!Frame() || !Frame()) return false;
	Query(TEXT(R"({"op":"record_start"})"));
	Data.Scalar = 6;
	Publish();
	if (!Frame()) return false;
	const FIntPoint Point(45, 28);
	Thread->EnqueueInput(Id, FVaCuusInputEvent::MouseMove(Point, {}));
	Thread->EnqueueInput(Id, FVaCuusInputEvent::MouseButton(true, Point, EKeys::LeftMouseButton, {}));
	Thread->EnqueueInput(Id, FVaCuusInputEvent::MouseButton(false, Point, EKeys::LeftMouseButton, {}));
	if (!Frame()) return false;
	Query(TEXT(R"({"op":"click","arg":"go"})"));
	Query(TEXT(R"({"op":"focus","arg":"pin"})"));
	Query(TEXT(R"({"op":"text","arg":"secret-fixture"})"));
	const auto Raw = Query(TEXT(R"({"op":"record_stop"})"));
	TestFalse(TEXT("Model recording is opt-in"), Raw.Contains(TEXT("\"model\"")));
	TestFalse(TEXT("Omit password text"), Raw.Contains(TEXT("secret-fixture")));
	TSharedPtr<FJsonObject> Response;
	const TArray<TSharedPtr<FJsonValue>>* Steps = nullptr;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Raw), Response) ||
		!Response->TryGetArrayField(TEXT("scenario"), Steps)) return false;
	int32 Clicks = 0;
	for (const auto& Step : *Steps)
	{
		FString Target;
		if (Step->AsObject()->TryGetStringField(TEXT("click"), Target) && Target == TEXT("go")) ++Clicks;
	}
	TestEqual(TEXT("One player click and one agent click, each exactly once"), Clicks, 2);
	TestEqual(TEXT("One private action skipped"), Response->GetNumberField(TEXT("skipped")), 1.);

	Query(TEXT(R"({"op":"record_start","state":true})"));
	Data.Scalar = 9;
	Publish();
	// A failed file load leaves this recording active. The score change must
	// still precede the click, not get folded into the later array change.
	Thread->EnqueueLoadDocumentFile(Id, TEXT("missing.rml"), 2);
	if (!Frame()) return false;
	Query(TEXT(R"({"op":"click","arg":"go"})"));
	Data.Numbers = { 19, 20, 21 };
	Publish();
	if (!Frame()) return false;
	const FString Timeline = Query(TEXT(R"({"op":"record_stop"})"));
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Timeline), Response) ||
		!Response->TryGetArrayField(TEXT("scenario"), Steps)) return false;
	TArray<FString> Sequence;
	for (const auto& Step : *Steps)
	{
		const auto& Object = Step->AsObject();
		if (Object->HasField(TEXT("click"))) Sequence.Add(TEXT("click"));
		if (!Object->HasField(TEXT("model"))) continue;
		const auto& Patch = Object->GetObjectField(TEXT("model"));
		TestEqual(TEXT("Bound model name"), Patch->GetStringField(TEXT("name")), FString(TEXT("stats")));
		const auto& Values = Patch->GetObjectField(TEXT("values"));
		TestEqual(TEXT("Only changed top-level fields"), Values->Values.Num(), 1);
		if (Values->HasField(TEXT("Scalar")))
		{
			Sequence.Add(TEXT("score"));
			TestEqual(TEXT("Numeric score"), Values->GetNumberField(TEXT("Scalar")), 9.);
		}
		if (Values->HasField(TEXT("Numbers")))
		{
			Sequence.Add(TEXT("items"));
			const auto& Items = Values->GetArrayField(TEXT("Numbers"));
			if (TestEqual(TEXT("Whole resized array"), Items.Num(), 3))
				TestEqual(TEXT("Latest item"), Items.Last()->AsNumber(), 21.);
		}
	}
	TestEqual(TEXT("Updates bracket the click"), FString::Join(Sequence, TEXT("/")), FString(TEXT("score/click/items")));
	return true;
}
#endif
