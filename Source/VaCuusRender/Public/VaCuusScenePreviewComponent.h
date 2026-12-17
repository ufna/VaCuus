// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "Components/SceneComponent.h"
#include "VaCuusJsValue.h"

#include "VaCuusScenePreviewComponent.generated.h"

class UAnimSequence;
class UFXSystemComponent;
class USkeletalMesh;
class USkeletalMeshComponent;
class USceneCaptureComponent2D;
class UStaticMesh;
class UStaticMeshComponent;
class UTextureRenderTarget2D;
class UVaCuusView;

/**
 * Render a character, an inventory item or a layer of local-space effects into an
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

	/** Initial character. Takes precedence over Item on startup. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VaCuus|Character")
	TObjectPtr<USkeletalMesh> CharacterMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VaCuus|Character")
	TObjectPtr<UAnimSequence> CharacterAnimation;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VaCuus|Character")
	bool bLoopAnimation = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VaCuus|Character", meta = (ClampMin = "0.01", ClampMax = "8"))
	float AnimationRate = 1.f;

	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|Preview")
	float CameraZoom = 1.f;

	UPROPERTY(BlueprintReadOnly, Category = "VaCuus|Preview")
	FVector2D CameraOffset = FVector2D::ZeroVector;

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
	virtual void StopPreview();

	/** Null removes the item and leaves an effects-only overlay. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|Preview")
	void SetPreviewMesh(UStaticMesh* Mesh);

	UFUNCTION(BlueprintCallable, Category = "VaCuus|Preview")
	void SetPreviewRotation(FRotator Rotation);

	UFUNCTION(BlueprintCallable, Category = "VaCuus|Preview")
	void RotatePreview(float DeltaYaw, float DeltaPitch = 0.f);

	/** Zoom 0.25..4. Offset on the capture plane in Unreal units, positive right and up. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|Preview")
	void SetPreviewCamera(float Zoom, FVector2D Offset);

	/** Replace the subject and clear its equipment. A null sequence shows the reference pose. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|Character")
	bool SetPreviewCharacter(USkeletalMesh* Mesh, UAnimSequence* Sequence = nullptr, bool bLoop = true, float Rate = 1.f);

	/** Play a matching, non-additive sequence, or return to the reference pose with null. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|Character")
	bool PlayPreviewAnimation(UAnimSequence* Sequence, bool bLoop = true, float Rate = 1.f);

	UFUNCTION(BlueprintCallable, Category = "VaCuus|Character")
	void SetPreviewAnimationPaused(bool bPaused);

	UFUNCTION(BlueprintCallable, Category = "VaCuus|Character")
	void SeekPreviewAnimation(float Seconds);

	UFUNCTION(BlueprintPure, Category = "VaCuus|Character")
	float GetPreviewAnimationTime() const { return AnimationTime; }

	UFUNCTION(BlueprintPure, Category = "VaCuus|Character")
	bool IsPreviewAnimationPlaying() const { return CharacterComponent && CharacterAnimation && !bAnimationPaused; }

	UFUNCTION(BlueprintPure, Category = "VaCuus|Character")
	USkeletalMeshComponent* GetPreviewCharacterComponent() const { return CharacterComponent; }

	/**
	 * Put a static mesh on a socket, bone or the subject root (None).
	 * The offset is relative to that attachment point. A null mesh clears this slot.
	 */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|Character")
	bool SetPreviewEquipment(FName Slot, UStaticMesh* Mesh, FName Socket, const FTransform& Offset);

	UFUNCTION(BlueprintPure, Category = "VaCuus|Character")
	UStaticMeshComponent* GetPreviewEquipment(FName Slot) const;

	UFUNCTION(BlueprintCallable, Category = "VaCuus|Character")
	void ClearPreviewEquipment();

	/** Queue a fresh capture, e.g. after changing a material or light. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|Preview")
	void RefreshPreview();

	/**
	 * Track the image rectangle or pass -1 for a full-view image. Null unbinds.
	 * An optional JS event accepts yaw and pitch deltas, spin speed, zoom, panX and panY.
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

protected:
	virtual bool HasPreviewSubjects() const { return Item || CharacterMesh || !Equipment.IsEmpty(); }

	/** Runs at capture cadence after the visibility check. Return true after changing an articulated subject. */
	virtual bool AdvancePreviewPose(float Seconds) { return false; }

private:
	friend class UVaCuusPartyPreviewComponent;
	// Party members have independent subjects but borrow the group's show-only camera.
	TWeakObjectPtr<UVaCuusScenePreviewComponent> SharedOwner;
	bool bSharedCamera = false;
	void CreateItemComponent();
	bool IsWaitingForMeshes() const;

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
	void ReleaseCharacter();
	void SampleAnimation(float Seconds);
	void ReleaseEffect(FEffect& Binding);
	bool UpdateEffects();

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> Target;

	UPROPERTY(Transient)
	TObjectPtr<USceneCaptureComponent2D> Camera;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> ItemComponent;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> CharacterComponent;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UStaticMeshComponent>> Equipment;

	float AnimationTime = 0.f;
	bool bAnimationPaused = false;
	bool bAnimationNeedsSetup = false;

	TArray<FEffect> Effects;
	TWeakObjectPtr<UVaCuusView> ImageView;
	int32 ImageId = INDEX_NONE;
	bool bImageBound = false;
	bool bNeedsCapture = false;
	FVector2D PlaneSize = FVector2D::ZeroVector;
	double Elapsed = 0.0;
	int64 CaptureCount = 0;
};
