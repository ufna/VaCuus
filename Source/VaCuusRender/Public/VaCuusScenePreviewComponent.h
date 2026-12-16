// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.

#pragma once

#include "Components/SceneComponent.h"
#include "VaCuusJsValue.h"

#include "VaCuusScenePreviewComponent.generated.h"

class UFXSystemComponent;
class USceneCaptureComponent2D;
class UStaticMesh;
class UStaticMeshComponent;
class UTextureRenderTarget2D;
class UVaCuusView;

/**
 * Render one inventory item and/or several local-space particle effects into an
 * <img src="unreal://key">. A preview owns the mesh, the camera and its texture.
 * The game owns each emitter and its simulation. Use unit scale on the preview.
 */
UCLASS(Blueprintable, ClassGroup = "UserInterface", meta = (BlueprintSpawnableComponent, DisplayName = "VaCuus Scene Preview"))
class VACUUSRENDER_API UVaCuusScenePreviewComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UVaCuusScenePreviewComponent();

	/** Optional startup key. Leave empty to call StartPreview yourself. Keys are process-wide. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VaCuus|Preview")
	FString TextureKey;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VaCuus|Preview")
	FIntPoint Resolution = FIntPoint(512, 512);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VaCuus|Preview")
	TObjectPtr<UStaticMesh> Item;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VaCuus|Preview")
	FRotator ItemRotation = FRotator::ZeroRotator;

	/** Degrees per second. Zero lets an idle item keep its last capture. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus|Preview")
	float DegreesPerSecond = 0.f;

	/** Maximum capture rate, including manual rotation. Zero allows every game tick. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VaCuus|Preview", meta = (ClampMin = "0", ClampMax = "240"))
	int32 MaxFramesPerSecond = 30;

	/** Start once on a registered component. Stop before changing key or resolution. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|Preview")
	bool StartPreview(const FString& Key, FIntPoint Size);

	/** Releases the capture resources, unbinds effects and gives up the key if we still own it. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|Preview")
	void StopPreview();

	/** Null removes the item and leaves an effects-only overlay. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|Preview")
	void SetPreviewMesh(UStaticMesh* Mesh);

	UFUNCTION(BlueprintCallable, Category = "VaCuus|Preview")
	void SetPreviewRotation(FRotator Rotation);

	UFUNCTION(BlueprintCallable, Category = "VaCuus|Preview")
	void RotatePreview(float DeltaYaw, float DeltaPitch = 0.f);

	/** Queue a fresh capture, e.g. after changing a material or light. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|Preview")
	void RefreshPreview();

	/**
	 * Track the image rectangle or pass -1 for a full-view image. Null unbinds.
	 * An optional JS event name accepts numeric yaw, pitch (deltas) and spin (degrees per second).
	 */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|Preview")
	void BindPreviewImage(UVaCuusView* View, int32 ImageMeasureId = -1, FName ControlEvent = NAME_None);

	/**
	 * Effect must be a movable, registered direct child, e.g. a Niagara component.
	 * Pass -1 for a point in the image itself. With BindPreviewImage, any other
	 * value selects a vacuus-measure target inside that view. Anchor is in 0..1.
	 */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|Preview")
	bool BindPreviewEffect(UFXSystemComponent* Effect, int32 TargetMeasureId = -1, FVector2D Anchor = FVector2D(0.5, 0.5));

	UFUNCTION(BlueprintCallable, Category = "VaCuus|Preview")
	void UnbindPreviewEffect(UFXSystemComponent* Effect);

	UFUNCTION(BlueprintPure, Category = "VaCuus|Preview")
	UTextureRenderTarget2D* GetPreviewTexture() const { return Target; }

	UFUNCTION(BlueprintPure, Category = "VaCuus|Preview")
	UStaticMeshComponent* GetPreviewMeshComponent() const { return ItemComponent; }

	/** Counts scene capture requests. A headless game can exercise layout without rendering. */
	UFUNCTION(BlueprintPure, Category = "VaCuus|Preview")
	int64 GetCaptureCount() const { return CaptureCount; }

	virtual void BeginPlay() override;
	virtual void OnUnregister() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

private:
	UFUNCTION()
	void HandlePreviewControl(FName Name, const TArray<FVaCuusJsKeyValue>& Payload);

	FName EventName;
	struct FEffect
	{
		TWeakObjectPtr<UFXSystemComponent> Component;
		int32 MeasureId = INDEX_NONE;
		FVector2D Anchor = FVector2D::ZeroVector;
		FVector OriginalLocation = FVector::ZeroVector;
		bool bOriginalCaptureOnly = false;
		bool bShown = false;
	};

	void UpdateItemTransform();
	void ReleaseEffect(FEffect& Binding);
	bool UpdateEffects();

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> Target;

	UPROPERTY(Transient)
	TObjectPtr<USceneCaptureComponent2D> Camera;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> ItemComponent;

	TArray<FEffect> Effects;
	TWeakObjectPtr<UVaCuusView> ImageView;
	int32 ImageId = INDEX_NONE;
	bool bImageBound = false;
	bool bNeedsCapture = false;
	FVector2D PlaneSize = FVector2D::ZeroVector;
	double Elapsed = 0.0;
	int64 CaptureCount = 0;
};
