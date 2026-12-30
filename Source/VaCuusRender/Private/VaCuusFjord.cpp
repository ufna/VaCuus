// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusFjord.h"

#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

#if WITH_EDITOR
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "MeshDescription.h"
#include "MeshUVChannelInfo.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(VaCuusFjord)

namespace VaCuusFjord
{
#if WITH_EDITOR
// Metres, facing +X. One rigid mesh keeps component registration cost
// independent of the number of roof tiles, evergreens and windows.
struct FIsland
{
	FMeshDescription Geometry;
	FStaticMeshAttributes Attributes{Geometry};
	FPolygonGroupID Group;
	FRandomStream Random{2049};
	static constexpr uint32 Snow = 0xe7f5ff, Slate = 0x263552, Timber = 0x572d27;
	static constexpr uint32 Gold = 0xf3a44c, Window = 0xffba57, Tile = 0xac3434;

	FIsland()
	{
		Attributes.Register();
		Group = Geometry.CreatePolygonGroup();
		Attributes.GetPolygonGroupMaterialSlotNames()[Group] = FName(TEXT("Fjord"));
		Attributes.GetVertexInstanceUVs().SetNumChannels(1);
	}

	void Tri(FVector A, FVector B, FVector C, uint32 Paint, float Kind = 0)
	{
		const FVector3f N = FVector3f((C - A) ^ (B - A)).GetSafeNormal();
		if (N.IsNearlyZero()) return;
		const FVector3f T = FVector3f(B - A).GetSafeNormal();
		const auto Color = FLinearColor::FromSRGBColor(FColor(Paint | 0xff000000u));
		auto Corner = [&](FVector P)
		{
			const auto V = Geometry.CreateVertex();
			Attributes.GetVertexPositions()[V] = FVector3f(P * 100.);
			const auto I = Geometry.CreateVertexInstance(V);
			Attributes.GetVertexInstanceNormals()[I] = N;
			Attributes.GetVertexInstanceTangents()[I] = T;
			Attributes.GetVertexInstanceBinormalSigns()[I] = 1;
			Attributes.GetVertexInstanceColors()[I] = FVector4f(Color.R, Color.G, Color.B, 1);
			Attributes.GetVertexInstanceUVs().Set(I, 0, FVector2f(Kind, 0));
			return I;
		};
		const FVertexInstanceID Corners[] = {Corner(A), Corner(B), Corner(C)};
		Geometry.CreateTriangle(Group, Corners);
	}

	void Quad(FVector A, FVector B, FVector C, FVector D, uint32 Paint, float Kind = 0)
	{
		Tri(A, B, C, Paint, Kind);
		Tri(C, D, A, Paint, Kind);
	}

	// Counterclockwise rings viewed from above. Each pair can be offset to
	// form a leaning spire, a battered wall or an irregular snow line.
	using FRing = TArray<FVector, TInlineAllocator<24>>;
	FRing Ring(FVector P, double R, int32 Count, double Jagged = 0, double Aspect = 1)
	{
		FRing Points;
		for (int32 I = 0; I < Count; ++I)
		{
			const double Angle = (I + .5) * 2 * UE_DOUBLE_PI / Count;
			const double Radius = R * (1 + Jagged * Random.FRandRange(-.32f, .32f));
			Points.Add(P + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius * Aspect,
								   Jagged * Radius * Random.FRandRange(-.18f, .18f)));
		}
		return Points;
	}

	void Join(const FRing& Base, const FRing& Tip, uint32 Color, float Kind = 0)
	{
		for (int32 I = 0; I < Base.Num(); ++I)
		{
			const int32 J = (I + 1) % Base.Num();
			Quad(Base[I], Tip[I], Tip[J], Base[J], Color, Kind);
		}
	}

	void Spire(FVector P, double R, double Top, double H, uint32 Color, int32 N = 8, float Kind = 0)
	{
		const FVector Cap = P + FVector(0, 0, H);
		const auto End = Ring(Cap, Top, N);
		Join(Ring(P, R, N), End, Color, Kind);
		if (Top > 0)
			for (int32 I = 1; I < N - 1; ++I) Tri(End[0], End[I + 1], End[I], Color, Kind);
	}

