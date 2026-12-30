// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusVaultPreview.h"

#include "VaCuus.h"
#include "SVaCuusWidget.h"
#include "VaCuusRmlDocumentHost.h"
#include "VaCuusSlateElement.h"
#include "VaCuusSubsystem.h"
#include "Engine/GameViewportClient.h"
#include "Layout/ArrangedChildren.h"
#include "Widgets/SCompoundWidget.h"
#include "VaCuusFjord.h"
#include "VaCuusBasecampHero.h"
#include "VaCuusUIThread.h"
#include "VaCuusView.h"
#include "VaCuusStyleSet.h"
#if WITH_EDITOR
#include "Materials/Material.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionParticleColor.h"
#include "Materials/MaterialExpressionParticleRelativeTime.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionPixelNormalWS.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "UObject/UObjectHash.h"
#endif
#include "Components/SceneCaptureComponent2D.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

#if __has_include("FXSystemComponent.h")
#include "FXSystemComponent.h"
#else
#include "Particles/ParticleSystemComponent.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(VaCuusVaultPreview)

// The glass pass reads Slate before compositing its own view (VaCuusSlateElement.cpp:188-197).
// A narrow widget below the main HUD (VaCuusRender.cpp:1391-1393) puts RML pixels in that
// same source as the level. Only the strip has to replay while the chest is held still.
class SVaCuusVaultStrip final : public SCompoundWidget
{
public:
	// Fit whole pixels at 1080p so rounding the target size cannot change conveyor speed.
	inline static const FIntPoint StripSize{1000, 140};

	SLATE_BEGIN_ARGS(SVaCuusVaultStrip) {}
	SLATE_END_ARGS()

	static TSharedPtr<SVaCuusVaultStrip> Attach(UWorld* World, UVaCuusView* Owner)
	{
		check(IsInGameThread());
		auto* Viewport = World->GetGameViewport();
		auto* Subsystem = Owner->GetTypedOuter<UVaCuusSubsystem>();
		if (!Viewport || !Subsystem) return nullptr;

		auto Element = MakeShared<FVaCuusSlateElement>();
		auto* View = Subsystem->CreateView(MakeUnique<FVaCuusRmlDocumentHost>(Element), StripSize);
		if (!View) return nullptr;
		auto Strip = SNew(SVaCuusVaultStrip, View, Element, Viewport);
		Viewport->AddViewportWidgetContent(Strip, 99);
		View->LoadDocument(TEXT("Features/vault-strip.rml"));
		return Strip;
	}

	void Construct(const FArguments&, UVaCuusView* View, const TSharedRef<FVaCuusSlateElement>& Element, UGameViewportClient* Viewport)
	{
		StripView = View;
		Host = Viewport;
		SetVisibility(EVisibility::HitTestInvisible);
		ChildSlot[SAssignNew(Widget, SVaCuusWidget, View, Element, false)];
		Widget->SetVisibility(EVisibility::HitTestInvisible);
	}

	void ShowRewards(bool bShow)
	{
		check(IsInGameThread());
		if (auto* View = StripView.Get(); View && View->IsViewValid())
		{
			View->CallJs(TEXT("vacuus.setStrip"), {FVaCuusJsValue::MakeBool(bShow)});
		}
	}

	void Detach()
	{
		check(IsInGameThread());
		Widget->DetachView();
		if (auto* Viewport = Host.Get()) Viewport->RemoveViewportWidgetContent(SharedThis(this));
		if (auto* View = StripView.Get(); View && View->IsViewValid())
		{
			if (auto* Subsystem = View->GetTypedOuter<UVaCuusSubsystem>()) Subsystem->DestroyView(View);
		}
		StripView.Reset();
		Host.Reset();
	}

private:
	virtual void OnArrangeChildren(const FGeometry& Geometry, FArrangedChildren& Children) const override
	{
		// Mirror stage.js in local Slate units so letterboxing and DPI are applied exactly once.
		const FVector2f Size(Geometry.GetLocalSize());
		const float Scale = FMath::Min(Size.X / 1600.f, Size.Y / 900.f);
		const FVector2f Origin = (Size - FVector2f(1600, 900) * Scale) * .5f;
		const FVector2f Offset = Origin + FVector2f(600, 275) * Scale;
		Children.AddWidget(Geometry.MakeChild(ChildSlot.GetWidget(), FVector2f(StripSize) * Scale, FSlateLayoutTransform(Offset)));
	}

	TWeakObjectPtr<UVaCuusView> StripView;
	TWeakObjectPtr<UGameViewportClient> Host;
	TSharedPtr<SVaCuusWidget> Widget;
};

