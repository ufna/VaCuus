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
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/TextureCube.h"
#include "GameFramework/WorldSettings.h"
#include "Math/Float16Color.h"
#include "PreviewScene.h"
#include "RHI.h"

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

namespace VaCuusStudio
{
// A shared texture supplies reflections for metal. Each studio has its
// own skylight with an independent tint, intensity and optional custom map.
static UTextureCube* MakeSoftboxes()
{
	check(IsInGameThread());
	static TWeakObjectPtr<UTextureCube> Cached;
	if (auto* Existing = Cached.Get()) return Existing;
	constexpr int32 N = 64;
	auto* Cube = UTextureCube::CreateTransient(N, N, PF_FloatRGBA);
	if (!Cube) return nullptr;
	Cube->SRGB = false;
	auto& Pixels = Cube->GetPlatformData()->Mips[0].BulkData;
	auto* Texel = static_cast<FFloat16Color*>(Pixels.Lock(LOCK_READ_WRITE));
	for (int32 Face = 0; Face < 6; ++Face)
	{
		for (int32 Y = 0; Y < N; ++Y)
		{
			for (int32 X = 0; X < N; ++X)
			{
				const float U = (X + .5f) * 2.f / N - 1.f;
				const float V = (Y + .5f) * 2.f / N - 1.f;
				const float Stripe = U + V * .23f;
				FLinearColor C(.19f, .22f, .31f);
				if (FMath::Abs(V) < .84f && FMath::Abs(Stripe + .37f) < .22f)
					C = Face % 2 ? FLinearColor(3.9f, 3.5f, 2.8f) : FLinearColor(1.7f, 2.3f, 3.3f);
				else if (FMath::Abs(V) < .74f && FMath::Abs(Stripe - .55f) < .08f)
					C = FLinearColor(3.2f, 3.65f, 4.f);
				else if (FMath::Abs(U) < .83f && FMath::Abs(V - .65f) < .16f)
					C = FLinearColor(1.12f, .98f, .91f);
				*Texel++ = FFloat16Color(C);
			}
		}
	}
	Pixels.Unlock();
	Cube->UpdateResource();
	Cached = Cube;
	return Cube;
}
}

USceneComponent* UVaCuusScenePreviewComponent::GetPreviewRoot()
{
	check(IsInGameThread());
	return StudioRoot ? StudioRoot.Get() : this;
}

bool UVaCuusScenePreviewComponent::StartStudio()
{
	check(IsInGameThread());
	// FPreviewScene owns the world context and unregisters it on release
	// (PreviewScene.cpp:38-48,151-165). Never attach across scene boundaries.
	Studio = MakeShared<FPreviewScene>(FPreviewScene::ConstructionValues()
		.SetEditor(false).SetTransactional(false).SetCreatePhysicsScene(false)
		.SetForceMipsResident(false).SetCreateDefaultLighting(false));
	UWorld* World = Studio->GetWorld();
	if (!World) return false;
	// UGameEngine would otherwise advance this context even behind a hidden menu
	// (GameEngine.cpp:1884-1905). Only advance it for a requested frame.
	World->SetShouldTick(false);
	World->GetWorldSettings()->NotifyBeginPlay();
	FActorSpawnParameters Params;
	Params.ObjectFlags = RF_Transient;
	auto* Host = World->SpawnActor<AActor>(Params);
	if (!Host) return false;
	StudioRoot = NewObject<USceneComponent>(Host, NAME_None, RF_Transient);
	Host->SetRootComponent(StudioRoot);
	StudioRoot->SetWorldScale3D(GetComponentScale());
	StudioRoot->RegisterComponent();
	for (int32 Index = 0; Index < 3; ++Index)
	{
		auto* Light = NewObject<UDirectionalLightComponent>(Host, NAME_None, RF_Transient);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetCastShadows(Index == 0 && StudioLighting.bShadows);
		Light->SetLightSourceAngle(Index == 0 ? 14.f : 26.f);
		StudioLights.Add(Light);
	}
	SetStudioLighting(StudioLighting);
	StudioTickHandle = FWorldDelegates::OnWorldTickEnd.AddUObject(this, &UVaCuusScenePreviewComponent::OnHostTickEnd);
	return true;
}