	void Box(FVector Base, double X, double Y, double H, uint32 Color, float Kind = 0)
	{
		const FVector D(0, 0, H);
		const FVector A = Base + FVector(-X, -Y, 0), B = Base + FVector(X, -Y, 0);
		const FVector C = Base + FVector(X, Y, 0), E = Base + FVector(-X, Y, 0);
		Quad(A, A + D, B + D, B, Color, Kind);
		Quad(B, B + D, C + D, C, Color, Kind);
		Quad(C, C + D, E + D, E, Color, Kind);
		Quad(E, E + D, A + D, A, Color, Kind);
		Quad(A + D, E + D, C + D, B + D, Color, Kind);
	}

	void Pine(FVector P, double H)
	{
		Spire(P - FVector(0, 0, 2), .038 * H, .015 * H, H * .45 + 2, Timber, 5);
		for (int32 I = 0; I < 4; ++I)
		{
			const FVector Root = P + FVector(0, 0, (.145 + .176 * I) * H);
			const double R = (.225 - .038 * I) * H;
			const auto Peak = Ring(Root + FVector(0, 0, .36 * H), 0, 12);
			auto Boughs = Ring(Root, R, 12);
			for (int32 J = 0; J < 12; ++J)
			{
				if (J % 2) Boughs[J] = FMath::Lerp(Boughs[J], Root, .34) + FVector(0, 0, .07 * H);
			}
			Join(Boughs, Peak, I == 0 ? 0x143647 : 0x185160);
			for (FVector& B : Boughs) B = FMath::Lerp(B, Root, .08) + FVector(0, 0, .044 * H);
			Join(Boughs, Ring(Root + FVector(0, 0, .397 * H), 0, 12), 0xaed1df);
		}
	}

	void Crag(FVector P, double R, double H, bool bMountain)
	{
		const int32 N = bMountain ? 11 : 14;
		const FVector Summit = P + FVector(Random.FRandRange(-.35f, .2f) * R, .19 * R, H);
		const auto Base = Ring(P - FVector(0, 0, 2), R, N, 1);
		const auto Mid = Ring(FMath::Lerp(P, Summit, .48), R * (bMountain ? .53 : .91), N, .87);
		const auto Edge = Ring(FMath::Lerp(P, Summit, .79), R * (bMountain ? .27 : .84), N, .83);
		const auto Top = Ring(Summit, bMountain ? R * .04 : R * .81, N, bMountain ? .8 : .1);
		Join(Base, Mid, 0x293853);
		Join(Mid, Edge, bMountain ? 0x516282 : 0x425573);
		Join(Edge, Top, bMountain ? Snow : 0x667a8a);
		for (int32 I = 0; I < N; ++I)
		{
			const int32 J = (I + 1) % N;
			Tri(Summit, Top[J], Top[I], Snow);
			if (bMountain)
			{
				const FVector Drift = FMath::Lerp((Mid[I] + Mid[J]) * .5, Edge[I], Random.FRandRange(.05f, .85f));
				Tri(Edge[I], Edge[J], Drift + FVector(-.8, 0, 2), 0xc0dfec);
			}
		}
	}

	void Keep(FVector P, double R, double H)
	{
		const FVector Roof = P + FVector(0, 0, H);
		Spire(P, R * 1.1, R, H, 0x977967);
		Spire(P, R * 1.24, R * 1.19, H * .18, Slate);
		for (double Z : {.52, .81, .95}) Spire(P + FVector(0, 0, H * Z), R * 1.11, R * 1.14, .36, Timber);
		for (double Z : {.29, .64})
		{
			for (int K = -2; K <= 2; ++K)
			{
				const double A = K * UE_DOUBLE_PI / 4;
				Box(P + FVector(-R * .94 * FMath::Cos(A), R * .94 * FMath::Sin(A), H * Z), .14 * R, .14 * R, H * .119, Window, 1);
			}
		}
		Spire(Roof, R * 1.35, R * 1.39, .52, Slate);
		Spire(Roof + FVector(0, 0, .5), R * 1.45, .09 * R, 2.4 * R, Tile);
		Spire(Roof + FVector(0, 0, .5 + R * .56), R * 1.16, .09 * R, 1.83 * R, Snow);
		for (double Step : {.24, .5, .75})
		{
			const double Lip = R * (1.55 - Step * 1.38);
			Spire(Roof + FVector(0, 0, .5 + R * 2.35 * Step), Lip, Lip * .95, .17, Step == .24 ? Gold : Slate);
		}
		for (int K = -2; K <= 2; ++K)
		{
			const double A = (K + .5) * UE_DOUBLE_PI / 4;
			Box(P + FVector(-R * FMath::Cos(A), R * FMath::Sin(A), 0), .068 * R, .068 * R, H, Timber);
		}
		Box(P + FVector(-R * 1.1, 0, H * .16), .055 * R, .042 * R, H * .69, Timber);
		Spire(Roof + FVector(0, 0, .5 + R * 2.35), R * .15, 0, R * 1.06, Gold, 6);
		const FVector Flag = Roof + FVector(0, 0, .5 + R * 3.2);
		Tri(Flag, Flag - FVector(0, 0, .88 * R), Flag + FVector(.12, R * 1.67, -R * .36), 0xe83319, 4);
	}

