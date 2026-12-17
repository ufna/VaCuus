// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Abilities/GameplayAbility.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemTestAttributeSet.h"
#include "CoreGlobals.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameplayAbilitySpec.h"
#include "GameplayEffect.h"
#include "ScalableFloat.h"
#include "TimerManager.h"
#include "UObject/UnrealType.h"
#include "VaCuusGASBinding.h"
#include "Engine/GameInstance.h"
#include "HAL/PlatformProcess.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"
#include "VaCuus.h"
#include "VaCuusDocumentHost.h"
#include "VaCuusEngine.h"
#include "VaCuusInteractiveSnapshot.h"
#include "VaCuusSlateView.h"
#include "VaCuusSubsystem.h"
#include "VaCuusUIThread.h"
#include "VaCuusView.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusGASBindingTest, "VaCuus.GAS.AbilitySystemModel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusGASBindingTest::RunTest(const FString& Parameters)
{
	if (!FPlatformProcess::SupportsMultithreading())
	{
		AddInfo(TEXT("Skipped because the binding fixture needs a worker thread"));
		return true;
	}
	if (!TestFalse(TEXT("No existing RmlUi owner"), FVaCuusEngine::Get().IsInitialized())) return false;
	FVaCuusModule& Module = FVaCuusModule::Get();
	FVaCuusUIThread* Thread = Module.GetOrStartUIThread();
	if (!TestNotNull(TEXT("UI thread"), Thread)) return false;
	ON_SCOPE_EXIT { Module.StopUIThread(); };

	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>());
	TStrongObjectPtr<UVaCuusSubsystem> Subsystem(NewObject<UVaCuusSubsystem>(Instance.Get()));
	const auto Element = VaCuusSlateView::MakeElement();
	UVaCuusView* View = Subsystem->CreateView(VaCuusSlateView::MakeDocumentHost(Element), FIntPoint(400, 300));
	if (!TestNotNull(TEXT("View"), View)) return false;
	ON_SCOPE_EXIT { if (View->IsViewValid()) Subsystem->DestroyView(View); };

	auto Pump = [this, Thread, View]()
	{
		View->PublishModelUpdates();
		for (int32 Index = 0; Index < 2; ++Index)
		{
			const uint64 Next = Thread->GetFrameCount() + 1;
			Thread->Trigger();
			if (!TestTrue(TEXT("Worker completed a frame"), Thread->WaitForFrameCount(Next, 5.0))) return false;
		}
		View->PollStatus();
		return true;
	};
	auto Measured = [View](int32 Key)
	{
		return View->GetSnapshot().MeasuredRects.ContainsByPredicate(
			[Key](const FVaCuusMeasuredRect& Box) { return Box.Key == Key; });
	};

	if (!TestNotNull(TEXT("Engine"), GEngine)) return false;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Isolated game world"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	AActor* Owner = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("ASC owner"), Owner)) return false;
	UAbilitySystemComponent* ASC = NewObject<UAbilitySystemComponent>(Owner);
	ASC->RegisterComponentWithWorld(World);
	ASC->InitAbilityActorInfo(Owner, Owner);

	const FGameplayAttribute Mana(FindFProperty<FProperty>(UAbilitySystemTestAttributeSet::StaticClass(),
		GET_MEMBER_NAME_CHECKED(UAbilitySystemTestAttributeSet, Mana)));
	if (!TestTrue(TEXT("Real GAS attribute"), Mana.IsValid())) return false;
	TestNull(TEXT("Invalid selection rejected"), UVaCuusGASBinding::WatchAbilitySystem(View, ASC, {FGameplayAttribute()}));
	TestFalse(TEXT("Failed selection leaves no binding"), View->HasModel(TEXT("gas")));

	UVaCuusGASBinding* Binding = UVaCuusGASBinding::WatchAbilitySystem(View, ASC, {Mana});
	if (!TestNotNull(TEXT("Live binding"), Binding)) return false;
	ON_SCOPE_EXIT { Binding->Stop(); };
	const FVaCuusGASModel& Model = Binding->Snapshot;
	if (!TestEqual(TEXT("Missing set keeps its row"), Model.Attributes.Num(), 1)) return false;
	TestFalse(TEXT("Missing set is distinguishable from zero"), Model.Attributes[0].Available);
	ASC->InitStats(UAbilitySystemTestAttributeSet::StaticClass(), nullptr);
	ASC->SetNumericAttributeBase(Mana, 42.f);
	TestTrue(TEXT("Attribute delegate sees a late set"), Model.Attributes[0].Available);
	TestEqual(TEXT("Delegate publishes without waiting for timer"), Model.Attributes[0].Current, 42.f);

	if (!Pump()) return false;
	View->LoadDocumentFromMemory(TEXT(
		"<rml><head><style>body{display:block;width:100%;height:100%;}div{display:block;width:8px;height:8px;}"
		"</style></head><body data-model=\"gas\">"
		"<div data-attr-vacuus-measure=\"Attributes[0].Current\"/>"
		"<div data-for=\"effect : Effects\"><div data-attr-vacuus-measure=\"effect.Stacks + 100\"/></div>"
		"<div data-for=\"ability : Abilities\"><div data-attr-vacuus-measure=\"ability.Level + 200\"/></div>"
		"</body></rml>"));
	if (!Pump()) return false;
	TestTrue(TEXT("RML sees the initial attribute"), Measured(42));

	UGameplayEffect* Buff = NewObject<UGameplayEffect>();
	Buff->DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayModifierInfo& Modifier = Buff->Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = Mana;
	Modifier.ModifierOp = EGameplayModOp::Additive;
	Modifier.ModifierMagnitude = FScalableFloat(13.f);
	const FActiveGameplayEffectHandle Effect = ASC->ApplyGameplayEffectToSelf(Buff, 2.f, ASC->MakeEffectContext());
	if (!TestTrue(TEXT("Infinite modifier applied"), Effect.IsValid())) return false;
	TestEqual(TEXT("Attribute delegate observes the modifier"), Model.Attributes[0].Current, 55.f);
	TestEqual(TEXT("Modifier leaves base intact"), Model.Attributes[0].Base, 42.f);

	const FGameplayAbilitySpecHandle Ability = ASC->GiveAbility(FGameplayAbilitySpec(UGameplayAbility::StaticClass(), 3, 7));
	if (!TestTrue(TEXT("Granted ability"), Ability.IsValid()) ||
		!TestTrue(TEXT("Activated ability"), ASC->TryActivateAbility(Ability))) return false;

	// Promote pending timers, then advance only this timer manager. It ticks at
	// most once per frame (TimerManager.cpp:1137-1140,1375-1390).
	World->GetTimerManager().Tick(0.f);
	{
		TGuardValue<uint64> Frame(GFrameCounter, GFrameCounter + 1);
		World->GetTimerManager().Tick(0.25f);
	}
	if (!TestEqual(TEXT("Timer picked up the effect"), Model.Effects.Num(), 1) ||
		!TestEqual(TEXT("Timer picked up the grant"), Model.Abilities.Num(), 1)) return false;
	TestEqual(TEXT("Effect handle"), Model.Effects[0].Handle, Effect.ToString());
	TestEqual(TEXT("Effect level"), Model.Effects[0].Level, 2.f);
	TestEqual(TEXT("Infinite duration"), Model.Effects[0].Remaining, -1.f);
	TestEqual(TEXT("Ability handle"), Model.Abilities[0].Handle, Ability.ToString());
	TestEqual(TEXT("Input binding"), Model.Abilities[0].InputId, 7);
	TestTrue(TEXT("Activation settled before sample"), Model.Abilities[0].Active);
	if (!Pump()) return false;
	TestTrue(TEXT("Modified attribute and both lists reached RML"), Measured(55) && Measured(101) && Measured(203));

	ASC->CancelAbilityHandle(Ability);
	ASC->ClearAbility(Ability);
	ASC->RemoveActiveGameplayEffect(Effect);
	TestTrue(TEXT("Manual refresh after removal"), Binding->Refresh());
	TestTrue(TEXT("Rows disappear"), Model.Effects.IsEmpty() && Model.Abilities.IsEmpty());
	if (!Pump()) return false;
	TestTrue(TEXT("RML drops both rows and restores the attribute"), Measured(42) && !Measured(101) && !Measured(203));

	Binding->Stop();
	ASC->SetNumericAttributeBase(Mana, 91.f);
	TestEqual(TEXT("Stopped subscription stays frozen"), Model.Attributes[0].Current, 42.f);
	TestFalse(TEXT("No delegate left behind"), ASC->GetGameplayAttributeValueChangeDelegate(Mana).IsBoundToObject(Binding));
	TestFalse(TEXT("Stopped binding cannot refresh"), Binding->Refresh());
	TestNull(TEXT("Model spelling is exact"), UVaCuusGASBinding::WatchAbilitySystem(View, ASC, {Mana}, TEXT("GAS")));
	auto* Replacement = UVaCuusGASBinding::WatchAbilitySystem(View, ASC, {Mana}, TEXT("gas"), 0.f);
	if (!TestNotNull(TEXT("New source can reuse the same model"), Replacement)) return false;
	Subsystem->DestroyView(View);
	ASC->SetNumericAttributeBase(Mana, 88.f);
	TestEqual(TEXT("An attribute callback cannot advance a retired view"), Replacement->Snapshot.Attributes[0].Current, 91.f);
	TestFalse(TEXT("Retired binding detached"), ASC->GetGameplayAttributeValueChangeDelegate(Mana).IsBoundToObject(Replacement));
	TestFalse(TEXT("Retired view refuses refresh"), Replacement->Refresh());
	return true;
}
#endif
