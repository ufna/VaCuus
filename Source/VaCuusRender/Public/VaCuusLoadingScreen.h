// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "VaCuusLoadingScreen.generated.h"

class SWidget;
class UGameViewportClient;
class UVaCuusView;
class UVaCuusWidget;
struct FStreamableHandle;

USTRUCT(BlueprintType)
struct VACUUSRENDER_API FVaCuusLoadingOptions
{
	GENERATED_BODY()

	/** Empty selects the built-in progress bar. Custom documents bind to data-model="loading". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus|Loading")
	FString DocumentPath;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus|Loading")
	FText Label;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus|Loading", meta = (ClampMin = "0"))
	float FadeInSeconds = 0.15f;

	/** Minimum time before the exit transition, including the entrance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus|Loading", meta = (ClampMin = "0"))
	float MinimumSeconds = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus|Loading", meta = (ClampMin = "0"))
	float FadeOutSeconds = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus|Loading")
	int32 ZOrder = 10000;
};

/** The loading document's read-only data model. */
USTRUCT(BlueprintType)
struct VACUUSRENDER_API FVaCuusLoadingState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|Loading")
	FText Label;

	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|Loading")
	float Progress = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|Loading")
	int32 Percent = 0;

	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|Loading")
	float Opacity = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|Loading")
	bool bFinished = false;
};

/** One non-interactive async overlay per game instance. All entry points run on the game thread. */
UCLASS(BlueprintType)
class VACUUSRENDER_API UVaCuusLoadingScreen : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/** Follow an existing request without replacing its delegates, releasing it or cancelling it. */
	bool ShowForHandle(const TSharedPtr<FStreamableHandle>& Handle, const FVaCuusLoadingOptions& Options = {});

	/** Start manual progress. Returns false if already visible or there is no viewport or view. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|Loading")
	bool ShowLoadingScreen(const FVaCuusLoadingOptions& Options);

	/** Normalized fraction. Ignored for automatic requests and during the exit transition. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|Loading")
	void SetLoadingProgress(float Fraction);

	/** Complete a manual request. Reaching 1.0 alone does not dismiss the screen. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|Loading")
	void FinishLoading();

	/** Remove the async overlay immediately, for example on cancellation. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|Loading")
	void HideLoadingScreen();

	UFUNCTION(BlueprintPure, Category = "VaCuus|Loading")
	UVaCuusView* GetLoadingView() const;

	UFUNCTION(BlueprintPure, Category = "VaCuus|Loading")
	FVaCuusLoadingState GetLoadingState() const;

	/** Before blocking travel, offer a one-shot Slate screen to Unreal's MoviePlayer. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|Loading")
	bool PrepareMapLoadingScreen(const FText& Label);

	virtual void Deinitialize() override;

private:
	friend class FVaCuusLoadingScreenTest;

	bool TickLoading(float DeltaSeconds);
	void SampleProgress(float Fraction);
	void SampleRequest();
	void PublishState();
	void OnDocumentLoaded(UVaCuusView* View, bool bSuccess);

	UPROPERTY(Transient)
	TObjectPtr<UVaCuusWidget> Widget;

	UPROPERTY(Transient)
	FVaCuusLoadingState State;

	FVaCuusLoadingOptions Settings;
	TWeakObjectPtr<UGameViewportClient> Viewport;
	TSharedPtr<SWidget> Overlay;
	TSharedPtr<FStreamableHandle> Request;
	FTSTicker::FDelegateHandle Ticker;
	float Elapsed = 0.f;
	float ExitElapsed = 0.f;
};