	void Bridge()
	{
		for (int I = 0; I < 7; ++I)
		{
			const FVector Start(75, 5 + I * 8, 0);
			Box(Start, 2.35, 1.24, 10.6, 0x625767);
			Box(Start, 2.48, 1.57, 2, Slate);
			Box(Start + FVector(0, 4, 10.1), 2.6, 4.01, .8, Timber);
			Box(Start + FVector(0, 4, 10.9), 2.65, 4.01, .27, Snow);
			Box(Start + FVector(-2.2, 0, 11.1), .23, .23, 1.65, Timber);
			Box(Start + FVector(-2.2, 0, 12.76), .35, .35, .85, Window, 1);
			Spire(Start + FVector(-2.2, 0, 13.61), .65, .05, .79, Slate, 4);
			for (int K = 0; K < 10; ++K)
			{
				auto Arch = [&](int J)
				{
					const double A = UE_DOUBLE_PI * J / 10;
					return Start + FVector(-2, 4 - 3.1 * FMath::Cos(A), 4.6 + 4.9 * FMath::Sin(A));
				};
				const FVector A = Arch(K), B = Arch(K + 1);
				Quad(A, B, FVector(B.X, B.Y, 10.2), FVector(A.X, A.Y, 10.2), 0x897776);
				const FVector D(4, 0, 0);
				Quad(A, A + D, B + D, B, Slate);
			}
		}
	}

	void BuildLand()
	{
		for (int Layer = 0; Layer < 3; ++Layer)
		{
			for (int I = -7; I <= 7; ++I)
			{
				const double X = 133 + Layer * 85;
				const double H = Random.FRandRange(.19f, .43f) * X;
				Crag(FVector(X, X * (I * .195 + Layer * .09), 0), X * .24, H, true);
			}
		}
		for (int S : {-1, 1})
		{
			for (int J = 0; J < 13; ++J)
			{
				const double X = 24 + J * 8;
				const double Y = S * (22 + .34 * X + 7 * FMath::Sin(.16 * X));
				const double H = Random.FRandRange(3.f, 10.f);
				Crag(FVector(X, Y, 0), 17, H, false);
				for (int I = 0; I < 13; ++I)
				{
					const float Dx = Random.FRandRange(-7.f, 7.f);
					const float Dy = Random.FRandRange(-9.f, 9.f);
					Pine(FVector(X + Dx, Y + Dy, H - 1.6), Random.FRandRange(5.f, 15.f));
				}
			}
		}
		Crag(FVector(78, -3, 0), 22, 10, false);
		Bridge();
		Keep(FVector(84, -5, 7), 5.5, 17);
		Keep(FVector(74, 3, 7), 3.7, 11);
		Keep(FVector(78, -12, 7), 3.2, 12);
		Keep(FVector(76, 23, 5), 3.3, 15);
		for (int K = -2; K <= 2; ++K)
		{
			const FVector Base(61 + K * K * .8, K * 4 - 4, 2);
			Box(Base, 1.7, 2.21, 8.4, 0x59607c);
			Box(Base + FVector(0, 0, 8.4), 1.85, 2.28, .45, Snow);
			Box(Base + FVector(-1.78, 0, 4.4), .15, .24, 1.73, Window, 1);
			for (int I = -1; I <= 1; ++I) Box(Base + FVector(0, 1.4 * I, 8.85), 1.81, .38, .96, Slate);
		}
		for (int I = 0; I < 28; ++I)
			Pine(FVector(Random.FRandRange(62.f, 70.f), Random.FRandRange(-14.f, 6.f), 7.4), Random.FRandRange(3.f, 8.f));
		// Near banks move faster than the peaks in the camera sweep.
		for (int S : {-1, 1})
		{
			Crag(FVector(20, 21 * S, 0), 11, 3.8, false);
			for (int I = 0; I < 8; ++I)
				Pine(FVector(Random.FRandRange(15.f, 24.f), S * Random.FRandRange(17.f, 24.f), 2.8),
					 Random.FRandRange(6.f, 10.f));
		}
	}