void UVaCuusScenePreviewComponent::SetStudioLighting(const FVaCuusStudioLighting& Lighting)
{
	check(IsInGameThread());
	StudioLighting = Lighting;
	if (!StudioRoot || StudioLights.Num() != 3) return;
	auto Set = [this](int32 Index, const FRotator& Direction, FLinearColor Color, float Intensity)
	{
		auto* Lamp = StudioLights[Index].Get();
		Lamp->SetCastShadows(Index == 0 && StudioLighting.bShadows);
		Lamp->SetWorldRotation(Direction);
		Lamp->SetLightColor(Color);
		Lamp->SetIntensity(FMath::Max(0.f, Intensity));
		if (!Lamp->IsRegistered()) Lamp->RegisterComponent();
	};
	Set(0, Lighting.KeyRotation, Lighting.KeyColor, Lighting.KeyIntensity);
	Set(1, FRotator(-14, -58, 0), FLinearColor(.48f, .69f, 1.f), Lighting.FillIntensity);
	Set(2, FRotator(-30, 152, 0), FLinearColor(.45f, .88f, 1.f), Lighting.RimIntensity);
	UTextureCube* Environment = Lighting.Environment;
	if (!Environment && Lighting.bUseSoftboxes && FApp::CanEverRender() && !GUsingNullRHI)
	{
		Environment = VaCuusStudio::MakeSoftboxes();
	}
	if (Environment && FApp::CanEverRender() && !GUsingNullRHI)
	{
		if (!StudioSky)
		{
			StudioSky = NewObject<USkyLightComponent>(StudioRoot->GetOwner(), NAME_None, RF_Transient);
			StudioSky->SetMobility(EComponentMobility::Movable);
			StudioSky->SourceType = SLS_SpecifiedCubemap;
			StudioSky->bLowerHemisphereIsBlack = false;
			StudioSky->SetCastShadows(false);
		}
		const bool bChanged = StudioSky->Cubemap != Environment;
		StudioSky->SetLightColor(Lighting.SkyColor);
		StudioSky->SetIntensity(FMath::Max(0.f, Lighting.SkyIntensity));
		if (bChanged) StudioSky->SetCubemap(Environment);
		if (!StudioSky->IsRegistered()) StudioSky->RegisterComponent();
		if (bChanged) USkyLightComponent::UpdateSkyCaptureContents(StudioRoot->GetWorld());
	}
	else if (StudioSky)
	{
		StudioSky->DestroyComponent();
		StudioSky = nullptr;
	}
	RefreshPreview();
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
	if (bIsolatedStudio && !StartStudio())
	{
		StopPreview();
		return false;
	}
	Camera = NewObject<USceneCaptureComponent2D>(GetPreviewRoot()->GetOwner(), NAME_None, RF_Transient);
	Camera->SetupAttachment(GetPreviewRoot());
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
	ItemComponent = NewObject<UStaticMeshComponent>(GetPreviewRoot()->GetOwner(), NAME_None, RF_Transient);
	ItemComponent->SetupAttachment(GetPreviewRoot());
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
	if (Studio)
	{
		FWorldDelegates::OnWorldTickEnd.Remove(StudioTickHandle);
		PendingSeconds = -1.f;
		StudioSky = nullptr;
		StudioLights.Reset();
		StudioRoot = nullptr;
		Studio.Reset();
	}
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
	if (bSharedCamera || !Camera || !IsValid(Effect) || !Effect->IsRegistered() || Effect->GetAttachParent() != GetPreviewRoot() ||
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
		if (Effect->GetAttachParent() == GetPreviewRoot())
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
		if (!Effect || !Effect->IsRegistered() || Effect->GetAttachParent() != GetPreviewRoot())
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
	// Never nest a second world's tick inside the game's tick group. The task
	// manager finishes before OnWorldTickEnd (LevelTick.cpp:1889,2064).
	const float Seconds = float(Elapsed);
	Elapsed = 0;
	bNeedsCapture = false;
	if (Studio && GetWorld()->bInTick)
	{
		PendingSeconds = Seconds;
		return;
	}
	CapturePreview(Seconds);
}

void UVaCuusScenePreviewComponent::OnHostTickEnd(UWorld* World, ELevelTick, float)
{
	check(IsInGameThread());
	if (World != GetWorld() || PendingSeconds < 0.f) return;
	const float Seconds = PendingSeconds;
	PendingSeconds = -1.f;
	CapturePreview(Seconds);
}

void UVaCuusScenePreviewComponent::CapturePreview(float Seconds)
{
	check(IsInGameThread());
	if (Studio && !Effects.IsEmpty() && Seconds > 0.f)
	{
		Studio->GetWorld()->Tick(LEVELTICK_All, Seconds);
	}
	// CaptureScene enqueues the draw immediately (SceneCaptureComponent.cpp:824-837).
	// A deferred capture could leave the UI sampling old pixels on its only dirty frame.
	if (FApp::CanEverRender())
	{
		Camera->CaptureScene();
		CaptureEffectOutputs();
	}
	FVaCuusTextureRegistry::MarkTextureDirty(TextureKey);
	++CaptureCount;
}