namespace VaCuusVault
{
static const FRotator Front(13, 30, 0);
static constexpr float BurstTime = .35f;
static constexpr float SparkTime = .97f;
static constexpr float WaveTime = .59f;
static constexpr float HoldTime = 1.30f;
static constexpr float FinishTime = 5.f;

static FVaCuusStudioLighting VaultLighting()
{
	// Leave room for the brass highlights and shard flare in the SDR UI.
	FVaCuusStudioLighting Rig;
	Rig.bShadows = true;
	Rig.KeyRotation = FRotator(-42, 48, 0);
	Rig.KeyIntensity = 2.45f;
	Rig.FillIntensity = .83f;
	Rig.RimIntensity = 2.05f;
	Rig.SkyIntensity = .21f;
	return Rig;
}

#if !UE_BUILD_SHIPPING
#if WITH_EDITOR
static UMaterial* MakeVaultSurface()
{
	auto* M = NewObject<UMaterial>(GetTransientPackage(), NAME_None, RF_Transient);
	M->SetShadingModel(MSM_DefaultLit);
	auto* Surface = NewObject<UMaterialExpressionCustom>(M);
	auto* UV = NewObject<UMaterialExpressionTextureCoordinate>(M);
	auto* Paint = NewObject<UMaterialExpressionVertexColor>(M);
	for (UMaterialExpression* Node : TArray<UMaterialExpression*>{Surface, UV, Paint})
	{
		Node->Material = M;
		M->GetExpressionCollection().AddExpression(Node);
	}
	Surface->IncludeFilePaths.Add(TEXT("/Plugin/VaCuus/Private/VaCuusVaultSurface.ush"));
	Surface->Inputs.SetNum(2);
	Surface->Inputs[0].InputName = TEXT("Coords");
	Surface->Inputs[0].Input.Connect(0, UV);
	Surface->Inputs[1].InputName = TEXT("Paint");
	Surface->Inputs[1].Input.Connect(0, Paint);
	Surface->OutputType = CMOT_Float3;
	auto Output = [Surface](FName Name, ECustomMaterialOutputType Type)
	{
		FCustomOutput& Pin = Surface->AdditionalOutputs.AddDefaulted_GetRef();
		Pin.OutputName = Name;
		Pin.OutputType = Type;
	};
	Output(TEXT("Alloy"), CMOT_Float1);
	Output(TEXT("Rough"), CMOT_Float1);
	Output(TEXT("Bump"), CMOT_Float3);
	Output(TEXT("Glow"), CMOT_Float3);
	Surface->Code = TEXT("return VaultSurface(Coords, Paint, Alloy, Rough, Bump, Glow);");
	Surface->RebuildOutputs();
	auto* Inputs = M->GetEditorOnlyData();
	Inputs->BaseColor.Connect(0, Surface);
	Inputs->Metallic.Connect(1, Surface);
	Inputs->Roughness.Connect(2, Surface);
	Inputs->Normal.Connect(3, Surface);
	Inputs->EmissiveColor.Connect(4, Surface);
	M->PreEditChange(nullptr);
	M->PostEditChange();
	M->ForceRecompileForRendering(EMaterialShaderPrecompileMode::Synchronous);
	M->EnsureIsComplete();
	return M;
}

enum class EPlasmaPass { Shell, Sprite, Ripple, Lens };

// Author transient graphs so the source distribution does not need binary
// material packages saved with a newer version of the editor than the game.
static UMaterial* MakeMaterial(EPlasmaPass Pass, UTextureRenderTarget2D* Field = nullptr)
{
	auto* M = NewObject<UMaterial>(GetTransientPackage(), NAME_None, RF_Transient);
	M->BlendMode = BLEND_Translucent;
	if (Pass == EPlasmaPass::Lens)
	{
		M->MaterialDomain = MD_UI;
	}
	else
	{
		M->SetShadingModel(MSM_Unlit);
		M->TranslucencyPass = MTP_BeforeDOF;
		if (Pass == EPlasmaPass::Sprite || Pass == EPlasmaPass::Ripple)
		{
			M->SetUsageByFlag(MATUSAGE_NiagaraSprites, true);
			M->BlendMode = BLEND_AlphaComposite;
			M->RefractionMethod = RM_2DOffset;
		}
	}
	const auto Add = [M](UMaterialExpression* Node)
	{
		Node->Material = M;
		M->GetExpressionCollection().AddExpression(Node);
	};
	auto* Shader = NewObject<UMaterialExpressionCustom>(M);
	Add(Shader);
	Shader->OutputType = CMOT_Float4;
	Shader->IncludeFilePaths.Add(TEXT("/Plugin/VaCuus/Private/VaCuusVault.ush"));
	Shader->Inputs.Reset();
	const auto Input = [&](FName Name, UMaterialExpression* Expression, int32 Output = 0)
	{
		Add(Expression);
		auto& Pin = Shader->Inputs.AddDefaulted_GetRef();
		Pin.InputName = Name;
		Pin.Input.Connect(Output, Expression);
	};
	auto* Phase = NewObject<UMaterialExpressionVectorParameter>(M);
	Phase->ParameterName = TEXT("VaultPhase");
	Input(TEXT("Phase"), Phase);
	if (Pass == EPlasmaPass::Shell)
	{
		Input(TEXT("Facing"), NewObject<UMaterialExpressionPixelNormalWS>(M));
		Shader->Code = TEXT("return VaultShell(Facing,Phase);");
	}
	else
	{
		auto* Coords = NewObject<UMaterialExpressionTextureCoordinate>(M);
		Input(TEXT("Coords"), Coords);
		if (Pass == EPlasmaPass::Sprite || Pass == EPlasmaPass::Ripple)
		{
			Input(TEXT("Fade"), NewObject<UMaterialExpressionParticleColor>(M), 4);
			Input(TEXT("Life"), NewObject<UMaterialExpressionParticleRelativeTime>(M));
			FCustomOutput& Offset = Shader->AdditionalOutputs.AddDefaulted_GetRef();
			Offset.OutputName = TEXT("RefractionUV");
			Offset.OutputType = CMOT_Float2;
			Shader->Code = TEXT("return VaultParticle(Coords,Fade,Life,Phase,RefractionUV);");
			Shader->RebuildOutputs();
			M->GetEditorOnlyData()->Refraction.Connect(1, Shader);
			if (Pass == EPlasmaPass::Ripple)
			{
				auto* Expand = NewObject<UMaterialExpressionCustom>(M);
				Add(Expand);
				Expand->OutputType = CMOT_Float3;
				Expand->Inputs.SetNum(2);
				Expand->Inputs[0].InputName = TEXT("Coords");
				Expand->Inputs[0].Input.Connect(0, Coords);
				Expand->Inputs[1].InputName = TEXT("Phase");
				Expand->Inputs[1].Input.Connect(0, Phase);
				// Grow the wave in the sprite plane and place it in front of the rising prize.
				Expand->IncludeFilePaths = Shader->IncludeFilePaths;
				Expand->Code = TEXT("return VaultWaveExpansion(Coords,Phase);");
				M->GetEditorOnlyData()->WorldPositionOffset.Connect(0, Expand);
			}
		}
		else
		{
			Input(TEXT("BaseRGB"), NewObject<UMaterialExpressionVertexColor>(M));
			auto* Texture = NewObject<UMaterialExpressionTextureObjectParameter>(M);
			Texture->ParameterName = TEXT("NiagaraOffsets");
			Texture->Texture = Field;
			Texture->SamplerType = SAMPLERTYPE_LinearColor;
			Input(TEXT("Offsets"), Texture);
			Shader->Code = TEXT("return VaultLens(Coords,BaseRGB,Phase,Offsets,OffsetsSampler);");
		}
	}
	auto* RGB = NewObject<UMaterialExpressionComponentMask>(M);
	auto* Alpha = NewObject<UMaterialExpressionComponentMask>(M);
	Add(RGB);
	Add(Alpha);
	RGB->R = RGB->G = RGB->B = true;
	RGB->A = false;
	Alpha->R = Alpha->G = Alpha->B = false;
	Alpha->A = true;
	RGB->Input.Connect(0, Shader);
	Alpha->Input.Connect(0, Shader);
	M->GetEditorOnlyData()->EmissiveColor.Connect(0, RGB);
	M->GetEditorOnlyData()->Opacity.Connect(0, Alpha);
	M->PreEditChange(nullptr);
	M->PostEditChange();
	M->ForceRecompileForRendering(EMaterialShaderPrecompileMode::Synchronous);
	return M;
}

// Never edit shared engine assets. NiagaraComponent.cpp:2604-2612 delegates
// material lookup to the running system. Only change sprite renderers owned
// by this private copy, before SetAsset creates the simulation.
static UObject* WithSprites(UObject* Template, UMaterialInstanceDynamic* Sprite)
{
	auto* Copy = DuplicateObject<UObject>(Template, GetTransientPackage());
	if (!Copy) return Template;
	Copy->ClearFlags(RF_Standalone | RF_Public);
	Copy->SetFlags(RF_Transient);
	TArray<UObject*> Children;
	GetObjectsWithOuter(Copy, Children);
	int32 Changed = 0;
	for (UObject* Node : Children)
	{
		if (Node->GetClass()->GetFName() != TEXT("NiagaraSpriteRendererProperties")) continue;
		auto* Slot = FindFProperty<FObjectPropertyBase>(Node->GetClass(), TEXT("Material"));
		if (Slot && Sprite->IsA(Slot->PropertyClass))
		{
			Slot->SetObjectPropertyValue_InContainer(Node, Sprite);
			++Changed;
		}
	}
	UE_LOG(LogVaCuus, Log, TEXT("Vault: %s has %d plasma sprite renderers"), *Template->GetName(), Changed);
	return Changed ? Copy : Template;
}
#endif

// The core plugin also runs in projects without Niagara. Only this developer
// command looks up the optional template and its Blueprint setter.
static UFXSystemComponent* CreateBurst(UVaCuusVaultPreview* Parent, const TCHAR* Name, UMaterialInstanceDynamic* Sprite)
{
	UClass* Type = FindObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraComponent"));
	const FString Package = FString(TEXT("/Niagara/DefaultAssets/Templates/Systems/")) + Name;
	if (!Type || !Type->IsChildOf(UFXSystemComponent::StaticClass()) || !FPackageName::DoesPackageExist(Package))
	{
		return nullptr;
	}
	UFunction* Setter = Type->FindFunctionByName(TEXT("SetAsset"));
	auto* Input = Setter ? FindFProperty<FObjectPropertyBase>(Setter, TEXT("InAsset")) : nullptr;
	UObject* System = Input ? StaticLoadObject(Input->PropertyClass, nullptr, *(Package + TEXT(".") + Name)) : nullptr;
	if (!System) return nullptr;
#if WITH_EDITOR
	if (Sprite) System = WithSprites(System, Sprite);
#endif

	auto* FX = NewObject<UFXSystemComponent>(Parent->GetPreviewRoot()->GetOwner(), Type, NAME_None, RF_Transient);
	FX->SetupAttachment(Parent->GetPreviewRoot());
	FX->SetAutoActivate(false);
	FX->SetAbsolute(false, false, true);
	FX->SetVisibleInSceneCaptureOnly(true);
	FStructOnScope Params(Setter);
	Input->SetObjectPropertyValue_InContainer(Params.GetStructMemory(), System);
	FX->ProcessEvent(Setter, Params.GetStructMemory());
	// The stock example also launches debug arrow meshes.
	if (FCString::Strcmp(Name, TEXT("SimpleExplosion")) == 0)
	{
		FX->SetEmitterEnable(TEXT("UpwardMeshBurst"), false);
	}
	FX->RegisterComponent();
	return FX;
}
#endif
}

