// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "Components/ActorComponent.h"
#include "Scalability.h"

#include "VaCuusGameSettings.generated.h"

class UGameUserSettings;
class USoundClass;
class USoundMix;

UENUM(BlueprintType)
enum class EVaCuusDisplayMode : uint8
{
	Windowed,
	Borderless,
	Fullscreen
};

USTRUCT(BlueprintType)
struct VACUUSRENDER_API FVaCuusGameOptions
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VaCuus|Settings")
	FIntPoint Resolution = FIntPoint::ZeroValue;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VaCuus|Settings")
	EVaCuusDisplayMode Display = EVaCuusDisplayMode::Windowed;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VaCuus|Settings")
	bool bVerticalSync = false;

	/** Zero asks the platform for its default cap. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VaCuus|Settings", meta=(ClampMin="0", ClampMax="1000"))
	float FrameRateLimit = 0;

	/** -1 preserves the current per-group settings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VaCuus|Settings", meta=(ClampMin="-1", ClampMax="4"))
	int32 Quality = -1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VaCuus|Settings", meta=(ClampMin="0", ClampMax="1"))
	float Volume = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VaCuus|Settings")
	bool bReducedMotion = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VaCuus|Settings")
	bool bHighContrast = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VaCuus|Settings")
	bool bHaptics = true;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FVaCuusSettingsChanged);

/** Keep one on a resident actor. Closing an unconfirmed transaction restores its starting values. */
UCLASS(ClassGroup="UserInterface", meta=(BlueprintSpawnableComponent, DisplayName="VaCuus Game Settings"))
class VACUUSRENDER_API UVaCuusGameSettings : public UActorComponent
{
	GENERATED_BODY()

public:
	UVaCuusGameSettings();

	/** Optional mix target. Defaults to the project's default sound class and its children. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VaCuus|Settings")
	TObjectPtr<USoundClass> VolumeClass;

	UPROPERTY(BlueprintAssignable, Category="VaCuus|Settings")
	FVaCuusSettingsChanged OnSettingsChanged;

	/** Call once after registration. Supply null to edit the engine's active game settings. */
	UFUNCTION(BlueprintCallable, Category="VaCuus|Settings")
	bool InitializeSettings(UGameUserSettings* Settings = nullptr, bool bReadSavedPreferences = true);

	UFUNCTION(BlueprintPure, Category="VaCuus|Settings")
	FVaCuusGameOptions ReadSettings() const;

	/** Previews the volume and accessibility preferences. Video changes wait for Apply. */
	UFUNCTION(BlueprintCallable, Category="VaCuus|Settings")
	bool PreviewSettings(const FVaCuusGameOptions& Options);

	/** Apply temporarily. A second Apply is refused until the pending changes are resolved. */
	UFUNCTION(BlueprintCallable, Category="VaCuus|Settings")
	bool ApplySettings(const FVaCuusGameOptions& Options, float ConfirmationSeconds = 15.f);

	UFUNCTION(BlueprintCallable, Category="VaCuus|Settings")
	bool ConfirmSettings(bool bSaveToDisk = true);

	UFUNCTION(BlueprintCallable, Category="VaCuus|Settings")
	bool RevertSettings();

	UFUNCTION(BlueprintPure, Category="VaCuus|Settings")
	bool IsConfirmationPending() const { return Deadline > 0; }

	UFUNCTION(BlueprintPure, Category="VaCuus|Settings")
	float GetConfirmationTimeRemaining() const;

	virtual void OnUnregister() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

private:
	bool Stage(const FVaCuusGameOptions& Options);
	void UpdateVolume(float Gain);
	void FinishTransaction();

	UPROPERTY(Transient)
	TObjectPtr<UGameUserSettings> Target;

	UPROPERTY(Transient)
	TObjectPtr<USoundMix> Mix;

	UPROPERTY(Transient)
	TObjectPtr<USoundClass> BoundClass;

	FVaCuusGameOptions Committed;
	FVaCuusGameOptions Active;
	Scalability::FQualityLevels SavedQuality{false};
	bool bEditing = false;
	bool bDisplayChanged = false;
	bool bRendererChanged = false;
	bool bClosing = false;
	double Deadline = 0;
};
