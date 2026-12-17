// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusInputProfile.h"

#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/PlayerController.h"
#include "GameplayTagContainer.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "UserSettings/EnhancedInputUserSettings.h"
#include "VaCuusView.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(VaCuusInputProfile)

namespace VaCuusInput
{
static UEnhancedInputLocalPlayerSubsystem* GetInput(APlayerController* Player)
{
	return IsValid(Player) ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Player->GetLocalPlayer()) : nullptr;
}

static FString KeyName(const FKey& Key)
{
	return Key.IsValid() ? Key.GetFName().ToString() : FString();
}

static FString HardwareName(FName Hardware)
{
	return Hardware.IsNone() ? FString() : Hardware.ToString();
}

static const TCHAR* Device(const FKey& Key)
{
	if (Key.IsGamepadKey()) return TEXT("gamepad");
	if (Key.IsTouch() || Key.IsGesture()) return TEXT("touch");
	return TEXT("keyboard");
}

static FVaCuusInputProfileData Read(const UEnhancedPlayerMappableKeyProfile& Profile)
{
	FVaCuusInputProfileData Result;
	Result.ProfileId = Profile.GetProfileIdString();
	for (const auto& Pair : Profile.GetPlayerMappingRows())
	{
		for (const FPlayerKeyMapping& Mapping : Pair.Value.Mappings)
		{
			FVaCuusInputBinding& Row = Result.Bindings.AddDefaulted_GetRef();
			Row.ProfileId = Result.ProfileId;
			Row.Action = Pair.Key.ToString();
			Row.Key = KeyName(Mapping.GetCurrentKey());
			Row.DefaultKey = KeyName(Mapping.GetDefaultKey());
			Row.Device = Device(Mapping.GetCurrentKey().IsValid() ? Mapping.GetCurrentKey() : Mapping.GetDefaultKey());
			Row.Slot = static_cast<int32>(Mapping.GetSlot());
			Row.Hardware = HardwareName(Mapping.GetHardwareDeviceId().HardwareDeviceIdentifier);
			Row.DisplayName = Mapping.GetDisplayName().ToString();
			Row.Category = Mapping.GetDisplayCategory().ToString();
			Row.Customized = Mapping.IsCustomized();
		}
	}
	// The profile stores a map of sets. Prompts selecting the first valid slot
	// need the same choice across map rehashes and profile reloads.
	Result.Bindings.Sort([](const FVaCuusInputBinding& A, const FVaCuusInputBinding& B)
	{
		if (A.Action != B.Action) return A.Action < B.Action;
		if (A.Slot != B.Slot) return A.Slot < B.Slot;
		return A.Hardware < B.Hardware;
	});
	return Result;
}

static FVaCuusRebindResult Result(EVaCuusRebindStatus Status, FString Detail = {})
{
	FVaCuusRebindResult Out;
	Out.Status = Status;
	Out.Detail = MoveTemp(Detail);
	return Out;
}
}

UVaCuusInputProfile* UVaCuusInputProfile::WatchInputProfile(UVaCuusView* View, APlayerController* Player,
	const FString& ModelName)
{
	check(IsInGameThread());
	const auto* Input = VaCuusInput::GetInput(Player);
	return Input ? WatchSettings(View, Input->GetUserSettings(), ModelName) : nullptr;
}

UVaCuusInputProfile* UVaCuusInputProfile::WatchSettings(UVaCuusView* View, UEnhancedInputUserSettings* Settings,
	const FString& ModelName)
{
	check(IsInGameThread());
	if (!IsValid(View) || !View->IsViewValid() || !IsValid(Settings) || !Settings->GetActiveKeyProfile())
	{
		return nullptr;
	}

	UVaCuusInputProfile* Watcher = NewObject<UVaCuusInputProfile>(View);
	Watcher->OwnerView = View;
	Watcher->UserSettings = Settings;
	Watcher->BoundName = ModelName;
	if (!Watcher->Refresh()) return nullptr;

	if (View->InputProfile) View->InputProfile->Stop();
	View->InputProfile = Watcher;
	Settings->OnSettingsChanged.AddDynamic(Watcher, &ThisClass::OnSettingsChanged);
	Settings->OnKeyProfileChanged.AddDynamic(Watcher, &ThisClass::OnProfileChanged);
	Settings->OnMappingContextRegistered.AddDynamic(Watcher, &ThisClass::OnMappingRegistered);
	return Watcher;
}

