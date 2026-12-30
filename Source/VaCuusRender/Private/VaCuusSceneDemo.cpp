// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusScenePreviewComponent.h"

#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

#if !UE_BUILD_SHIPPING
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "UObject/Package.h"
#endif

namespace VaCuusM1HUD
{
#if !UE_BUILD_SHIPPING
/** Vertex colors model light trapped in the facets, independent of the current level's lighting. */
static UStaticMesh* BuildCrystal()
{
	auto* Surface = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Engine/EngineDebugMaterials/VertexColorViewMode_ColorOnly.VertexColorViewMode_ColorOnly"));
	if (!Surface)
	{
		return nullptr;
	}

	FMeshDescription Geometry;
	FStaticMeshAttributes Attributes(Geometry);
	Attributes.Register();
	const FPolygonGroupID Group = Geometry.CreatePolygonGroup();
	const FName Slot(TEXT("Ice"));
	Attributes.GetPolygonGroupMaterialSlotNames()[Group] = Slot;
	auto UVs = Attributes.GetVertexInstanceUVs();
	UVs.SetNumChannels(1);

	// Each facet needs separate color endpoints and a hard normal. Unreal's
	// fast build converts linear colors to sRGB bytes (StaticMesh.cpp:9235-9251).
	const auto Face = [&](FVector3f A, FVector3f B, FVector3f C, uint32 TintA, uint32 TintB, uint32 TintC)
	{
		const FVector3f Normal = FVector3f::CrossProduct(C - A, B - A).GetSafeNormal();
		const FVector3f Tangent = (B - A).GetSafeNormal();
		const auto Point = [&](FVector3f Position, uint32 RGB, FVector2f UV)
		{
			const FVertexID Vertex = Geometry.CreateVertex();
			Attributes.GetVertexPositions()[Vertex] = Position;
			const FVertexInstanceID Corner = Geometry.CreateVertexInstance(Vertex);
			Attributes.GetVertexInstanceNormals()[Corner] = Normal;
			Attributes.GetVertexInstanceTangents()[Corner] = Tangent;
			Attributes.GetVertexInstanceBinormalSigns()[Corner] = 1.f;
			const FLinearColor Color = FLinearColor::FromSRGBColor(FColor(uint8(RGB >> 16), uint8(RGB >> 8), uint8(RGB)));
			Attributes.GetVertexInstanceColors()[Corner] = FVector4f(Color.R, Color.G, Color.B, 1.f);
			UVs.Set(Corner, 0, UV);
			return Corner;
		};
		FVertexInstanceID Corners[] = {Point(A, TintA, FVector2f(0, 0)), Point(B, TintB, FVector2f(1, 0)),
			Point(C, TintC, FVector2f(0, 1))};
		Geometry.CreateTriangle(Group, Corners);
	};
	const auto Shard = [&](FVector3f Center, float Height, float Radius, float Tilt, float Offset)
	{
		const FQuat4f Orientation(FVector3f(1, 0, 0), Tilt);
		const auto Place = [&](float X, float Y, float Z)
		{
			return Center + Orientation.RotateVector(FVector3f(X * Radius, Y * Radius, Z * Height));
		};
		const auto Ring = [&](int32 I, float Z, float R, float Twist)
		{
			const float Angle = I * (UE_PI / 4.f) + Offset + Twist;
			return Place(R * FMath::Cos(Angle), R * FMath::Sin(Angle), Z);
		};
		const FVector3f Top = Place(-0.15f, 0.06f, 1);
		const FVector3f Bottom = Place(0.12f, -0.07f, -1);
		constexpr uint32 Ice[] = {0x0457ee, 0x47eaff, 0x218bfc, 0x0846d1, 0x5cfaff, 0x0676ed, 0x2ca7ff, 0x3764f8};
		constexpr uint32 Blue[] = {0x060c7d, 0x077ed6, 0x140567, 0x124ce5, 0x071259, 0x4038ec, 0x06228b, 0x071992};
		for (int32 I = 0; I < 8; ++I)
		{
			const int32 J = (I + 1) % 8;
			const auto A = Ring(I, 0.52f, 0.74f, 0);
			const auto B = Ring(J, 0.52f, 0.74f, 0);
			const auto C = Ring(I, -0.18f, 1, 0.26f);
			const auto D = Ring(J, -0.18f, 1, 0.26f);
			const auto E = Ring(I, -0.46f, 0.76f, -0.04f);
			const auto F = Ring(J, -0.46f, 0.76f, -0.04f);
			Face(Top, B, A, 0xe9ffff, Ice[I], Ice[J]);
			Face(A, B, C, Ice[J], 0xb9ffff, Blue[I]);
			Face(B, D, C, Ice[I], Blue[J], Ice[J]);
			Face(C, D, E, Blue[I], Ice[I], 0x4133ed);
			Face(D, F, E, 0x44faff, Blue[I], Ice[J]);
			Face(E, F, Bottom, Blue[I], Ice[J], 0x66fcff);
		}
	};

	Shard(FVector3f(0, 0, 2), 87, 38, .08f, .22f);
	Shard(FVector3f(0, -31, -15), 51, 15, .55f, .3f);
	Shard(FVector3f(12, 31, -26), 41, 17, -.64f, 0);
	Shard(FVector3f(-30, 8, -23), 37, 14, -.18f, .2f);
	Shard(FVector3f(42, -31, 39), 12, 5, -.43f, 0);
	Shard(FVector3f(-16, 51, 31), 10, 4, -.57f, 0);
	Shard(FVector3f(-42, -31, 58), 8, 4, .31f, .47f);

	auto* Mesh = NewObject<UStaticMesh>(GetTransientPackage(), NAME_None, RF_Transient);
	Mesh->GetStaticMaterials().Add(FStaticMaterial(Surface, Slot));
	UStaticMesh::FBuildMeshDescriptionsParams Build;
	Build.bFastBuild = true;
	Build.bMarkPackageDirty = false;
	Build.bCommitMeshDescription = false;
	return Mesh->BuildFromMeshDescriptions({&Geometry}, Build) ? Mesh : nullptr;
}
#endif

AActor* SpawnSceneDemo(UWorld* World, UVaCuusView* View)
{
#if UE_BUILD_SHIPPING
	return nullptr;
#else
	UStaticMesh* Crystal = BuildCrystal();
	if (!World || !View || !Crystal)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	AActor* Owner = World->SpawnActor<AActor>(Params);
	if (!Owner)
	{
		return nullptr;
	}

	auto* Preview = NewObject<UVaCuusScenePreviewComponent>(Owner);
	Owner->SetRootComponent(Preview);
	Preview->SetWorldLocation(FVector(0, 0, 75000));
	Preview->StudioLighting.bUseSoftboxes = false; // Vertex-colour preview.
	Preview->RegisterComponent();
	Preview->SetPreviewMesh(Crystal);
	Preview->SetPreviewRotation(FRotator(8, 12, -9));
	Preview->DegreesPerSecond = 24;
	if (!Preview->StartPreview(TEXT("vacuus-crystal"), FIntPoint(640, 640)))
	{
		Owner->Destroy();
		return nullptr;
	}
	Preview->BindPreviewImage(View, 42, TEXT("inspect"));
	return Owner;
#endif
}
} // namespace VaCuusM1HUD