	bool Mount(AVaCuusFjord* Owner, UMaterialInterface* Material, bool bShadow)
	{
		auto* Mesh = NewObject<UStaticMesh>(Owner, NAME_None, RF_Transient);
		Mesh->CreateBodySetup();
		Mesh->GetBodySetup()->bNeverNeedsCookedCollisionData = true;
		Mesh->GetStaticMaterials().Emplace_GetRef(Material, FName(TEXT("Fjord"))).UVChannelData = FMeshUVChannelInfo(0);
		UStaticMesh::FBuildMeshDescriptionsParams Params;
		Params.bFastBuild = true;
		Params.bCommitMeshDescription = false;
		Params.bMarkPackageDirty = false;
		if (!Mesh->BuildFromMeshDescriptions({&Geometry}, Params)) return false;
		auto* Component = NewObject<UStaticMeshComponent>(Owner);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetCastShadow(bShadow);
		Component->SetLightingChannels(false, true, false);
		Component->SetStaticMesh(Mesh);
		Component->RegisterComponent();
		return Component->IsRegistered();
	}
};

static UMaterialInstanceDynamic* MakeSurface(AVaCuusFjord* Owner)
{
	auto* M = NewObject<UMaterial>(GetTransientPackage(), NAME_None, RF_Transient);
	M->SetShadingModel(MSM_DefaultLit);
	auto* Fn = NewObject<UMaterialExpressionCustom>(M);
	auto Add = [M](UMaterialExpression* E)
	{
		E->Material = M;
		M->GetExpressionCollection().AddExpression(E);
	};
	Add(Fn);
	Fn->IncludeFilePaths.Add(TEXT("/Plugin/VaCuus/Private/VaCuusFjord.ush"));
	Fn->Inputs.Reset();
	auto Input = [&](FName Name, UMaterialExpression* E)
	{
		Add(E);
		auto& Pin = Fn->Inputs.AddDefaulted_GetRef();
		Pin.InputName = Name;
		Pin.Input.Connect(0, E);
	};
	auto* Phase = NewObject<UMaterialExpressionVectorParameter>(M);
	Phase->ParameterName = TEXT("FjordTime");
	Input(TEXT("Phase"), Phase);
	Input(TEXT("Coords"), NewObject<UMaterialExpressionTextureCoordinate>(M));
	Input(TEXT("Paint"), NewObject<UMaterialExpressionVertexColor>(M));
	Input(TEXT("Pos"), NewObject<UMaterialExpressionWorldPosition>(M));
	Input(TEXT("Eye"), NewObject<UMaterialExpressionCameraPositionWS>(M));
	Fn->OutputType = CMOT_Float3;
	auto& Glow = Fn->AdditionalOutputs.AddDefaulted_GetRef();
	Glow.OutputName = TEXT("Glow");
	Glow.OutputType = CMOT_Float3;
	auto& Gloss = Fn->AdditionalOutputs.AddDefaulted_GetRef();
	Gloss.OutputName = TEXT("Gloss");
	Gloss.OutputType = CMOT_Float1;
	Fn->Code = TEXT("return FjordSurface(Pos*.01,Eye*.01,Paint,Coords.x,Phase,Glow,Gloss);");
	Fn->RebuildOutputs();
	auto* Inputs = M->GetEditorOnlyData();
	Inputs->BaseColor.Connect(0, Fn);
	Inputs->EmissiveColor.Connect(1, Fn);
	Inputs->Specular.Connect(2, Fn);
	M->PreEditChange(nullptr);
	M->PostEditChange();
	M->ForceRecompileForRendering(EMaterialShaderPrecompileMode::Synchronous);
	M->EnsureIsComplete();
	return UMaterialInstanceDynamic::Create(M, Owner);
}
#endif
}