void UVaCuusInputProfile::Stop()
{
	check(IsInGameThread());
	if (UEnhancedInputUserSettings* Settings = UserSettings.Get())
	{
		Settings->OnSettingsChanged.RemoveDynamic(this, &ThisClass::OnSettingsChanged);
		Settings->OnKeyProfileChanged.RemoveDynamic(this, &ThisClass::OnProfileChanged);
		Settings->OnMappingContextRegistered.RemoveDynamic(this, &ThisClass::OnMappingRegistered);
	}
	if (UVaCuusView* View = OwnerView.Get(); View && View->InputProfile == this)
	{
		View->InputProfile = nullptr;
	}
	OwnerView.Reset();
	UserSettings.Reset();
}

TArray<FKey> UVaCuusInputProfile::ResolveActionKeys(APlayerController* Player, const UInputAction* Action)
{
	check(IsInGameThread());
	const auto* Input = VaCuusInput::GetInput(Player);
	return Input && IsValid(Action) ? Input->QueryKeysMappedToAction(Action) : TArray<FKey>();
}

bool UVaCuusInputProfile::Refresh()
{
	check(IsInGameThread());
	UVaCuusView* View = OwnerView.Get();
	const auto* Settings = UserSettings.Get();
	const auto* Profile = Settings ? Settings->GetActiveKeyProfile() : nullptr;
	if (!View || !View->IsViewValid() || !Profile) return false;

	Snapshot = VaCuusInput::Read(*Profile);
	return View->BindOrUpdateModel(BoundName, FVaCuusInputProfileData::StaticStruct(), &Snapshot);
}

void UVaCuusInputProfile::OnSettingsChanged(UEnhancedInputUserSettings*)
{
	Refresh();
}

void UVaCuusInputProfile::OnProfileChanged(const UEnhancedPlayerMappableKeyProfile*)
{
	Refresh();
}

void UVaCuusInputProfile::OnMappingRegistered(const UInputMappingContext*)
{
	Refresh();
}

bool UVaCuusInputProfile::FindBinding(FName Action, int32 Slot, FName Hardware, FVaCuusInputBinding& Binding) const
{
	check(IsInGameThread());
	const FString ActionName = Action.ToString();
	const FString DeviceName = VaCuusInput::HardwareName(Hardware);
	for (const FVaCuusInputBinding& Row : Snapshot.Bindings)
	{
		if (Row.Slot == Slot && Row.Action == ActionName && Row.Hardware == DeviceName)
		{
			Binding = Row;
			return true;
		}
	}
	Binding = {};
	return false;
}

FVaCuusRebindResult UVaCuusInputProfile::RebindKey(const FVaCuusInputBinding& Binding, FKey NewKey, bool bAllowConflict)
{
	return Change(Binding, NewKey, false, bAllowConflict);
}

FVaCuusRebindResult UVaCuusInputProfile::ResetKey(const FVaCuusInputBinding& Binding, bool bAllowConflict)
{
	return Change(Binding, EKeys::Invalid, true, bAllowConflict);
}

