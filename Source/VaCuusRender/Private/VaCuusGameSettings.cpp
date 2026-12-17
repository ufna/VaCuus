// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusGameSettings.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Sound/AudioSettings.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(VaCuusGameSettings)

namespace VaCuusSettings
{
// The display, vsync and frame-rate cap belong to the process. A second menu
// must not capture the first menu's unconfirmed values as its rollback target.
static TWeakObjectPtr<UVaCuusGameSettings> Editing;
static constexpr const TCHAR* Section = TEXT("VaCuus.GameSettings");

static void ReadEngine(UGameUserSettings& From, FVaCuusGameOptions& Out)
{
	Out.bVerticalSync = From.IsVSyncEnabled();
	Out.FrameRateLimit = From.GetFrameRateLimit();
	Out.Quality = From.GetOverallScalabilityLevel();
	Out.Resolution = From.GetScreenResolution();
	switch (From.GetFullscreenMode())
	{
	case EWindowMode::Fullscreen: Out.Display = EVaCuusDisplayMode::Fullscreen; break;
	case EWindowMode::WindowedFullscreen: Out.Display = EVaCuusDisplayMode::Borderless; break;
	default: Out.Display = EVaCuusDisplayMode::Windowed; break;
	}
}

static void SetDisplay(UGameUserSettings& Settings, const FVaCuusGameOptions& Value)
{
	Settings.SetScreenResolution(Value.Resolution);
	Settings.SetFullscreenMode(Value.Display == EVaCuusDisplayMode::Windowed ? EWindowMode::Windowed :
		Value.Display == EVaCuusDisplayMode::Fullscreen ? EWindowMode::Fullscreen : EWindowMode::WindowedFullscreen);
	Settings.ApplyResolutionSettings(false);
}
}

UVaCuusGameSettings::UVaCuusGameSettings()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.bTickEvenWhenPaused = true;
}

bool UVaCuusGameSettings::InitializeSettings(UGameUserSettings* Settings, bool bReadSavedPreferences)
{
	check(IsInGameThread());
	if (!IsRegistered() || Target || bClosing || GetNetMode() == NM_DedicatedServer) return false;
	Target = Settings ? Settings : (GEngine ? GEngine->GetGameUserSettings() : nullptr);
	if (!IsValid(Target))
	{
		Target = nullptr;
		return false;
	}
	Committed = FVaCuusGameOptions{};
	VaCuusSettings::ReadEngine(*Target, Committed);
	if (bReadSavedPreferences && GConfig)
	{
		using namespace VaCuusSettings;
		GConfig->GetBool(Section, TEXT("Haptics"), Committed.bHaptics, GGameUserSettingsIni);
		GConfig->GetBool(Section, TEXT("ReducedMotion"), Committed.bReducedMotion, GGameUserSettingsIni);
		GConfig->GetBool(Section, TEXT("HighContrast"), Committed.bHighContrast, GGameUserSettingsIni);
		float Volume;
		if (GConfig->GetFloat(Section, TEXT("Volume"), Volume, GGameUserSettingsIni) && FMath::IsFinite(Volume))
			Committed.Volume = FMath::Clamp(Volume, 0.f, 1.f);
	}
	Active = Committed;
	BoundClass = VolumeClass ? VolumeClass.Get() : GetDefault<UAudioSettings>()->GetDefaultSoundClass();
	UpdateVolume(Active.Volume);
	return true;
}

FVaCuusGameOptions UVaCuusGameSettings::ReadSettings() const
{
	check(IsInGameThread());
	FVaCuusGameOptions Result = Active;
	if (Target && !bEditing) VaCuusSettings::ReadEngine(*Target, Result);
	return Result;
}

void UVaCuusGameSettings::UpdateVolume(float Gain)
{
	// FApp's volume multiplier is replaced on focus changes
	// (LinuxPlatformApplicationMisc.cpp:842). A private mix composes with ducking.
	if (!BoundClass || !GetWorld() || !GetWorld()->AllowAudioPlayback()) return;
	if (!Mix)
	{
		if (Gain == 1.f) return;
		Mix = NewObject<USoundMix>(this, NAME_None, RF_Transient);
		Mix->Duration = -1.f;
		UGameplayStatics::PushSoundMixModifier(this, Mix);
	}
	UGameplayStatics::SetSoundMixClassOverride(this, Mix, BoundClass, Gain, 1.f, .05f, true);
}

bool UVaCuusGameSettings::Stage(const FVaCuusGameOptions& Options)
{
	check(IsInGameThread());
	if (bClosing || !IsValid(Target) || IsConfirmationPending() ||
		(VaCuusSettings::Editing.IsValid() && VaCuusSettings::Editing.Get() != this) ||
		!FMath::IsFinite(Options.Volume) || Options.Volume < 0.f || Options.Volume > 1.f ||
		!FMath::IsFinite(Options.FrameRateLimit) || Options.FrameRateLimit < 0 || Options.FrameRateLimit > 1000 ||
		Options.Display > EVaCuusDisplayMode::Fullscreen || Options.Quality < -1 || Options.Quality > 4)
	{
		return false;
	}
	if (!bEditing) VaCuusSettings::ReadEngine(*Target, Committed);
	const FIntPoint Size = Options.Resolution;
	const bool bChangeDisplay = Size != Committed.Resolution || Options.Display != Committed.Display;
	if (bChangeDisplay && (FPlatformProperties::HasFixedResolution() ||
		Size.X < 320 || Size.Y < 180 || Size.X > 16384 || Size.Y > 16384 ||
		Committed.Resolution.X <= 0 || Committed.Resolution.Y <= 0)) return false;
	if (!bEditing)
	{
		VaCuusSettings::Editing = this;
		SavedQuality = Target->ScalabilityQuality;
		bEditing = true;
	}
	Active = Options;
	UpdateVolume(Options.Volume);
	return true;
}

