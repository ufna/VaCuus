// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusScenePreviewComponent.h"

#include "VaCuusDefines.h"
#include "VaCuusTextureRegistry.h"
#include "VaCuusView.h"

#include "Animation/AnimSequence.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/App.h"

#if __has_include("FXSystemComponent.h")
#include "FXSystemComponent.h"
#else
#include "Particles/ParticleSystemComponent.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(VaCuusScenePreviewComponent)

UVaCuusScenePreviewComponent::UVaCuusScenePreviewComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void UVaCuusScenePreviewComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!Target && !TextureKey.IsEmpty() && GetNetMode() != NM_DedicatedServer && !StartPreview(TextureKey, Resolution))
	{
		UE_LOG(LogVaCuus, Warning, TEXT("Cannot start preview '%s'. Check the key, resolution and component registration."), *TextureKey);
	}
}

void UVaCuusScenePreviewComponent::OnUnregister()
{
	StopPreview();
	Super::OnUnregister();
}

bool UVaCuusScenePreviewComponent::StartPreview(const FString& Key, FIntPoint Size)
{
	check(IsInGameThread());
	if (!IsRegistered() || !GetOwner() || !GetWorld() || !GetWorld()->IsGameWorld() ||
		GetNetMode() == NM_DedicatedServer || Camera || Target || Key.TrimStartAndEnd().IsEmpty() ||
		Size.X < 1 || Size.Y < 1 || Size.X > 4096 || Size.Y > 4096)
	{
		return false;
	}
	const auto Snapshot = FVaCuusTextureRegistry::GetSnapshot_GameThread();
	if (Snapshot && Snapshot->KeyToBinding.Contains(Key))
	{
		return false;
	}

	Target = NewObject<UTextureRenderTarget2D>(this, NAME_None, RF_Transient);
	Target->ClearColor = FLinearColor::Black; // Inverse opacity. A=1 leaves the image clear.
	Target->InitCustomFormat(Size.X, Size.Y, PF_FloatRGBA, true);
	Target->UpdateResourceImmediate();
	if (!FVaCuusTextureRegistry::RegisterTexture(Key, Target, false, EVaCuusTextureEncoding::EncodeFromLinear,
			EVaCuusTextureAlpha::SceneCapture))
	{
		Target = nullptr;
		return false;
	}

	TextureKey = Key;
	Resolution = Size;
	CaptureCount = 0;
	Elapsed = 0.0;
	// SceneCaptureRendering.cpp:623-635 uses horizontal FOV. Keep 200 units on
	// the shorter side at depth zero so one emitter scale works in both orientations.
	PlaneSize = FVector2D(Size.X, Size.Y) * (200.0 / FMath::Min(Size.X, Size.Y));
	Camera = NewObject<USceneCaptureComponent2D>(GetOwner(), NAME_None, RF_Transient);
	Camera->SetupAttachment(this);
	SetPreviewCamera(CameraZoom, CameraOffset);
	Camera->CaptureSource = SCS_SceneColorHDR;
	Camera->TextureTarget = Target;
	Camera->bCaptureEveryFrame = false;
	Camera->bCaptureOnMovement = false;
	Camera->bConsiderUnrenderedOpaquePixelAsFullyTranslucent = true;
	Camera->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	// OnRegister resets raw ShowFlags from the archetype, including sky and
	// clouds (SceneCaptureComponent.cpp:290-293,436-452). Persist our overrides.
	TArray<FEngineShowFlagsSetting> Flags;
	for (const TCHAR* Name : {TEXT("Atmosphere"), TEXT("Cloud"), TEXT("Fog"), TEXT("VolumetricFog"),
			 TEXT("MotionBlur"), TEXT("TemporalAA")})
	{
		auto& Setting = Flags.AddDefaulted_GetRef();
		Setting.ShowFlagName = Name;
		Setting.Enabled = false;
	}
	Camera->SetShowFlagSettings(Flags);
	Camera->RegisterComponent();

	CreateItemComponent();
	if (CharacterMesh)
	{
		if (!SetPreviewCharacter(CharacterMesh, CharacterAnimation, bLoopAnimation, AnimationRate))
		{
			StopPreview();
			return false;
		}
	}
	else
	{
		SetPreviewMesh(Item);
	}
	SetComponentTickEnabled(true);
	return true;
}