FVaCuusRebindResult UVaCuusInputProfile::Change(const FVaCuusInputBinding& Binding, FKey Key, bool bReset, bool bAllowConflict)
{
	check(IsInGameThread());
	using namespace VaCuusInput;
	using Status = EVaCuusRebindStatus;
	UEnhancedInputUserSettings* Settings = UserSettings.Get();
	const auto* Profile = Settings ? Settings->GetActiveKeyProfile() : nullptr;
	if (!Profile || !OwnerView.IsValid() || !OwnerView->IsViewValid()) return Result(Status::Unavailable);
	if (!Profile->GetProfileIdString().Equals(Binding.ProfileId, ESearchCase::CaseSensitive) ||
		Binding.Slot < 0 || Binding.Slot >= static_cast<int32>(EPlayerMappableKeySlot::Unspecified) ||
		Binding.Action.IsEmpty() || Binding.Action.Len() >= NAME_SIZE || Binding.Hardware.Len() >= NAME_SIZE)
	{
		return Result(Status::StaleBinding);
	}

	// EnhancedInputUserSettings.cpp:624-638 identifies a slot by all three values.
	// Keep the default profile implicit so the engine edits the active player.
	FMapPlayerKeyArgs Args;
	Args.MappingName = FName(*Binding.Action, FNAME_Find);
	Args.HardwareDeviceId = FName(*Binding.Hardware, FNAME_Find);
	Args.Slot = static_cast<EPlayerMappableKeySlot>(Binding.Slot);
	Args.bCreateMatchingSlotIfNeeded = false;
	Args.bDeferOnSettingsChangedBroadcast = false;
	const FPlayerKeyMapping* Mapping = Profile->FindKeyMapping(Args);
	if (!Mapping || HardwareName(Args.HardwareDeviceId) != Binding.Hardware || KeyName(Mapping->GetCurrentKey()) != Binding.Key)
	{
		return Result(Status::StaleBinding);
	}

	if (bReset)
	{
		Key = Mapping->GetDefaultKey();
	}
	else
	{
		if (!Key.IsValid() || !Key.IsBindableToActions() || Key == EKeys::AnyKey) return Result(Status::InvalidKey);
		const FKey& Base = Mapping->GetDefaultKey().IsValid() ? Mapping->GetDefaultKey() : Mapping->GetCurrentKey();
		if (Base.IsValid() && (Base.IsGamepadKey() != Key.IsGamepadKey() || Base.IsTouch() != Key.IsTouch() ||
			Base.IsGesture() != Key.IsGesture() || Base.IsAxis1D() != Key.IsAxis1D() ||
			Base.IsAxis2D() != Key.IsAxis2D() || Base.IsAxis3D() != Key.IsAxis3D()))
		{
			return Result(Status::IncompatibleKey);
		}
	}
	if (Mapping->GetCurrentKey() == Key) return Result(Status::NoChange);

	if (!bAllowConflict && Key.IsValid())
	{
		for (const auto& Pair : Profile->GetPlayerMappingRows())
		{
			for (const FPlayerKeyMapping& Other : Pair.Value.Mappings)
			{
				const FName OtherDevice = Other.GetHardwareDeviceId().HardwareDeviceIdentifier;
				if (&Other != Mapping && Other.GetCurrentKey() == Key &&
					(OtherDevice.IsNone() || Args.HardwareDeviceId.IsNone() || OtherDevice == Args.HardwareDeviceId))
				{
					return Result(Status::Conflict, Pair.Key.ToString());
				}
			}
		}
	}

	// The settings delegate requests a control mapping rebuild
	// (EnhancedInputSubsystemInterface.cpp:113-126). Saving is the game's decision.
	FGameplayTagContainer Failure;
	Args.NewKey = Key;
	if (bReset) Settings->UnMapPlayerKey(Args, Failure);
	else Settings->MapPlayerKey(Args, Failure);
	if (!Failure.IsEmpty()) return Result(Status::Rejected, Failure.ToStringSimple());

	// Delegate dispatch may change profiles, destroy the view or replace the
	// entire model array. No reference into Binding or Mapping survives it.
	const auto* Updated = Settings->GetActiveKeyProfile() == Profile ? Profile->FindKeyMapping(Args) : nullptr;
	if (!Updated || Updated->GetCurrentKey() != Key) return Result(Status::Rejected);
	return Result(Status::Applied);
}

FVaCuusRebindResult UVaCuusInputProfile::RebindFromEvent(FName EventName, const TArray<FVaCuusJsKeyValue>& Payload, bool bAllowConflict)
{
	check(IsInGameThread());
	using namespace VaCuusInput;
	using Status = EVaCuusRebindStatus;
	if (EventName != TEXT("rebind") || Payload.Num() != 6) return Result(Status::InvalidRequest);
	const auto Find = [&Payload](const TCHAR* Field, EVaCuusJsValueKind Kind = EVaCuusJsValueKind::String)
	{
		return Payload.FindByPredicate([Field, Kind](const FVaCuusJsKeyValue& Pair)
		{
			return Pair.Key.Equals(Field, ESearchCase::CaseSensitive) && Pair.Value.Kind == Kind;
		});
	};
	const auto* Action = Find(TEXT("action"));
	const auto* Key = Find(TEXT("key"));
	const auto* Hardware = Find(TEXT("hardware"));
	const auto* Slot = Find(TEXT("slot"), EVaCuusJsValueKind::Number);
	const auto* Profile = Find(TEXT("profile"));
	const auto* Previous = Find(TEXT("previous"));
	if (!Action || !Key || !Hardware || !Slot || !Profile || !Previous ||
		!FMath::IsFinite(Slot->Value.Number) || Slot->Value.Number < 0 ||
		Slot->Value.Number >= static_cast<int32>(EPlayerMappableKeySlot::Unspecified) ||
		Slot->Value.Number != FMath::FloorToDouble(Slot->Value.Number) || Key->Value.String.Len() >= NAME_SIZE)
	{
		return Result(Status::InvalidRequest);
	}
	FVaCuusInputBinding Row;
	Row.Action = Action->Value.String;
	Row.Slot = static_cast<int32>(Slot->Value.Number);
	Row.Hardware = Hardware->Value.String;
	Row.ProfileId = Profile->Value.String;
	Row.Key = Previous->Value.String;
	return RebindKey(Row, FKey(FName(*Key->Value.String, FNAME_Find)), bAllowConflict);
}
