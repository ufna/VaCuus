// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "VaCuusJsDomTestRig.h"
#include "VaCuusStyleSet.h"
#include "VaCuusSubsystem.h"
#include "VaCuusTestClock.h"
#include "VaCuusView.h"

#include "Engine/GameInstance.h"
#include "Materials/MaterialInterface.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusJsMaterialControlsTest, "VaCuus.Js.Material.Controls",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusJsMaterialControlsTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusJsDomTest;
	VaCuusTestClock::SetPreviewTick(0);
	ON_SCOPE_EXIT { VaCuusTestClock::SetPreviewTick(-1); };
	FDomTestRig Rig;
	const auto Boot = Rig.Boot(*this);
	if (Boot != FDomTestRig::EBoot::Ok) return Boot == FDomTestRig::EBoot::Skip;

	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>());
	TStrongObjectPtr<UVaCuusSubsystem> Subsystem(NewObject<UVaCuusSubsystem>(Instance.Get()));
	TStrongObjectPtr<UVaCuusStyleSet> Set(NewObject<UVaCuusStyleSet>());
	UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/VaCuus/Spike/M_VaCuusSpike_MID.M_VaCuusSpike_MID"));
	if (!TestNotNull(TEXT("Spike material"), Material)) return false;
	const FString Key = TEXT("probe-mat");
	Set->Materials.Add(Key, Material);
	Set->Materials.Add(TEXT("read-only"), Material);
	auto& Controls = Set->MaterialControls.FindOrAdd(Key);
	Controls.Description = TEXT("A dynamic brush");
	Controls.PreviewEffect = TEXT("plasma");
	Controls.Scalars.Add(TEXT("SpikeScalar"), TEXT("Opacity"));
	Controls.Vectors.Add(TEXT("SpikeColor"), TEXT("Linear tint"));
	Set->StaticMaterials.Add(Key);
	AddExpectedError(TEXT("needs a non-static material"), EAutomationExpectedErrorFlags::Contains, 1);
	TestEqual(TEXT("Static controls refused, sibling accepted"), Subsystem->RegisterStyleSet(Set.Get()), 1);
	Subsystem->UnregisterStyleSet(Set.Get());
	Set->StaticMaterials.Empty();
	ON_SCOPE_EXIT
	{
		Subsystem->UnregisterStyleSet(Set.Get());
		FVaCuusStyleRegistry::FlushPendingReleases_GameThread();
	};
	if (!TestEqual(TEXT("Both styles register"), Subsystem->RegisterStyleSet(Set.Get()), 2)) return false;
	const FString Catalog = Subsystem->GetMaterialCatalogJson();
	TestTrue(TEXT("Catalog has asset path and parameter descriptions"),
		Catalog.Contains(TEXT("M_VaCuusSpike_MID")) && Catalog.Contains(TEXT("Opacity")));
	auto Read = [&]() { return FVaCuusStyleRegistry::GetRegisteredMaterialForTest_GameThread(Key); };
	const UMaterialInterface* Managed = Read();
	if (!TestNotNull(TEXT("Managed instance"), Managed)) return false;
	TestTrue(TEXT("Managed key gets its own instance"), Managed != Material);
	TestTrue(TEXT("Read-only key keeps the source"), FVaCuusStyleRegistry::GetRegisteredMaterialForTest_GameThread(
		TEXT("read-only")) == Material);

	auto Host = MakeUnique<FDomProbeHost>(TEXT("vacuus_material_controls"));
	auto* Probe = Host.Get();
	UVaCuusView* View = Subsystem->CreateView(MoveTemp(Host), FIntPoint(400, 300));
	if (!TestNotNull(TEXT("Game view"), View)) return false;
	ON_SCOPE_EXIT { if (View) Subsystem->DestroyView(View); };
	const uint32 Id = View->GetViewId();
	View->LoadDocumentFromMemory(TEXT("<rml><body/></rml>"));
	if (!Rig.RunOnUI([=]() { FWrappedDomHost::Inner->BindDocumentForTest(Id, Probe->GetDocument()); })) return false;

	TestEqual(TEXT("Names, permissions and fresh catalog copies"), Rig.Eval(Id,
		"const catalog = vacuus.materials(); const brush = catalog.materials['probe-mat'];"
		"brush.description='changed';"
		"[catalog.version, vacuus.materials().materials['probe-mat'].description, brush.preview.effect,"
		"brush.parameters.SpikeScalar.type, brush.parameters.SpikeColor.default.length,"
		"Object.keys(catalog.materials['read-only'].parameters).length].join('/')"),
		FString(TEXT("1/A dynamic brush/plasma/scalar/4/0")));
	TestEqual(TEXT("Missing keys, unlisted controls, wrong shape and invalid floats refused"), Rig.Eval(Id,
		"const s = vacuus.setMaterialScalar, v = vacuus.setMaterialVector, k = 'probe-mat', p = 'SpikeScalar';"
		"[s('missing',p,1),s('read-only',p,1),s(k,'Other',1),s(k,p+'\\0',1),s(k,p,NaN),s(k,p,1e99),"
		"s(k,'SpikeColor',1),v(k,p,1,1,1,1),v(k,'SpikeColor',1,1,1)].every(x=>x===false)"), FString(TEXT("true")));
	const FHashedMaterialParameterInfo Scalar(FName(TEXT("SpikeScalar")));
	const FHashedMaterialParameterInfo Vector(FName(TEXT("SpikeColor")));
	float Original = 0;
	TestTrue(TEXT("Source declares scalar"), Material->GetScalarParameterValue(Scalar, Original));
	TestEqual(TEXT("Both typed updates accepted"), Rig.Eval(Id,
		"s(k,p,0.25) && v(k,'SpikeColor',1,0.5,0.25,1)"), FString(TEXT("true")));
	float Power = 0;
	FLinearColor Tint = FLinearColor::Black;
	TestTrue(TEXT("Pending until game tick"), Managed->GetScalarParameterValue(Scalar, Power) && Power == Original);
	Subsystem->Tick(0);
	TestTrue(TEXT("Scalar reached MID"), Managed->GetScalarParameterValue(Scalar, Power) && Power == 0.25f);
	TestTrue(TEXT("Linear vector reached MID"), Managed->GetVectorParameterValue(Vector, Tint) &&
		Tint == FLinearColor(1, 0.5f, 0.25f, 1));
	TestTrue(TEXT("Shared source untouched"), Material->GetScalarParameterValue(Scalar, Power) && Power == Original);
	TestEqual(TEXT("Catalog stays at registration defaults"), Subsystem->GetMaterialCatalogJson(), Catalog);

	TestEqual(TEXT("Queue before replacement"), Rig.Eval(Id, "s(k,p,0.75)"), FString(TEXT("true")));
	Subsystem->UnregisterStyleSet(Set.Get());
	if (!TestEqual(TEXT("Re-register same key"), Subsystem->RegisterStyleSet(Set.Get()), 2)) return false;
	Subsystem->Tick(0);
	TestTrue(TEXT("Late write cannot reach replacement"), Read() && Read()->GetScalarParameterValue(Scalar, Power) && Power == Original);
	const uint64 StableId = FVaCuusStyleRegistry::GetSnapshot_GameThread()->KeyToId.FindChecked(Key);
	TestFalse(TEXT("Wrong owner cannot write"), FVaCuusStyleRegistry::ApplyMaterialParameter_GameThread(
		Instance.Get(), StableId, TEXT("SpikeScalar"), false, FLinearColor::Black));
	TestEqual(TEXT("Queue before teardown"), Rig.Eval(Id, "s(k,p,0.125)"), FString(TEXT("true")));
	Subsystem->DestroyView(View);
	View = nullptr;
	Subsystem->Tick(0);
	TestTrue(TEXT("Dead view drops writes"), Read() && Read()->GetScalarParameterValue(Scalar, Power) && Power == Original);
	TStrongObjectPtr<UGameInstance> OtherGame(NewObject<UGameInstance>());
	TStrongObjectPtr<UVaCuusSubsystem> Other(NewObject<UVaCuusSubsystem>(OtherGame.Get()));
	Other->UnregisterStyleSet(Set.Get());
	FVaCuusStyleRegistry::UnregisterWriter_GameThread(Other.Get());
	TestNotNull(TEXT("Another game instance cannot unregister this set"), Read());
	FVaCuusStyleRegistry::UnregisterWriter_GameThread(Subsystem.Get());
	TestNull(TEXT("Owner teardown removed the dynamic key"), Read());
	TestNull(TEXT("Owner teardown removed its read-only sibling"),
		FVaCuusStyleRegistry::GetRegisteredMaterialForTest_GameThread(TEXT("read-only")));
	TestEqual(TEXT("No JS exceptions"), FWrappedDomHost::Inner->GetRuntime()->GetNumErrors(), uint64(0));
	return true;
}

#endif
