// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "VaCuusInputProfile.h"
#include "VaCuusJsDomTestRig.h"
#include "VaCuusSubsystem.h"
#include "VaCuusTestClock.h"
#include "VaCuusView.h"
#include "VaCuusWorldMarkers.h"

#include "Engine/GameInstance.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusJsModelChangeTest, "VaCuus.Js.Events.ModelChange",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusJsModelChangeTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusJsDomTest;
	// The listener must be in the same drain as both loads. Otherwise the worker
	// may finish DataApply before ExecuteScript is queued (VaCuusUIThread.cpp:1032-1041).
	VaCuusTestClock::SetPreviewTick(0);
	ON_SCOPE_EXIT { VaCuusTestClock::SetPreviewTick(-1); };
	FDomTestRig Rig;
	const auto Boot = Rig.Boot(*this);
	if (Boot != FDomTestRig::EBoot::Ok) return Boot == FDomTestRig::EBoot::Skip;

	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>());
	TStrongObjectPtr<UVaCuusSubsystem> Subsystem(NewObject<UVaCuusSubsystem>(Instance.Get()));
	auto Owned = MakeUnique<FDomProbeHost>(TEXT("vacuus_model_updates"));
	FDomProbeHost* Probe = Owned.Get();
	UVaCuusView* View = Subsystem->CreateView(MoveTemp(Owned), FIntPoint(400, 300));
	if (!TestNotNull(TEXT("Game model view"), View)) return false;
	ON_SCOPE_EXIT { Subsystem->DestroyView(View); };
	const uint32 Id = View->GetViewId();
	FVaCuusInputProfileData Controls;
	FVaCuusMarkerFrame Markers;
	auto Update = [&]()
	{
		View->BindOrUpdateModel(TEXT("controls"), FVaCuusInputProfileData::StaticStruct(), &Controls);
		View->BindOrUpdateModel(TEXT("markers"), FVaCuusMarkerFrame::StaticStruct(), &Markers);
		View->PublishModelUpdates();
	};
	Update();
	View->LoadDocumentFromMemory(TEXT("<rml><body/></rml>"));

	FDomProbeHost* OtherProbe = nullptr;
	const uint32 Other = Rig.AddViewWithDocument(OtherProbe, TEXT("vacuus_model_other"), TEXT("<rml><body/></rml>"));
	if (!Rig.RunOnUI([=]()
	{
		FWrappedDomHost::Inner->BindDocumentForTest(Id, Probe->GetDocument());
		FWrappedDomHost::Inner->BindDocumentForTest(Other, OtherProbe->GetDocument());
	})) return false;

	TestEqual(TEXT("Another view subscribes to the same name"), Rig.Eval(Other,
		"globalThis.changes=0; typeof vacuus.onModelChange('controls', () => changes++)"), FString(TEXT("function")));
	TestEqual(TEXT("Subscriptions do not fire on registration"), Rig.Eval(Id,
		"globalThis.events=[];"
		"globalThis.stop=vacuus.onModelChange('controls',()=>{events.push('once'); stop(); stop(); remove();});"
		"globalThis.remove=vacuus.onModelChange('controls',()=>events.push('removed'));"
		"vacuus.onModelChange('controls',()=>{"
		"const a=vacuus.model('controls'), b=vacuus.model('markers');"
		"events.push(a.get('Bindings.size')+'/'+a.get('Bindings[0].Key')+'/'+b.get('Markers[0].Visible'));});"
		"vacuus.onModelChange('unused',()=>events.push('wrong')); events.length"), FString(TEXT("0")));

	Controls.Bindings.AddDefaulted_GetRef().Key = TEXT("J");
	Markers.Markers.AddDefaulted_GetRef().Visible = true;
	Update();
	TestEqual(TEXT("Callbacks read both fresh shadows and can unmount siblings"),
		Rig.Eval(Id, "events.join('|')"), FString(TEXT("once|1/J/true")));
	Update();
	TestEqual(TEXT("Unchanged values produce no callback"), Rig.Eval(Id, "events.length"), FString(TEXT("2")));
	Controls.Bindings[0].Key = TEXT("K");
	Update();
	// The probe host rejects file loads and keeps the previous document. Its live
	// listener must receive the new value even when the load consumed the update.
	View->LoadDocument(TEXT("missing.rml"));
	TestEqual(TEXT("Only the live listener fires again"), Rig.Eval(Id, "events.join('|')"), FString(TEXT("once|1/J/true|1/K/true")));
	TestEqual(TEXT("No cross-view dispatch"), Rig.Eval(Other, "changes"), FString(TEXT("0")));
	if (!Rig.RunOnUI([Id]() { FWrappedDomHost::Inner->OnDocumentClosing(Id); })) return false;
	Controls.Bindings[0].Key = TEXT("L");
	Update();
	TestEqual(TEXT("Closed document releases its subscriptions"), Rig.Eval(Id, "events.length"), FString(TEXT("3")));

	// Both loads and the subscription run before DataApply. The second load has
	// nothing left to consume and must not cancel the first load's notification.
	Controls.Bindings[0].Key = TEXT("M");
	Update();
	View->LoadDocumentFromMemory(TEXT("<rml><body/></rml>"));
	View->LoadDocumentFromMemory(TEXT("<rml><body/></rml>"));
	View->ExecuteScript(TEXT("globalThis.count=0; vacuus.onModelChange('controls',()=>count++);"));
	TestEqual(TEXT("One delivery after the queued loads"), Rig.Eval(Id, "count"), FString(TEXT("1")));
	Update();
	TestEqual(TEXT("No duplicate delivery in the next frame"), Rig.Eval(Id, "count"), FString(TEXT("1")));
	TestEqual(TEXT("No JS exceptions"), FWrappedDomHost::Inner->GetRuntime()->GetNumErrors(), uint64(0));
	return true;
}

#endif
