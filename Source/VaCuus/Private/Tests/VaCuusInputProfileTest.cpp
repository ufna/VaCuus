// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "VaCuus.h"
#include "VaCuusEngine.h"
#include "VaCuusInputProfile.h"
#include "VaCuusModelTestHost.h"
#include "VaCuusSubsystem.h"
#include "VaCuusView.h"
#include "VaCuusWorldMarkers.h"

#include "Engine/GameInstance.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Misc/ScopeExit.h"
#include "PlayerMappableKeySettings.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"
#include "UserSettings/EnhancedInputUserSettings.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusInputProfileTest, "VaCuus.Game.InputProfile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusInputProfileTest::RunTest(const FString& Parameters)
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

	// Transient settings exercise the real Enhanced Input registry without
	// loading or saving the editor user's actual preferences.
	TStrongObjectPtr<UEnhancedInputUserSettings> Settings(NewObject<UEnhancedInputUserSettings>());
	FPlayerMappableKeyProfileCreationArgs ProfileArgs;
	ProfileArgs.ProfileType = UEnhancedPlayerMappableKeyProfile::StaticClass();
	ProfileArgs.ProfileStringIdentifier = TEXT("Exploration");
	ProfileArgs.bSetAsCurrentProfile = true;
	if (!TestNotNull(TEXT("First profile"), Settings->CreateNewKeyProfile(ProfileArgs))) return false;

	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>());
	TStrongObjectPtr<UVaCuusSubsystem> Subsystem(NewObject<UVaCuusSubsystem>(Instance.Get()));
	auto Host = MakeUnique<VaCuusModelTest::FProbeHost>(TEXT("vacuus_input_profile"));
	const auto* Probe = Host.Get();
	UVaCuusView* View = Subsystem->CreateView(MoveTemp(Host), FIntPoint(400, 300));
	if (!TestNotNull(TEXT("View"), View)) return false;
	ON_SCOPE_EXIT { if (View->IsViewValid()) Subsystem->DestroyView(View); };

	TestNull(TEXT("No local player cannot select another player's profile"), UVaCuusInputProfile::WatchInputProfile(View, nullptr));
	UVaCuusInputProfile* Watcher = UVaCuusInputProfile::WatchSettings(View, Settings.Get());
	if (!TestNotNull(TEXT("Live subscription"), Watcher)) return false;
	TestTrue(TEXT("No registered contexts yet"), Watcher->Snapshot.Bindings.IsEmpty());

	// The engine exposes this asset property in the Details panel. Populate
	// the same reflected field on a transient action to avoid cooked test assets.
	const FObjectPropertyBase* Field = FindFProperty<FObjectPropertyBase>(UInputAction::StaticClass(), TEXT("PlayerMappableKeySettings"));
	if (!TestNotNull(TEXT("Player mappable action settings property"), Field)) return false;
	UInputMappingContext* Context = NewObject<UInputMappingContext>(Settings.Get());
	auto AddAction = [Context, Field](FName Name)
	{
		UInputAction* Action = NewObject<UInputAction>(Context);
		UPlayerMappableKeySettings* Mapping = NewObject<UPlayerMappableKeySettings>(Action);
		Mapping->Name = Name;
		Mapping->DisplayName = FText::FromName(Name);
		Field->SetObjectPropertyValue_InContainer(Action, Mapping);
		return Action;
	};
	const UInputAction* Climb = AddAction(TEXT("Climb"));
	Context->MapKey(Climb, EKeys::SpaceBar);
	Context->MapKey(Climb, EKeys::Gamepad_FaceButton_Bottom);
	Context->MapKey(AddAction(TEXT("Sprint")), EKeys::F);
	if (!TestTrue(TEXT("Registered transient IMC"), Settings->RegisterInputMappingContext(Context)) ||
		!TestEqual(TEXT("Late registration refreshed every slot"), Watcher->Snapshot.Bindings.Num(), 3)) return false;

	const auto Flush = [&]()
	{
		View->PublishModelUpdates();
		return VaCuusModelTest::RunFrames(*Thread, 2);
	};
	if (!TestTrue(TEXT("Initial bindings reached UI"), Flush())) return false;
	View->LoadDocumentFromMemory(TEXT("<rml><body data-model=\"controls\"><div id=\"health\" data-attr-p=\"Bindings[0].Key\"/></body></rml>"));
	if (!TestTrue(TEXT("Loaded controls document"), Flush())) return false;
	TestEqual(TEXT("First key reached the real RML data view"), Probe->Latest.Health, FString(TEXT("SpaceBar")));
	FVaCuusInputBinding Original;
	if (!TestTrue(TEXT("Find by mapping name, slot and hardware"), Watcher->FindBinding(TEXT("Climb"), 0, NAME_None, Original))) return false;
	TestEqual(TEXT("Keyboard family"), Original.Device, FString(TEXT("keyboard")));
	TestEqual(TEXT("Gamepad family"), Watcher->Snapshot.Bindings[1].Device, FString(TEXT("gamepad")));
	TestEqual(TEXT("Controller has its own slot"), Watcher->Snapshot.Bindings[1].Slot, 1);

	using Status = EVaCuusRebindStatus;
	TestTrue(TEXT("Invalid key rejected"), Watcher->RebindKey(Original, EKeys::Invalid).Status == Status::InvalidKey);
	TestTrue(TEXT("Device family protected"), Watcher->RebindKey(Original, EKeys::Gamepad_FaceButton_Right).Status == Status::IncompatibleKey);
	TestTrue(TEXT("Axis mismatch rejected"), Watcher->RebindKey(Original, EKeys::MouseX).Status == Status::IncompatibleKey);
	const FVaCuusRebindResult Conflict = Watcher->RebindKey(Original, EKeys::F);
	TestTrue(TEXT("Mapping conflict reported"), Conflict.Status == Status::Conflict && Conflict.Detail == TEXT("Sprint"));

	TArray<FVaCuusJsKeyValue> Request;
	auto FieldValue = [&Request](const TCHAR* Name, FVaCuusJsValue Value)
	{
		auto& FieldAndValue = Request.AddDefaulted_GetRef();
		FieldAndValue.Key = Name;
		FieldAndValue.Value = MoveTemp(Value);
	};
	FieldValue(TEXT("action"), FVaCuusJsValue::MakeString(Original.Action));
	FieldValue(TEXT("key"), FVaCuusJsValue::MakeString(TEXT("J")));
	FieldValue(TEXT("previous"), FVaCuusJsValue::MakeString(Original.Key));
	FieldValue(TEXT("profile"), FVaCuusJsValue::MakeString(Original.ProfileId));
	FieldValue(TEXT("hardware"), FVaCuusJsValue::MakeString(Original.Hardware));
	FieldValue(TEXT("slot"), FVaCuusJsValue::MakeNumber(.5));
	TestTrue(TEXT("Fractional slot rejected"), Watcher->RebindFromEvent(TEXT("rebind"), Request).Status == Status::InvalidRequest);
	Request.Last().Value.Number = 0;
	TestTrue(TEXT("Explicit event changed the active slot"), Watcher->RebindFromEvent(TEXT("rebind"), Request).Status == Status::Applied);
	TestTrue(TEXT("Repeated request is stale"), Watcher->RebindFromEvent(TEXT("rebind"), Request).Status == Status::StaleBinding);
	TestTrue(TEXT("Rebind updated the model"), Flush());
	TestEqual(TEXT("New key reached RML"), Probe->Latest.Health, FString(TEXT("J")));
	FVaCuusInputBinding Current;
	Watcher->FindBinding(TEXT("Climb"), 0, NAME_None, Current);
	TestTrue(TEXT("Customized state and original key retained"), Current.Customized && Current.DefaultKey == Original.Key);
	TestTrue(TEXT("Reset restores just the slot"), Watcher->ResetKey(Current).Status == Status::Applied);
	TestEqual(TEXT("Pad unchanged"), Watcher->Snapshot.Bindings[1].Key, EKeys::Gamepad_FaceButton_Bottom.GetFName().ToString());

	ProfileArgs.ProfileStringIdentifier = TEXT("Alternate");
	if (!TestNotNull(TEXT("Second profile"), Settings->CreateNewKeyProfile(ProfileArgs))) return false;
	TestEqual(TEXT("Profile switch propagated"), Watcher->Snapshot.ProfileId, ProfileArgs.ProfileStringIdentifier);
	TestTrue(TEXT("Matching key on another profile is still stale"), Watcher->RebindKey(Original, EKeys::G).Status == Status::StaleBinding);
	FVaCuusMarkerFrame OtherData;
	TestFalse(TEXT("Another model cannot overwrite controls"), View->BindOrUpdateModel(TEXT("controls"), FVaCuusMarkerFrame::StaticStruct(), &OtherData));

	Subsystem->DestroyView(View);
	TestFalse(TEXT("View teardown stops the watcher"), Watcher->Refresh());
	TestTrue(TEXT("Old watcher cannot mutate settings"), Watcher->ResetKey(Current).Status == Status::Unavailable);
	return true;
}

#endif