AVaCuusFjord::AVaCuusFjord()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	SetRootComponent(CreateDefaultSubobject<UCameraComponent>(TEXT("FjordCamera")));
}

bool AVaCuusFjord::Build()
{
#if WITH_EDITOR
	check(IsInGameThread());
	auto* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->IsLocalController() || !FApp::CanEverRender() || GUsingNullRHI) return false;
	auto* Camera = CastChecked<UCameraComponent>(GetRootComponent());
	Camera->SetFieldOfView(74.f);
	Camera->bConstrainAspectRatio = false;
	auto& Settings = Camera->PostProcessSettings;
	Settings.bOverride_AutoExposureMethod = true;
	Settings.AutoExposureMethod = AEM_Manual;
	Settings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	Settings.AutoExposureApplyPhysicalCameraExposure = false;
	Settings.bOverride_AutoExposureBias = true;
	Settings.AutoExposureBias = 0.f;
	Settings.bOverride_BloomIntensity = true;
	Settings.BloomIntensity = .52f;
	Settings.bOverride_MotionBlurAmount = true;
	Settings.MotionBlurAmount = 0.f;

	Surface = VaCuusFjord::MakeSurface(this);
	VaCuusFjord::FIsland Land;
	Land.BuildLand();
	if (!Land.Mount(this, Surface, true)) return false;
	VaCuusFjord::FIsland Lake;
	Lake.Quad({-50, -420, 0}, {-50, 420, 0}, {430, 420, 0}, {430, -420, 0}, 0, 2);
	Lake.Quad({450, -950, -490}, {450, 950, -490}, {450, 950, 740}, {450, -950, 740}, 0, 3);
	if (!Lake.Mount(this, Surface, false)) return false;
	Sun = NewObject<UDirectionalLightComponent>(this);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetLightingChannels(false, true, false);
	Sun->SetCastShadows(true);
	Sun->RegisterComponent();
	Player = PC;
	PreviousTarget = PC->GetViewTarget();
	UpdateScene(0.f);
	PC->SetViewTarget(this);
	return true;
#else
	return false;
#endif
}

void AVaCuusFjord::SetNight(bool bNight)
{
	check(IsInGameThread());
	TargetDusk = bNight ? 1.f : 0.f;
}

void AVaCuusFjord::SetMoving(bool bMoving)
{
	check(IsInGameThread());
	bTravel = bMoving;
}

void AVaCuusFjord::Tick(float Seconds)
{
	Super::Tick(Seconds);
	if (!Surface || !Sun || (!bTravel && Dusk == TargetDusk)) return;
	UpdateScene(Seconds);
}

void AVaCuusFjord::UpdateScene(float Seconds)
{
	check(IsInGameThread());
	if (bTravel) Time += Seconds;
	Dusk = FMath::FInterpConstantTo(Dusk, TargetDusk, Seconds, .32f);
	const float Night = FMath::SmoothStep(0.f, 1.f, Dusk);
	const double Y = 10. * FMath::Sin(Time * .25);
	const FVector Position(3. * FMath::Sin(Time * .33), Y, 10. + 1.2 * FMath::Cos(Time * .29));
	const FVector Focus(84, -2. + 4. * FMath::Sin(Time * .24), 14.);
	SetActorLocationAndRotation(Position * 100., (Focus - Position).Rotation());
	Surface->SetVectorParameterValue(TEXT("FjordTime"), FLinearColor(Time, Night, 0));
	Sun->SetWorldRotation(FRotator(-34. + Night * 17., 54. + Night * 86., 0));
	Sun->SetLightColor(FMath::Lerp(FLinearColor(1.f, .8f, .59f), FLinearColor(.29f, .49f, 1.f), Night));
	Sun->SetIntensity(FMath::Lerp(4.1f, .45f, Night));
}

void AVaCuusFjord::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Player.IsValid() && !GetWorld()->bIsTearingDown && Player->GetViewTarget() == this)
	{
		Player->SetViewTarget(PreviousTarget.IsValid() ? PreviousTarget.Get() : Player->GetPawn());
	}
	Super::EndPlay(Reason);
}
