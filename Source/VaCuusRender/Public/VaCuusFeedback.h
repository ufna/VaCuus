// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "UObject/Object.h"
#include "VaCuusJsValue.h"

#include "VaCuusFeedback.generated.h"

class APlayerController;
class UForceFeedbackEffect;
class USoundBase;
class UVaCuusView;

/** One game-owned entry. Documents can request a name but cannot choose assets, a player or gain. */
USTRUCT(BlueprintType)
struct VACUUSRENDER_API FVaCuusFeedbackCue
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus|Feedback")
	TObjectPtr<USoundBase> Sound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus|Feedback", meta = (ClampMin = "0", ClampMax = "1"))
	float Volume = 1.f;

	/** A one-shot effect that also works in a pause menu. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus|Feedback")
	TObjectPtr<UForceFeedbackEffect> ForceFeedback = nullptr;

	/** Optional motor pulse when no effect is assigned. Skipped during pause. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus|Feedback", meta = (ClampMin = "0", ClampMax = "1"))
	float PulseStrength = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus|Feedback", meta = (ClampMin = "0", ClampMax = "1"))
	float PulseSeconds = 0.06f;

	/** Independent per cue and per binding, in real seconds. Zero allows every event. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus|Feedback", meta = (ClampMin = "0"))
	float CooldownSeconds = 0.05f;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnVaCuusFeedbackCue, FName);

/**
 * Keep one instance per view in a UPROPERTY. A Blueprint subclass can supply the cue table.
 * All calls run on the game thread. Bind again after rebuilding the widget or changing player.
 */
UCLASS(BlueprintType, Blueprintable)
class VACUUSRENDER_API UVaCuusFeedback : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus|Feedback")
	TMap<FName, FVaCuusFeedbackCue> Cues;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus|Feedback")
	bool bAudioEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus|Feedback")
	bool bHapticsEnabled = true;

	/** Replaces the previous binding. A null player enables audio only. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|Feedback")
	bool BindToView(UVaCuusView* View, APlayerController* LocalPlayer = nullptr);

	UFUNCTION(BlueprintCallable, Category = "VaCuus|Feedback")
	void Unbind();

	/** True when a configured cue passed the cooldown, even if the device is muted. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|Feedback")
	bool PlayCue(FName CueName);

	/** Game-side observation, e.g. for custom sound middleware or diagnostics. */
	FOnVaCuusFeedbackCue OnCue;

private:
	UFUNCTION()
	void HandleCue(FName Name, const TArray<FVaCuusJsKeyValue>& Payload);

	TWeakObjectPtr<UVaCuusView> BoundView;
	TWeakObjectPtr<APlayerController> Player;
	TMap<FName, double> LastPlayed;
	uint64 PulseHandle = 0;
};
