// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING && !UE_BUILD_TEST
#include "VaCuus.h"
#include "VaCuusInputEvent.h"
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
	auto& Module = FVaCuusModule::Get();
	auto* Thread = Module.GetOrStartUIThread();
	if (!Thread) return false;
	ON_SCOPE_EXIT { Module.StopUIThread(); };
	const auto Id = Thread->AllocateViewId();
	Thread->EnqueueAddView(Id, MakeUnique<VaCuusAgentTest::FInputHost>(), FIntPoint(480, 360), MakeShared<FVaCuusViewStatus>());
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
	const FIntPoint Point(45, 28);
	Thread->EnqueueInput(Id, FVaCuusInputEvent::MouseMove(Point, {}));
	Thread->EnqueueInput(Id, FVaCuusInputEvent::MouseButton(true, Point, EKeys::LeftMouseButton, {}));
	Thread->EnqueueInput(Id, FVaCuusInputEvent::MouseButton(false, Point, EKeys::LeftMouseButton, {}));
	if (!Frame()) return false;
	Query(TEXT(R"({"op":"click","arg":"go"})"));
	Query(TEXT(R"({"op":"focus","arg":"pin"})"));
	Query(TEXT(R"({"op":"text","arg":"secret-fixture"})"));
	const auto Raw = Query(TEXT(R"({"op":"record_stop"})"));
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
	return true;
}
#endif