AActor* UVaCuusVaultPreview::Spawn(UWorld* World, UVaCuusView* View, EVaCuusVaultMode Mode)
{
#if UE_BUILD_SHIPPING
	return nullptr;
#else
	check(IsInGameThread());
	if (!World || !World->IsGameWorld() || !IsValid(View) || !View->IsViewValid()) return nullptr;
	FVaCuusScoutOutfit Parts;
	if (!VaCuusBasecamp::LoadParts(TEXT("Features/vault.mesh.json"), {TEXT("chest"), TEXT("lid"), TEXT("prize")},
			INDEX_NONE, Parts, VaCuusBasecamp::EMeshProfile::Vault)) return nullptr;
	FActorSpawnParameters Parameters;
	Parameters.ObjectFlags |= RF_Transient;
	AActor* Owner = World->SpawnActor<AActor>(Parameters);
	if (!Owner) return nullptr;
	auto* Preview = NewObject<UVaCuusVaultPreview>(Owner);
	Owner->SetRootComponent(Preview);
	// Enlarge both the camera rig and the subject relative to the stock
	// world-space bursts so their bright cores stay inside the image.
	Preview->SetWorldScale3D(FVector(3.0));
	Preview->StudioLighting = VaCuusVault::VaultLighting();
	Preview->RegisterComponent();
	// At 1080p the image occupies 1056 pixels. Supersample moving edges
	// with the linear coverage filter in VaCuusUI.usf:39-62.
	if (!Preview->StartPreview(TEXT("vacuus-vault"), FIntPoint(1536, 1536)))
	{
		Owner->Destroy();
		return nullptr;
	}
	for (const auto& Piece : Parts.Pieces)
	{
		if (!Preview->SetPreviewEquipment(Piece.Key, Piece.Value, NAME_None, FTransform::Identity))
		{
			Owner->Destroy();
			return nullptr;
		}
	}
#if WITH_EDITOR
	if (FApp::CanEverRender() && !GUsingNullRHI)
	{
		using namespace VaCuusVault;
		UMaterial* SurfaceMaterial = MakeVaultSurface();
		Preview->GetPreviewEquipment(TEXT("chest"))->SetMaterial(0, SurfaceMaterial);
		Preview->GetPreviewEquipment(TEXT("lid"))->SetMaterial(0, SurfaceMaterial);
		Preview->Glint = NewObject<UPointLightComponent>(Preview->GetPreviewRoot()->GetOwner(), NAME_None, RF_Transient);
		Preview->Glint->SetupAttachment(Preview->GetPreviewRoot());
		Preview->Glint->SetMobility(EComponentMobility::Movable);
		Preview->Glint->SetCastShadows(false);
		Preview->Glint->SetIntensityUnits(ELightUnits::Candelas);
		Preview->Glint->SetIntensity(0.f);
		Preview->Glint->SetAttenuationRadius(480.f);
		Preview->Glint->RegisterComponent();
		auto* ParticleMaterial = MakeMaterial(EPlasmaPass::Sprite);
		Preview->Ripple = UMaterialInstanceDynamic::Create(MakeMaterial(EPlasmaPass::Ripple), Preview);
		Preview->Mist = UMaterialInstanceDynamic::Create(ParticleMaterial, Preview);
		Preview->Embers = UMaterialInstanceDynamic::Create(ParticleMaterial, Preview);
		Preview->Shell = UMaterialInstanceDynamic::Create(MakeMaterial(EPlasmaPass::Shell), Preview);
		auto* Field = NewObject<UTextureRenderTarget2D>(Preview, NAME_None, RF_Transient);
		Field->ClearColor = FLinearColor::Black;
		Field->Filter = TF_Bilinear;
		Field->InitCustomFormat(384, 384, PF_FloatRGBA, true);
		Field->UpdateResourceImmediate();
		auto* Camera = Preview->GetPreviewCameraComponent();
		auto* Vectors = NewObject<USceneCaptureComponent2D>(Camera->GetOwner(), NAME_None, RF_Transient);
		Vectors->SetupAttachment(Camera);
		Vectors->TextureTarget = Field;
		Vectors->CaptureSource = SCS_SceneColorHDR;
		Vectors->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
		Vectors->bCaptureEveryFrame = Vectors->bCaptureOnMovement = false;
		// SceneCaptureRendering.cpp:843 and SceneRendering.cpp:1766 route this
		// per-view bit to the sprite shader without swapping materials or simulating twice.
		Vectors->PostProcessSettings.bOverride_UserFlags = true;
		Vectors->PostProcessSettings.UserFlags = 1;
		Vectors->PostProcessBlendWeight = 1.f;
		auto MaskFlags = Camera->GetShowFlagSettings();
		for (const TCHAR* Name : {TEXT("Refraction"), TEXT("Lighting"), TEXT("DynamicShadows"),
			 TEXT("SkyLighting"), TEXT("PostProcessing"), TEXT("ScreenSpaceReflections"), TEXT("AntiAliasing")})
		{
			auto& Setting = MaskFlags.AddDefaulted_GetRef();
			Setting.ShowFlagName = Name;
			Setting.Enabled = false;
		}
		Vectors->SetShowFlagSettings(MaskFlags);
		Vectors->RegisterComponent();
		Preview->ParticleField = Vectors;
		Preview->Lens = UMaterialInstanceDynamic::Create(MakeMaterial(EPlasmaPass::Lens, Field), Preview);
		Preview->LensStyle = NewObject<UVaCuusStyleSet>(Preview);
		Preview->LensStyle->Materials.Add(TEXT("vault-lens"), Preview->Lens);
		FVaCuusStyleRegistry::RegisterStyleSet(Preview->LensStyle);
	}
#endif
	// A genuine translucent surface makes it possible to inspect partial
	// coverage separately from the additive light of the Niagara sprites.
	auto* Globe = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	auto* Surface = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Engine/EngineDebugMaterials/M_SimpleUnlitTranslucent.M_SimpleUnlitTranslucent"));
	if (Globe && Surface && Preview->SetPreviewEquipment(TEXT("glass"), Globe, NAME_None, FTransform::Identity))
	{
		auto* Glass = Preview->GetPreviewEquipment(TEXT("glass"));
		if (Preview->Shell)
		{
			Glass->SetMaterial(0, Preview->Shell);
		}
		else
		{
			auto* Tint = UMaterialInstanceDynamic::Create(Surface, Glass);
			Tint->SetVectorParameterValue(TEXT("Color"), FLinearColor(.07f, .65f, .96f, .25f));
			Glass->SetMaterial(0, Tint);
		}
	}
	// The studio supplies direct lighting and a reflection environment.
	auto* Camera = Preview->GetPreviewCameraComponent();
	TArray<FEngineShowFlagsSetting> Flags = Camera->GetShowFlagSettings();
	for (const TCHAR* Name : {TEXT("LumenGlobalIllumination"), TEXT("LumenReflections"),
		TEXT("ScreenSpaceReflections"), TEXT("AmbientOcclusion"), TEXT("DistanceFieldAO"), TEXT("ContactShadows")})
	{
		auto& Setting = Flags.AddDefaulted_GetRef();
		Setting.ShowFlagName = Name;
		Setting.Enabled = false;
	}
	Camera->SetShowFlagSettings(Flags);
	Preview->GetPreviewEquipment(TEXT("chest"))->SetCastShadow(true);
	Preview->GetPreviewEquipment(TEXT("lid"))->SetCastShadow(true);

	Preview->SetPreviewCamera(.93f, FVector2D(0, -4));
	Preview->Hinge = Parts.Pivots.FindChecked(TEXT("lid"));
	Preview->bOverWorld = Mode != EVaCuusVaultMode::Cards;
	if (Preview->bOverWorld) Preview->Strip = SVaCuusVaultStrip::Attach(World, View);
	if (Mode == EVaCuusVaultMode::Fjord)
	{
#if WITH_EDITOR
		auto* Scene = World->SpawnActor<AVaCuusFjord>(Parameters);
		if (Scene && Scene->Build()) Preview->Fjord = Scene;
		else if (Scene) Scene->Destroy();
#endif
		if (!Preview->Fjord.IsValid())
		{
			UE_LOG(LogVaCuus, Warning, TEXT("Fjord needs an editor build with a local player and rendering. Using the current game camera."));
		}
	}
	Preview->VaultView = View;
	Preview->SetPreviewRotation(VaCuusVault::Front);
	Preview->BindPreviewImage(View, 47, TEXT("inspect"));
	if (Preview->Ripple) Preview->Wave = VaCuusVault::CreateBurst(Preview, TEXT("MinimalLightweight"), Preview->Ripple);
	Preview->Burst = VaCuusVault::CreateBurst(Preview, TEXT("SimpleExplosion"), Preview->Mist);
	Preview->Sparks = VaCuusVault::CreateBurst(Preview, TEXT("RadialBurst"), Preview->Embers);
	Preview->Fountain = VaCuusVault::CreateBurst(Preview, TEXT("FountainLightweight"), Preview->Embers);
	Preview->ResetChest();
	View->OnLoadCompleted.AddUObject(Preview, &UVaCuusVaultPreview::OnDocumentLoaded);
	View->OnJsEvent.AddDynamic(Preview, &UVaCuusVaultPreview::OnVaultEvent);
	return Owner;
#endif
}

