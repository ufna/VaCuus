// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusVaultPreview.h"

#include "VaCuus.h"
#include "VaCuusBasecampHero.h"
#include "VaCuusUIThread.h"
#include "VaCuusView.h"
#include "VaCuusStyleSet.h"
#if WITH_EDITOR
#include "Materials/Material.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionParticleColor.h"
#include "Materials/MaterialExpressionPixelNormalWS.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "UObject/UObjectHash.h"
#endif
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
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

namespace VaCuusVault
{
static const FRotator Front(13, 30, 0);
static constexpr float BurstTime = .35f;
static constexpr float SparkTime = .97f;
static constexpr float HoldTime = 1.30f;
static constexpr float FinishTime = 5.f;

#if !UE_BUILD_SHIPPING
#if WITH_EDITOR
enum class EPlasmaPass { Shell, Sprite, Lens };

// Author transient graphs so the source distribution does not need binary
// material packages saved with a newer version of the editor than the game.
static UMaterial* MakeMaterial(EPlasmaPass Pass)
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
		if (Pass == EPlasmaPass::Sprite) M->SetUsageByFlag(MATUSAGE_NiagaraSprites, true);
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
		Input(TEXT("Coords"), NewObject<UMaterialExpressionTextureCoordinate>(M));
		if (Pass == EPlasmaPass::Sprite)
		{
			Input(TEXT("Fade"), NewObject<UMaterialExpressionParticleColor>(M), 4);
			Shader->Code = TEXT("return VaultParticle(Coords,Fade,Phase);");
		}
		else
		{
			Input(TEXT("BaseRGB"), NewObject<UMaterialExpressionVertexColor>(M));
			Shader->Code = TEXT("return VaultLens(Coords,BaseRGB,Phase);");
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

	auto* FX = NewObject<UFXSystemComponent>(Parent->GetOwner(), Type, NAME_None, RF_Transient);
	FX->SetupAttachment(Parent);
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

AActor* UVaCuusVaultPreview::Spawn(UWorld* World, UVaCuusView* View)
{
#if UE_BUILD_SHIPPING
	return nullptr;
#else
	check(IsInGameThread());
	if (!World || !World->IsGameWorld() || !IsValid(View) || !View->IsViewValid()) return nullptr;
	FVaCuusScoutOutfit Parts;
	if (!VaCuusBasecamp::LoadParts(TEXT("Features/vault.mesh.json"), {TEXT("chest"), TEXT("lid"), TEXT("prize")},
			INDEX_NONE, Parts)) return nullptr;
	FActorSpawnParameters Parameters;
	Parameters.ObjectFlags |= RF_Transient;
	AActor* Owner = World->SpawnActor<AActor>(Parameters);
	if (!Owner) return nullptr;
	auto* Preview = NewObject<UVaCuusVaultPreview>(Owner);
	Owner->SetRootComponent(Preview);
	Preview->SetWorldLocation(FVector(0, 0, 75000));
	// Enlarge both the camera rig and the subject relative to the stock
	// world-space bursts so their bright cores stay inside the image.
	Preview->SetWorldScale3D(FVector(3.0));
	Preview->RegisterComponent();
	if (!Preview->StartPreview(TEXT("vacuus-vault"), FIntPoint(1024, 1024)))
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
		auto* ParticleMaterial = MakeMaterial(EPlasmaPass::Sprite);
		Preview->Mist = UMaterialInstanceDynamic::Create(ParticleMaterial, Preview);
		Preview->Embers = UMaterialInstanceDynamic::Create(ParticleMaterial, Preview);
		Preview->Shell = UMaterialInstanceDynamic::Create(MakeMaterial(EPlasmaPass::Shell), Preview);
		Preview->Lens = UMaterialInstanceDynamic::Create(MakeMaterial(EPlasmaPass::Lens), Preview);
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
	// The vault uses baked vertex colours. Lighting the entire level again
	// would add shadow, AO and reflection passes without changing the chest.
	auto* Camera = Owner->FindComponentByClass<USceneCaptureComponent2D>();
	TArray<FEngineShowFlagsSetting> Flags = Camera->GetShowFlagSettings();
	for (const TCHAR* Name : {TEXT("DynamicShadows"), TEXT("LumenGlobalIllumination"), TEXT("LumenReflections"),
		TEXT("ScreenSpaceReflections"), TEXT("AmbientOcclusion"), TEXT("DistanceFieldAO"), TEXT("ContactShadows")})
	{
		auto& Setting = Flags.AddDefaulted_GetRef();
		Setting.ShowFlagName = Name;
		Setting.Enabled = false;
	}
	Camera->SetShowFlagSettings(Flags);

	Preview->SetPreviewCamera(.93f, FVector2D(0, -4));
	Preview->Hinge = Parts.Pivots.FindChecked(TEXT("lid"));
	Preview->VaultView = View;
	Preview->SetPreviewRotation(VaCuusVault::Front);
	Preview->BindPreviewImage(View, 47, TEXT("inspect"));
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
	DegreesPerSecond = 0;
	SetPreviewRotation(VaCuusVault::Front);
	bEffects = Burst.IsValid() || Sparks.IsValid() || Fountain.IsValid();
	if (const auto* Thread = FVaCuusModule::Get().GetUIThread(); Thread && Thread->HasScriptHost())
	{
		View->CallJs(TEXT("vacuus.vaultReady"), {FVaCuusJsValue::MakeBool(bEffects), FVaCuusJsValue::MakeBool(Lens != nullptr)});
	}
}

void UVaCuusVaultPreview::OnUnregister()
{
	if (UVaCuusView* View = VaultView.Get())
	{
		View->OnLoadCompleted.RemoveAll(this);
		View->OnJsEvent.RemoveDynamic(this, &UVaCuusVaultPreview::OnVaultEvent);
	}
	VaultView.Reset();
	if (LensStyle) FVaCuusStyleRegistry::UnregisterStyleSet(LensStyle);
	LensStyle = nullptr;
	StopBurst();
	for (auto* FX : {Burst.Get(), Sparks.Get(), Fountain.Get()})
	{
		if (FX) FX->DestroyComponent();
	}
	Fountain.Reset();
	Burst.Reset();
	Sparks.Reset();
	Super::OnUnregister();
}

void UVaCuusVaultPreview::StopBurst()
{
	for (auto* FX : {Burst.Get(), Sparks.Get(), Fountain.Get()})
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
	for (auto* FX : {Burst.Get(), Sparks.Get(), Fountain.Get()})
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

void UVaCuusVaultPreview::OnVaultEvent(FName Name, const TArray<FVaCuusJsKeyValue>& Payload)
{
	if (Name != TEXT("vault") || !GetPreviewTexture()) return;
	for (const auto& Field : Payload)
	{
		if (Field.Value.Kind != EVaCuusJsValueKind::Bool) continue;
		if (Field.Key == TEXT("open"))
		{
			ResetChest();
			bOpen = Field.Value.bBool;
		}
		else if (Field.Key == TEXT("fx"))
		{
			bEffects = Field.Value.bBool && (Burst.IsValid() || Sparks.IsValid() || Fountain.IsValid());
			// While inspecting, keep the same particles paused for A/B comparison.
			if (bInspect)
			{
				for (auto* FX : {Burst.Get(), Sparks.Get(), Fountain.Get()})
				{
					if (FX) FX->SetVisibility(bEffects);
				}
				SetComponentTickEnabled(true);
			}
			else if (!bEffects) StopBurst();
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
			}
			else bRefraction = Field.Value.bBool;
			UpdatePlasma();
		}
		else if (Field.Key == TEXT("front"))
		{
			DegreesPerSecond = 0;
			SetPreviewRotation(VaCuusVault::Front);
		}
	}
}

void UVaCuusVaultPreview::UpdatePlasma()
{
	const float Energy = bOpen ? FMath::SmoothStep(.35f, .9f, Age) * (1.f - FMath::SmoothStep(4.f, 5.f, Age)) : 0.f;
	if (Shell) Shell->SetVectorParameterValue(TEXT("VaultPhase"), FLinearColor(bPlasma ? Energy : 0.f, 0, Age));
	if (Mist) Mist->SetVectorParameterValue(TEXT("VaultPhase"), FLinearColor(0, 0, Age));
	if (Embers) Embers->SetVectorParameterValue(TEXT("VaultPhase"), FLinearColor(1, 0, Age));
	if (!Lens) return;

	// Project the shard into the 1600 x 900 design canvas. The capture has
	// a square 200-unit image plane 300 units from the camera.
	const FVector P = ItemRotation.RotateVector(GetPreviewEquipment(TEXT("prize"))->GetRelativeLocation());
	const float Scale = 880.f * CameraZoom * 1.5f / (300.f + P.X);
	const float Time = bRefraction && !bHideScene && Energy > 0 ? Age : 0.f;
	Lens->SetVectorParameterValue(TEXT("VaultPhase"), FLinearColor(1100 + (P.Y - CameraOffset.X) * Scale,
		415 - (P.Z - CameraOffset.Y) * Scale, Time));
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
	if (!bOpen || Age >= FinishTime) return false;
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
	if (bInspect && Age >= HoldTime) SetHeld(true);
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