void UVaCuusScenePreviewComponent::CreateItemComponent()
{
	ItemComponent = NewObject<UStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
	ItemComponent->SetupAttachment(this);
	ItemComponent->SetMobility(EComponentMobility::Movable);
	ItemComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ItemComponent->SetGenerateOverlapEvents(false);
	ItemComponent->SetCanEverAffectNavigation(false);
	ItemComponent->SetCastShadow(false);
	ItemComponent->SetAffectDistanceFieldLighting(false);
	ItemComponent->SetAffectDynamicIndirectLighting(false);
	ItemComponent->SetVisibleInRayTracing(false);
	ItemComponent->SetVisibleInSceneCaptureOnly(true);
	ItemComponent->RegisterComponent();
	Camera->ShowOnlyComponent(ItemComponent);
}

void UVaCuusScenePreviewComponent::StopPreview()
{
	check(IsInGameThread());
	SetComponentTickEnabled(false);
	for (FEffect& Binding : Effects)
	{
		ReleaseEffect(Binding);
	}
	Effects.Reset();
	BindPreviewImage(nullptr);
	ClearPreviewEquipment();
	ReleaseCharacter();
	if (bSharedCamera)
	{
		if (IsValid(Camera) && IsValid(ItemComponent)) Camera->RemoveShowOnlyComponent(ItemComponent);
		if (auto* Parent = SharedOwner.Get()) Parent->RefreshPreview();
		SharedOwner.Reset();
		bSharedCamera = false;
	}
	else if (IsValid(Camera))
	{
		Camera->TextureTarget = nullptr;
		Camera->DestroyComponent();
	}
	Camera = nullptr;
	if (IsValid(ItemComponent))
	{
		ItemComponent->DestroyComponent();
	}
	ItemComponent = nullptr;
	if (Target && FVaCuusTextureRegistry::IsRegisteredTexture(TextureKey, Target))
	{
		FVaCuusTextureRegistry::UnregisterTexture(TextureKey);
	}
	Target = nullptr;
}

void UVaCuusScenePreviewComponent::SetPreviewMesh(UStaticMesh* Mesh)
{
	check(IsInGameThread());
	ClearPreviewEquipment();
	ReleaseCharacter();
	CharacterMesh = nullptr;
	CharacterAnimation = nullptr;
	Item = Mesh;
	if (ItemComponent)
	{
		ItemComponent->SetStaticMesh(Mesh);
		UpdateItemTransform();
	}
	RefreshPreview();
}

void UVaCuusScenePreviewComponent::UpdateItemTransform()
{
	if (CharacterMesh && CharacterComponent && !CharacterMesh->IsCompiling())
	{
		const FBoxSphereBounds Extent = CharacterMesh->GetBounds();
		const double Scale = 86.0 / FMath::Max(.01, Extent.BoxExtent.GetMax());
		const FQuat Orientation = ItemRotation.Quaternion();
		CharacterComponent->SetRelativeTransform(FTransform(Orientation,
			-Orientation.RotateVector(Extent.Origin * Scale), FVector(Scale)));
	}
	else if (!Item && ItemComponent)
	{
		ItemComponent->SetRelativeTransform(FTransform(ItemRotation));
	}
	else if (Item && ItemComponent && !Item->IsCompiling())
	{
		// Rotate around the bounding sphere center even on assets with an offset pivot.
		const FBoxSphereBounds MeshBounds = Item->GetBounds();
		const double Scale = 82.0 / FMath::Max(0.01, double(MeshBounds.SphereRadius));
		const FQuat Orientation = ItemRotation.Quaternion();
		ItemComponent->SetRelativeTransform(FTransform(Orientation,
			-Orientation.RotateVector(MeshBounds.Origin * Scale), FVector(Scale)));
	}
}

void UVaCuusScenePreviewComponent::SetPreviewRotation(FRotator Rotation)
{
	check(IsInGameThread());
	if (!Rotation.ContainsNaN())
	{
		ItemRotation = Rotation.GetNormalized();
		UpdateItemTransform();
		RefreshPreview();
	}
}

void UVaCuusScenePreviewComponent::RotatePreview(float DeltaYaw, float DeltaPitch)
{
	if (FMath::IsFinite(DeltaYaw) && FMath::IsFinite(DeltaPitch))
	{
		SetPreviewRotation(ItemRotation + FRotator(DeltaPitch, DeltaYaw, 0));
	}
}

void UVaCuusScenePreviewComponent::RefreshPreview()
{
	check(IsInGameThread());
	bNeedsCapture = true;
	if (auto* Parent = SharedOwner.Get()) Parent->RefreshPreview();
}