void UVaCuusVaultPreview::OnDocumentLoaded(UVaCuusView* View, bool bLoaded)
{
	if (!bLoaded || View != VaultView.Get() || !GetPreviewTexture()) return;
	bHideScene = false;
	bRefraction = bPlasma = true;
	ResetChest();
	ChooseLight(0, true);
	DegreesPerSecond = 0;
	SetPreviewRotation(VaCuusVault::Front);
	bEffects = Wave.IsValid() || Burst.IsValid() || Sparks.IsValid() || Fountain.IsValid();
	if (const auto* Thread = FVaCuusModule::Get().GetUIThread(); Thread && Thread->HasScriptHost())
	{
		if (Strip) Strip->ShowRewards(true);
		if (Fjord.IsValid())
		{
			Fjord->SetNight(false);
		}
		const auto* HDR = IConsoleManager::Get().FindConsoleVariable(TEXT("r.HDR.EnableHDROutput"));
		const auto* Quality = IConsoleManager::Get().FindConsoleVariable(TEXT("r.RefractionQuality"));
		const auto* Disabled = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DisableDistortion"));
		// Keep both paths in sync with DistortionRendering.cpp:311-318.
		const bool bLensAvailable = Lens && bEffects && (!bOverWorld || !HDR || !HDR->GetInt()) &&
			(!Quality || Quality->GetInt() > 0) && (!Disabled || !Disabled->GetInt());
		bRefraction = bLensAvailable;
		View->CallJs(TEXT("vacuus.vaultReady"), {FVaCuusJsValue::MakeBool(bEffects),
			FVaCuusJsValue::MakeBool(bLensAvailable), FVaCuusJsValue::MakeBool(bOverWorld),
			FVaCuusJsValue::MakeBool(Fjord.IsValid()), FVaCuusJsValue::MakeBool(Shell != nullptr),
			FVaCuusJsValue::MakeBool(Strip.IsValid())});
	}
}