bool UVaCuusGameSettings::PreviewSettings(const FVaCuusGameOptions& Options)
{
	if (!Stage(Options)) return false;
	OnSettingsChanged.Broadcast();
	return true;
}

bool UVaCuusGameSettings::ApplySettings(const FVaCuusGameOptions& Options, float ConfirmationSeconds)
{
	if (!FMath::IsFinite(ConfirmationSeconds) || ConfirmationSeconds <= 0 || !Stage(Options)) return false;
	bDisplayChanged = Active.Resolution != Committed.Resolution || Active.Display != Committed.Display;
	bRendererChanged = bDisplayChanged || Active.bVerticalSync != Committed.bVerticalSync ||
		Active.FrameRateLimit != Committed.FrameRateLimit || (Active.Quality != -1 && Active.Quality != Committed.Quality);

	// UGameUserSettings::ApplySettings also saves immediately (GameUserSettings.cpp:597-608).
	// Keep resolution and renderer changes provisional until the menu confirms.
	if (bDisplayChanged) VaCuusSettings::SetDisplay(*Target, Active);
	if (bRendererChanged)
	{
		Target->SetVSyncEnabled(Active.bVerticalSync);
		Target->SetFrameRateLimit(Active.FrameRateLimit);
		if (Active.Quality != -1 && Active.Quality != Committed.Quality) Target->SetOverallScalabilityLevel(Active.Quality);
		Target->ApplyNonResolutionSettings();
	}
	VaCuusSettings::ReadEngine(*Target, Active);
	Deadline = FPlatformTime::Seconds() + FMath::Clamp(ConfirmationSeconds, .1f, 120.f);
	SetComponentTickEnabled(true);
	OnSettingsChanged.Broadcast();
	return true;
}

float UVaCuusGameSettings::GetConfirmationTimeRemaining() const
{
	return float(FMath::Max(0., Deadline - FPlatformTime::Seconds()));
}

void UVaCuusGameSettings::FinishTransaction()
{
	Deadline = 0;
	bEditing = bDisplayChanged = bRendererChanged = false;
	if (VaCuusSettings::Editing.Get() == this) VaCuusSettings::Editing.Reset();
	SetComponentTickEnabled(false);
	if (!bClosing) OnSettingsChanged.Broadcast();
}

bool UVaCuusGameSettings::ConfirmSettings(bool bSaveToDisk)
{
	check(IsInGameThread());
	if (!IsConfirmationPending() || !Target) return false;
	if (GetConfirmationTimeRemaining() <= 0)
	{
		RevertSettings();
		return false;
	}
	if (bDisplayChanged) Target->ConfirmVideoMode();
	Committed = Active;
	if (bSaveToDisk)
	{
		using namespace VaCuusSettings;
		Target->SaveSettings();
		if (GConfig)
		{
			GConfig->SetFloat(Section, TEXT("Volume"), Active.Volume, GGameUserSettingsIni);
			GConfig->SetBool(Section, TEXT("Haptics"), Active.bHaptics, GGameUserSettingsIni);
			GConfig->SetBool(Section, TEXT("HighContrast"), Active.bHighContrast, GGameUserSettingsIni);
			GConfig->SetBool(Section, TEXT("ReducedMotion"), Active.bReducedMotion, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}
	FinishTransaction();
	return true;
}

bool UVaCuusGameSettings::RevertSettings()
{
	check(IsInGameThread());
	if (!bEditing) return false;
	if (IsValid(Target) && bRendererChanged && GEngine)
	{
		if (bDisplayChanged) VaCuusSettings::SetDisplay(*Target, Committed);
		Target->SetVSyncEnabled(Committed.bVerticalSync);
		Target->SetFrameRateLimit(Committed.FrameRateLimit);
		Target->ScalabilityQuality = SavedQuality;
		Target->ApplyNonResolutionSettings();
	}
	Active = Committed;
	UpdateVolume(Active.Volume);
	FinishTransaction();
	return true;
}

void UVaCuusGameSettings::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (IsConfirmationPending() && GetConfirmationTimeRemaining() <= 0) RevertSettings();
}

void UVaCuusGameSettings::OnUnregister()
{
	bClosing = true;
	RevertSettings();
	if (Mix)
	{
		UGameplayStatics::ClearSoundMixClassOverride(this, Mix, BoundClass, 0.f);
		UGameplayStatics::PopSoundMixModifier(this, Mix);
	}
	Mix = nullptr;
	BoundClass = nullptr;
	Target = nullptr;
	Super::OnUnregister();
	bClosing = false;
}