void UVaCuusScenePreviewComponent::HandlePreviewControl(FName Name, const TArray<FVaCuusJsKeyValue>& Payload)
{
	if (Name != EventName || !Target)
	{
		return;
	}
	float Yaw = 0.f;
	float Pitch = 0.f;
	float Zoom = CameraZoom;
	FVector2D Offset = CameraOffset;
	for (const FVaCuusJsKeyValue& Field : Payload)
	{
		if (Field.Value.Kind != EVaCuusJsValueKind::Number || !FMath::IsFinite(Field.Value.Number))
		{
			continue;
		}
		const float Degrees = float(FMath::Clamp(Field.Value.Number, -360.0, 360.0));
		if (Field.Key == TEXT("yaw")) Yaw = Degrees;
		else if (Field.Key == TEXT("pitch")) Pitch = Degrees;
		else if (Field.Key == TEXT("spin")) DegreesPerSecond = Degrees;
		else if (Field.Key == TEXT("zoom")) Zoom = Degrees;
		else if (Field.Key == TEXT("panX")) Offset.X = Degrees;
		else if (Field.Key == TEXT("panY")) Offset.Y = Degrees;
	}
	SetPreviewCamera(Zoom, Offset);
	RotatePreview(Yaw, Pitch);
}

void UVaCuusScenePreviewComponent::BindPreviewImage(UVaCuusView* View, int32 ImageMeasureId, FName ControlEvent)
{
	check(IsInGameThread());
	if (UVaCuusView* Previous = ImageView.Get())
	{
		Previous->OnJsEvent.RemoveDynamic(this, &UVaCuusScenePreviewComponent::HandlePreviewControl);
	}
	EventName = ControlEvent;
	if (View && !EventName.IsNone())
	{
		View->OnJsEvent.AddDynamic(this, &UVaCuusScenePreviewComponent::HandlePreviewControl);
	}
	ImageView = View;
	ImageId = ImageMeasureId;
	bImageBound = View != nullptr;
	RefreshPreview();
}

bool UVaCuusScenePreviewComponent::BindPreviewEffect(UFXSystemComponent* Effect, int32 TargetMeasureId, FVector2D Anchor)
{
	check(IsInGameThread());
	if (bSharedCamera || !Camera || !IsValid(Effect) || !Effect->IsRegistered() || Effect->GetAttachParent() != this ||
		Effect->GetMobility() != EComponentMobility::Movable || Effect->IsUsingAbsoluteLocation() ||
		Effect->bHiddenInSceneCapture || Anchor.ContainsNaN() ||
		Anchor.X < 0 || Anchor.Y < 0 || Anchor.X > 1 || Anchor.Y > 1)
	{
		return false;
	}
	FEffect* Binding = Effects.FindByPredicate([Effect](const FEffect& Entry) { return Entry.Component.Get() == Effect; });
	if (!Binding)
	{
		Binding = &Effects.AddDefaulted_GetRef();
		Binding->Component = Effect;
		Binding->OriginalLocation = Effect->GetRelativeLocation();
		Binding->bOriginalCaptureOnly = Effect->bVisibleInSceneCaptureOnly;
		Effect->SetVisibleInSceneCaptureOnly(true);
	}
	Binding->MeasureId = TargetMeasureId;
	Binding->Anchor = Anchor;
	RefreshPreview();
	return true;
}

void UVaCuusScenePreviewComponent::ReleaseEffect(FEffect& Binding)
{
	if (UFXSystemComponent* Effect = Binding.Component.Get())
	{
		if (IsValid(Camera))
		{
			Camera->RemoveShowOnlyComponent(Effect);
		}
		if (Effect->GetAttachParent() == this)
		{
			Effect->SetRelativeLocation(Binding.OriginalLocation);
		}
		Effect->SetVisibleInSceneCaptureOnly(Binding.bOriginalCaptureOnly);
	}
}

void UVaCuusScenePreviewComponent::UnbindPreviewEffect(UFXSystemComponent* Effect)
{
	check(IsInGameThread());
	for (int32 Index = Effects.Num() - 1; Index >= 0; --Index)
	{
		if (Effects[Index].Component.Get() == Effect)
		{
			ReleaseEffect(Effects[Index]);
			Effects.RemoveAtSwap(Index);
			RefreshPreview();
		}
	}
}