void UVaCuusVaultPreview::OnUnregister()
{
	if (UVaCuusView* View = VaultView.Get())
	{
		View->OnLoadCompleted.RemoveAll(this);
		View->OnJsEvent.RemoveDynamic(this, &UVaCuusVaultPreview::OnVaultEvent);
	}
	if (Strip) Strip->Detach();
	Strip.Reset();
	if (Fjord.IsValid()) Fjord->Destroy();
	Fjord.Reset();
	VaultView.Reset();
	if (LensStyle) FVaCuusStyleRegistry::UnregisterStyleSet(LensStyle);
	LensStyle = nullptr;
	if (IsValid(ParticleField)) ParticleField->DestroyComponent();
	ParticleField = nullptr;
	StopBurst();
	Glint = nullptr;
	for (auto* FX : {Wave.Get(), Burst.Get(), Sparks.Get(), Fountain.Get()})
	{
		if (FX) FX->DestroyComponent();
	}
	Wave.Reset();
	Fountain.Reset();
	Burst.Reset();
	Sparks.Reset();
	Super::OnUnregister();
}

void UVaCuusVaultPreview::StopBurst()
{
	for (auto* FX : {Wave.Get(), Burst.Get(), Sparks.Get(), Fountain.Get()})
	{
		if (!FX) continue;
		FX->DeactivateImmediate();
		UnbindPreviewEffect(FX);
	}
}

