// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "VaCuusWorldMarkers.generated.h"

class AActor;
class APlayerController;
class USceneComponent;
class UVaCuusView;
struct FSceneViewProjectionData;

UENUM(BlueprintType)
enum class EVaCuusMarkerAnchor : uint8
{
	Actor,
	Component,
	WorldPoint
};

/** Game-thread inputs. An expired target stays hidden until its owner replaces or removes it. */
USTRUCT(BlueprintType)
struct VACUUS_API FVaCuusMarkerTarget
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus")
	FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus")
	FText Label;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus")
	EVaCuusMarkerAnchor Anchor = EVaCuusMarkerAnchor::Actor;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus", meta = (EditCondition = "Anchor == EVaCuusMarkerAnchor::Actor"))
	TObjectPtr<AActor> Actor;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus", meta = (EditCondition = "Anchor == EVaCuusMarkerAnchor::Component"))
	TObjectPtr<USceneComponent> Component;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus", meta = (EditCondition = "Anchor == EVaCuusMarkerAnchor::Component"))
	FName Socket;
	/** Absolute position for World Point. World-space offset for an actor or a component. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus")
	FVector Position = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus")
	bool bEnabled = true;
	/** Hide the owning player's pawn when drawing nameplates. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus")
	bool bHideSelf = true;
	/** Zero disables distance culling. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus", meta = (ClampMin = "0"))
	float MaxDistanceMeters = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus")
	bool bShowOffscreen = false;
	/** Requires Show Offscreen. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus", meta = (EditCondition = "bShowOffscreen"))
	bool bShowBehind = false;
	/** A single collision trace from this player's camera to the anchor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus")
	bool bTestOcclusion = false;
};

USTRUCT(BlueprintType)
struct VACUUS_API FVaCuusMarkerOptions
{
	GENERATED_BODY()

	/** Inset the projected anchor by the marker's half size in screen pixels. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus")
	FVector2D EdgePadding = FVector2D(24., 24.);
	/** Use the entire game viewport as the HUD canvas, including split-screen offsets. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus")
	bool bFullViewport = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus")
	TEnumAsByte<ECollisionChannel> OcclusionChannel = ECC_Visibility;
};

/** Plain model data. The UI never reads actors or components. */
USTRUCT(BlueprintType)
struct VACUUS_API FVaCuusScreenMarker
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "VaCuus")
	FString Id;
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus")
	FString Label;
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus")
	float X = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus")
	float Y = 0.f;
	/** Meters from the camera. */
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus")
	float Distance = 0.f;
	/** Clockwise degrees from screen right. */
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus")
	float Angle = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus")
	bool Visible = false;
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus")
	bool Offscreen = false;
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus")
	bool Behind = false;
};

USTRUCT(BlueprintType)
struct VACUUS_API FVaCuusMarkerFrame
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "VaCuus")
	int32 Width = 0;
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus")
	int32 Height = 0;
	UPROPERTY(BlueprintReadOnly, Category = "VaCuus")
	TArray<FVaCuusScreenMarker> Markers;
};

UCLASS()
class VACUUS_API UVaCuusWorldMarkers : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** One screen-space row per target, in source order. Supply the actual local player. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|Markers")
	static bool ProjectWorldMarkers(APlayerController* Player, const TArray<FVaCuusMarkerTarget>& Targets,
		const FVaCuusMarkerOptions& Options, FVaCuusMarkerFrame& Frame);

	/** Bind on first use and push a new frame. A lost viewport clears the previous frame. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|Markers")
	static bool UpdateWorldMarkers(UVaCuusView* View, APlayerController* Player, const TArray<FVaCuusMarkerTarget>& Targets,
		const FVaCuusMarkerOptions& Options, const FString& ModelName = TEXT("markers"));

	/** Alternate camera or render target. Actor and occlusion queries require a player in that world. */
	static bool ProjectWithCamera(const FSceneViewProjectionData& Camera, const FIntRect& Viewport, APlayerController* Player,
		TConstArrayView<FVaCuusMarkerTarget> Targets, const FVaCuusMarkerOptions& Options, FVaCuusMarkerFrame& Frame);
};