bool UVaCuusScenePreviewComponent::UpdateEffects()
{
	const UVaCuusView* View = ImageView.Get();
	const FVaCuusInteractiveSnapshot* Layout = View && View->IsViewValid() ? &View->GetSnapshot() : nullptr;
	FIntRect Image(FIntPoint::ZeroValue, Resolution);
	if (bImageBound)
	{
		if (!Layout)
		{
			return false;
		}
		const FIntRect ViewRect(FIntPoint::ZeroValue, Layout->ViewSize);
		const FIntRect* Rect = ImageId == INDEX_NONE ? &ViewRect : Layout->FindMeasuredRect(ImageId);
		if (!Rect || Rect->Width() <= 0 || Rect->Height() <= 0 || !Rect->Intersect(ViewRect))
		{
			return false;
		}
		Image = *Rect;
	}

	for (int32 Index = Effects.Num() - 1; Index >= 0; --Index)
	{
		FEffect& Binding = Effects[Index];
		UFXSystemComponent* Effect = Binding.Component.Get();
		if (!Effect || !Effect->IsRegistered() || Effect->GetAttachParent() != this)
		{
			ReleaseEffect(Binding);
			Effects.RemoveAtSwap(Index);
			bNeedsCapture = true;
			continue;
		}
		const FIntRect* Rect = Binding.MeasureId == INDEX_NONE ? &Image :
			(Layout ? Layout->FindMeasuredRect(Binding.MeasureId) : nullptr);
		const bool bShow = Rect && Rect->Width() > 0 && Rect->Height() > 0 && Rect->Intersect(Image);
		if (bShow)
		{
			const double U = (Rect->Min.X - Image.Min.X + Binding.Anchor.X * Rect->Width()) / Image.Width();
			const double V = (Rect->Min.Y - Image.Min.Y + Binding.Anchor.Y * Rect->Height()) / Image.Height();
			Effect->SetRelativeLocation(FVector(0, CameraOffset.X + (U - 0.5) * PlaneSize.X / CameraZoom,
				CameraOffset.Y + (0.5 - V) * PlaneSize.Y / CameraZoom));
			if (!Binding.bShown)
			{
				Camera->ShowOnlyComponent(Effect);
			}
			bNeedsCapture = true;
		}
		else if (Binding.bShown)
		{
			Camera->RemoveShowOnlyComponent(Effect);
			bNeedsCapture = true;
		}
		Binding.bShown = bShow;
	}
	return true;
}

bool UVaCuusScenePreviewComponent::IsWaitingForMeshes() const
{
	bool bWaiting = (Item && Item->IsCompiling()) || (CharacterMesh && CharacterMesh->IsCompiling());
	for (const auto& Pair : Equipment)
	{
		const UStaticMesh* Gear = Pair.Value ? Pair.Value->GetStaticMesh() : nullptr;
		bWaiting |= Gear && Gear->IsCompiling();
	}
	return bWaiting;
}

void UVaCuusScenePreviewComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (!Target || !IsValid(Camera) || !IsVisible() || GetOwner()->IsHidden())
	{
		return;
	}
	// While the mesh compiles there is no render state (StaticMeshComponent.cpp:2323-2329).
	// Keep the request pending. A static item might never get a second capture.
	if (IsWaitingForMeshes())
	{
		bNeedsCapture = true;
		Elapsed = 0;
		return;
	}
	Elapsed += DeltaTime;
	if (CaptureCount > 0 && MaxFramesPerSecond > 0 && Elapsed < 1.0 / MaxFramesPerSecond)
	{
		return;
	}
	if (!UpdateEffects())
	{
		Elapsed = 0;
		bNeedsCapture = true;
		return;
	}
	if (!FMath::IsNearlyZero(DegreesPerSecond) && HasPreviewSubjects())
	{
		RotatePreview(DegreesPerSecond * Elapsed);
	}
	bNeedsCapture |= AdvancePreviewPose(float(Elapsed));
	if (!bNeedsCapture && !IsPreviewAnimationPlaying())
	{
		Elapsed = 0;
		return;
	}
	if (!FVaCuusTextureRegistry::IsRegisteredTexture(TextureKey, Target))
	{
		StopPreview();
		return;
	}
	UpdateItemTransform();
	SampleAnimation(float(Elapsed));
	// CaptureScene enqueues the draw immediately (SceneCaptureComponent.cpp:824-837).
	// A deferred capture could leave the UI sampling old pixels on its only dirty frame.
	if (FApp::CanEverRender())
	{
		Camera->CaptureScene();
	}
	FVaCuusTextureRegistry::MarkTextureDirty(TextureKey);
	++CaptureCount;
	Elapsed = 0;
	bNeedsCapture = false;
}