void UVaCuusVaultPreview::SetHeld(bool bHeld)
{
	// A paused simulation and the cached image can survive any number of
	// background changes. The next live frame continues at the same age.
	SetComponentTickEnabled(!bHeld);
	for (auto* FX : {Wave.Get(), Burst.Get(), Sparks.Get(), Fountain.Get()})
	{
		if (!FX) continue;
		UFunction* Setter = FX->FindFunction(TEXT("SetPaused"));
		auto* Input = Setter ? FindFProperty<FBoolProperty>(Setter, TEXT("bInPaused")) : nullptr;
		if (Input)
		{
			FStructOnScope Params(Setter);
			Input->SetPropertyValue_InContainer(Params.GetStructMemory(), bHeld);
			FX->ProcessEvent(Setter, Params.GetStructMemory());
		}
	}
}

void UVaCuusVaultPreview::ResetChest()
{
	if (!IsComponentTickEnabled()) SetHeld(false);
	StopBurst();
	bInspect = false;
	Age = 0.f;
	bOpen = false;
	UpdatePlasma();
	GetPreviewEquipment(TEXT("lid"))->SetRelativeTransform(FTransform::Identity);
	GetPreviewEquipment(TEXT("prize"))->SetVisibility(false);
	if (auto* Glass = GetPreviewEquipment(TEXT("glass"))) Glass->SetVisibility(false);
	RefreshPreview();
}

void UVaCuusVaultPreview::ChooseLight(int32 Index, bool bImmediate)
{
	auto Rig = VaCuusVault::VaultLighting();
	Rig.Environment = StudioLighting.Environment;
	if (Index == 1)
	{
		Rig.KeyRotation = FRotator(-14, -4, 0);
		Rig.KeyColor = FLinearColor(1.f, .32f, .085f);
		Rig.KeyIntensity = 6.f;
		Rig.FillIntensity = .24f;
		Rig.RimIntensity = 2.f;
		Rig.SkyIntensity = .31f;
		Rig.SkyColor = FLinearColor(1.f, .46f, .22f);
	}
	else if (Index == 2)
	{
		Rig.KeyRotation = FRotator(-24, 78, 0);
		Rig.KeyColor = FLinearColor(.16f, .7f, 1.f);
		Rig.KeyIntensity = 5.3f;
		Rig.FillIntensity = 2.2f;
		Rig.RimIntensity = 4.f;
		Rig.SkyIntensity = .45f;
		Rig.SkyColor = FLinearColor(.29f, .67f, 1.f);
	}
	if (bImmediate)
	{
		LightBlend = 1.f;
		SetStudioLighting(Rig);
		return;
	}
	// Restart even an interrupted transition at the colour on screen.
	LightFrom = StudioLighting;
	LightTo = Rig;
	LightFrom.Environment = LightTo.Environment = nullptr;
	LightBlend = 0.f;
	if (!bHideScene) SetComponentTickEnabled(true);
}

