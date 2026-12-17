// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"
IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, ReaderProbe, "ReaderProbe");

#if WITH_DEV_AUTOMATION_TESTS && WITH_ACCESSIBILITY
#include "Announcement/ScreenReaderAnnouncementChannel.h"
#include "GenericPlatform/TextToSpeechBase.h"
#include "Widgets/Accessibility/SlateCoreAccessibleWidgets.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "VaCuus.h"
#include "VaCuusDocumentHost.h"
#include "VaCuusSlateView.h"
#include "VaCuusSubsystem.h"
#include "VaCuusUIThread.h"
#include "VaCuusView.h"
#include "SVaCuusWidget.h"

// Capture the actual utterance after Unreal ScreenReader has built and scheduled it.
class FSpeechTranscript final : public FTextToSpeechBase
{
public:
	void Speak(const FString& Phrase) override { Last = Phrase; }
	void StopSpeaking() override {}
	bool IsSpeaking() const override { return false; }
	FString Last;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReaderProbe, "VaCuus.Reader.Announcements",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReaderProbe::RunTest(const FString&)
{
	auto& Module = FVaCuusModule::Get();
	if (!TestNull(TEXT("Run in isolation"), Module.GetUIThread())) return false;
	auto* Thread = Module.GetOrStartUIThread();
	if (!TestNotNull(TEXT("UI thread"), Thread)) return false;
	ON_SCOPE_EXIT { Module.StopUIThread(); };
	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>());
	TStrongObjectPtr<UVaCuusSubsystem> UI(NewObject<UVaCuusSubsystem>(Instance.Get()));
	auto Surface = VaCuusSlateView::MakeElement();
	auto* View = UI->CreateView(VaCuusSlateView::MakeDocumentHost(Surface), FIntPoint(600,400));
	if (!TestNotNull(TEXT("View"), View)) return false;
	auto Widget = SNew(SVaCuusWidget, View, Surface, false);
	ON_SCOPE_EXIT { Widget->DetachView(); UI->DestroyView(View); };
	View->LoadDocumentFromMemory(TEXT(R"(<rml><head><style>
body{display:block;width:600px;height:400px;font-family:LatoLatin;font-size:16px;}
input,button{display:block;width:250px;height:40px;}
</style></head><body>
<button aria-label="Start route">Go</button>
<input type="checkbox" aria-label="Voice prompts"/>
<input type="password" aria-label="Lobby PIN" value="NeverAnnounce"/>
<button aria-hidden="true">HiddenControl</button>
</body></rml>)"));
	auto Sync = [&]
	{
		Widget->SyncAccessibilityForTesting(true);
		for (int I=0; I<3; ++I)
		{
			const auto Next = Thread->GetFrameCount()+1;
			Thread->Trigger();
			if (!TestTrue(TEXT("Frame arrived"), Thread->WaitForFrameCount(Next,5))) return false;
		}
		View->PollStatus();
		Widget->SyncAccessibilityForTesting(true);
		return TestEqual(TEXT("Hidden control omitted"), Widget->GetChildren()->Num(), 3);
	};
	if (!Sync()) return false;
	auto Say = [&](int32 Index, const TCHAR* Label)
	{
		const auto Proxy = Widget->GetChildren()->GetChildAt(Index)->CreateAccessibleWidget();
		auto Speech = MakeShared<FSpeechTranscript>();
		FScreenReaderAnnouncementChannel Channel(Speech);
		Channel.Activate();
		Channel.RequestSpeakWidget(Proxy);
		Channel.Deactivate();
		TestTrue(TEXT("Screen reader announced label"), Speech->Last.Contains(Label));
		if (TestFalse(TEXT("No password disclosure"), Speech->Last.Contains(TEXT("NeverAnnounce"))))
			AddInfo(FString::Printf(TEXT("ScreenReader [%d] %s"), Index, *Speech->Last));
		return Speech->Last;
	};
	Say(0, TEXT("Start route"));
	const FString Before = Say(1, TEXT("Voice prompts"));
	TestTrue(TEXT("Initial state spoken"), Before.Contains(TEXT("Unchecked"), ESearchCase::CaseSensitive));
	TestTrue(TEXT("Protected edit spoken"), Say(2, TEXT("Lobby PIN")).Contains(TEXT("Hidden")));
	auto Checkbox = Widget->GetChildren()->GetChildAt(1)->CreateAccessibleWidget();
	auto* Action = Checkbox->AsActivatable();
	if (!TestNotNull(TEXT("Toggle supported"), Action)) return false;
	Action->Activate();
	if (!Sync()) return false;
	const FString After = Say(1, TEXT("Voice prompts"));
	TestTrue(TEXT("New state spoken"), After.Contains(TEXT("Checked"), ESearchCase::CaseSensitive));
	return TestNotEqual(TEXT("Toggling changes spoken state"), After, Before);
}
#endif