void UVaCuusVaultPreview::FadeLight(float Seconds)
{
	LightBlend = FMath::Min(1.f, LightBlend + Seconds / .72f);
	const float T = FMath::SmoothStep(0.f, 1.f, LightBlend);
	auto Rig = StudioLighting;
	Rig.KeyRotation = FMath::Lerp(LightFrom.KeyRotation, LightTo.KeyRotation, T);
	Rig.KeyColor = FMath::Lerp(LightFrom.KeyColor, LightTo.KeyColor, T);
	Rig.KeyIntensity = FMath::Lerp(LightFrom.KeyIntensity, LightTo.KeyIntensity, T);
	Rig.FillIntensity = FMath::Lerp(LightFrom.FillIntensity, LightTo.FillIntensity, T);
	Rig.RimIntensity = FMath::Lerp(LightFrom.RimIntensity, LightTo.RimIntensity, T);
	Rig.SkyIntensity = FMath::Lerp(LightFrom.SkyIntensity, LightTo.SkyIntensity, T);
	Rig.SkyColor = FMath::Lerp(LightFrom.SkyColor, LightTo.SkyColor, T);
	SetStudioLighting(Rig);
}

void UVaCuusVaultPreview::OnVaultEvent(FName Name, const TArray<FVaCuusJsKeyValue>& Payload)
{
	if (Name != TEXT("vault") || !GetPreviewTexture()) return;
	for (const auto& Field : Payload)
	{
		if (Field.Key == TEXT("light") && Field.Value.Kind == EVaCuusJsValueKind::Number)
		{
			ChooseLight(Field.Value.Number == 1 ? 1 : Field.Value.Number == 2 ? 2 : 0);
			continue;
		}
		if (Field.Value.Kind != EVaCuusJsValueKind::Bool) continue;
		if (Field.Key == TEXT("ribbon") && Strip)
		{
			Strip->ShowRewards(Field.Value.bBool);
		}
		else if (Field.Key == TEXT("night") && Fjord.IsValid())
		{
			Fjord->SetNight(Field.Value.bBool);
		}
		else if (Field.Key == TEXT("open"))
		{
			ResetChest();
			bOpen = Field.Value.bBool;
		}
		else if (Field.Key == TEXT("fx"))
		{
			bEffects = Field.Value.bBool && (Wave.IsValid() || Burst.IsValid() || Sparks.IsValid() || Fountain.IsValid());
			// While inspecting, keep the same particles paused for A/B comparison.
			if (bInspect)
			{
				for (auto* FX : {Wave.Get(), Burst.Get(), Sparks.Get(), Fountain.Get()})
				{
					if (FX) FX->SetVisibility(bEffects);
				}
				SetComponentTickEnabled(true);
			}
			else if (!bEffects) StopBurst();
			UpdatePlasma();
			RefreshPreview();
		}
		else if (Field.Key == TEXT("plasma"))
		{
			bPlasma = Field.Value.bBool;
			if (bInspect) SetComponentTickEnabled(true);
			UpdatePlasma();
			RefreshPreview();
		}
		else if (Field.Key == TEXT("inspect"))
		{
			if (Field.Value.bBool)
			{
				ResetChest();
				bOpen = bInspect = true;
			}
			else
			{
				bInspect = false;
				SetHeld(false);
				if (!bEffects) StopBurst();
			}
		}
		else if (Field.Key == TEXT("refraction") || Field.Key == TEXT("hide"))
		{
			if (Field.Key == TEXT("hide"))
			{
				bHideScene = Field.Value.bBool;
				if (!bInspect || Age < VaCuusVault::HoldTime) SetHeld(bHideScene);
				else SetComponentTickEnabled(!bHideScene && LightBlend < 1.f);
			}
			else
			{
				bRefraction = Field.Value.bBool;
				if (bInspect && !bHideScene) SetComponentTickEnabled(true);
				RefreshPreview();
			}
			UpdatePlasma();
		}
		else if (Field.Key == TEXT("front"))
		{
			DegreesPerSecond = 0;
			SetPreviewRotation(VaCuusVault::Front);
		}
	}
}

void UVaCuusVaultPreview::CaptureEffectOutputs()
{
	check(IsInGameThread());
	if (!ParticleField || !GetPreviewCameraComponent()->ShowFlags.Refraction) return;

	// Same particles, camera and simulation time. Only the sprite renderers write this
	// target. The level, studio meshes, lights and HUD are absent from this pass.
	const auto* Camera = GetPreviewCameraComponent();
	ParticleField->FOVAngle = Camera->FOVAngle;
	ParticleField->ClearShowOnlyComponents();
	for (auto* FX : {Wave.Get(), Burst.Get(), Sparks.Get(), Fountain.Get()})
	{
		if (FX && Camera->ShowOnlyComponents.Contains(FX)) ParticleField->ShowOnlyComponent(FX);
	}
	ParticleField->CaptureScene();
}

void UVaCuusVaultPreview::UpdatePlasma()
{
	const float Energy = bOpen ? FMath::SmoothStep(.35f, .9f, Age) * (1.f - FMath::SmoothStep(4.f, 5.f, Age)) : 0.f;
	if (Shell) Shell->SetVectorParameterValue(TEXT("VaultPhase"), FLinearColor(bPlasma ? Energy : 0.f, 0, Age));
	const float Strength = bRefraction && bEffects && !bHideScene ? Energy : 0.f;
	if (auto* Camera = GetPreviewCameraComponent()) Camera->ShowFlags.SetRefraction(Strength > 0);
	if (Ripple) Ripple->SetVectorParameterValue(TEXT("VaultPhase"), FLinearColor(2, Strength, Age - VaCuusVault::WaveTime));
	if (Mist) Mist->SetVectorParameterValue(TEXT("VaultPhase"), FLinearColor(0, Strength, Age));
	if (Embers) Embers->SetVectorParameterValue(TEXT("VaultPhase"), FLinearColor(1, Strength, Age));
	if (!Lens) return;

	// Only the studio light follows the crystal. The particles supply the distortion.
	const FVector P = ItemRotation.RotateVector(GetPreviewEquipment(TEXT("prize"))->GetRelativeLocation());
	if (Glint)
	{
		Glint->SetRelativeLocation(P + FVector(-12, 0, 7));
		Glint->SetLightColor(FLinearColor(.45f + .17f * FMath::Sin(2.f * Age), .38f, 1.f));
		Glint->SetIntensity(bPlasma ? Energy * 4.f : 0.f);
	}
	Lens->SetVectorParameterValue(TEXT("VaultPhase"), FLinearColor(0, Strength, Age));
}

bool UVaCuusVaultPreview::AdvancePreviewPose(float Seconds)
{
	using namespace VaCuusVault;
	// A capture made before the editor finishes the vertex material can
	// otherwise leave a black silhouette in the idle target until first input.
	if (Entrance < .55f)
	{
		auto* Chest = GetPreviewEquipment(TEXT("chest"));
		UMaterialInterface* Material = Chest ? Chest->GetMaterial(0) : nullptr;
		if (Material && Material->IsCompiling()) return true;
		Entrance += Seconds;
		const float Ease = FMath::SmoothStep(0.f, .55f, Entrance);
		SetPreviewCamera(.82f + .11f * Ease, FVector2D(0, 4 - 8 * Ease));
	}
	const bool bRelighting = LightBlend < 1.f;
	if (bRelighting) FadeLight(Seconds);
	if (!bOpen || Age >= FinishTime) return bRelighting;
	if (bInspect && Age >= HoldTime)
	{
		// Redraw the paused frame on demand without touching the Niagara simulation.
		SetComponentTickEnabled(!bHideScene && LightBlend < 1.f);
		return bRelighting;
	}
	const float Previous = Age;
	Age = bInspect ? FMath::Min(Age + Seconds, HoldTime) : Age + Seconds;
	const float Opening = FMath::SmoothStep(.04f, .68f, Age);
	const FQuat Lid = FRotator(-108.f * Opening, 0, 0).Quaternion();
	GetPreviewEquipment(TEXT("lid"))->SetRelativeTransform(FTransform(Lid, Hinge - Lid.RotateVector(Hinge)));
	const auto Fire = [&](UFXSystemComponent* FX, float At, FVector2D Anchor)
	{
		if (bEffects && FX && Previous < At && Age >= At && BindPreviewEffect(FX, INDEX_NONE, Anchor))
		{
			// Bindings are positioned on the next tick. World-space particles
			// need the correct origin before the first simulation step.
			FX->SetRelativeLocation(FVector(0, CameraOffset.X + (Anchor.X - .5) * 200 / CameraZoom,
				CameraOffset.Y + (.5 - Anchor.Y) * 200 / CameraZoom));
			FX->SetVisibility(true);
			FX->Activate(true);
		}
	};
	Fire(Wave.Get(), WaveTime, FVector2D(.405, .282));
	Fire(Burst.Get(), BurstTime, FVector2D(.5, .54));
	Fire(Sparks.Get(), SparkTime, FVector2D(.46, .32));
	Fire(Fountain.Get(), .58f, FVector2D(.50, .51));
	if (Previous < SparkTime && Age >= SparkTime && VaultView.IsValid())
	{
		if (const auto* Thread = FVaCuusModule::Get().GetUIThread(); Thread && Thread->HasScriptHost())
		{
			VaultView->CallJs(TEXT("vacuus.showRelic"), {});
		}
	}
	if (Age >= BurstTime)
	{
		auto* Prize = GetPreviewEquipment(TEXT("prize"));
		const float Rise = FMath::SmoothStep(BurstTime, 1.18f, Age);
		const float Settle = FMath::SmoothStep(1.18f, 1.65f, Age);
		const float Turn = FMath::SmoothStep(BurstTime, FinishTime, Age);
		Prize->SetRelativeTransform(FTransform(FRotator(0, 450 * Turn, 0),
			FVector(-14, 0, -22 + 72 * Rise - 6 * Settle), FVector(.1 + .9 * Rise)));
		Prize->SetVisibility(true);
		if (auto* Glass = GetPreviewEquipment(TEXT("glass")))
		{
			Glass->SetRelativeLocation(Prize->GetRelativeLocation());
			Glass->SetRelativeScale3D(FVector((Shell ? .765f : .60f) * Rise));
			Glass->SetVisibility(Rise > .1f);
		}
	}
	UpdatePlasma();
	if (bInspect && Age >= HoldTime)
	{
		SetHeld(true);
		if (LightBlend < 1.f && !bHideScene) SetComponentTickEnabled(true);
	}
	if (Age >= FinishTime)
	{
		StopBurst();
		if (VaultView.IsValid())
		{
			if (const auto* Thread = FVaCuusModule::Get().GetUIThread(); Thread && Thread->HasScriptHost())
			{
				VaultView->CallJs(TEXT("vacuus.vaultSettled"), {});
			}
		}
	}
	return true;
}
