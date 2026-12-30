// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusBasecamp.h"

#include "VaCuusBasecampHero.h"
#include "VaCuus.h"
#include "VaCuusUIThread.h"
#include "VaCuusContentPaths.h"
#include "VaCuusView.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

#if !UE_BUILD_SHIPPING || VACUUS_EXPEDITION_BOOT
#include "VaCuusBundleMount.h"
#include "Dom/JsonObject.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "MeshUVChannelInfo.h"
#include "Misc/Base64.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PhysicsEngine/BodySetup.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "StaticMeshAttributes.h"
#include "UObject/Package.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(VaCuusBasecampHero)

namespace VaCuusBasecamp
{
static const FRotator Front(0, -12, 0);

#if !UE_BUILD_SHIPPING || VACUUS_EXPEDITION_BOOT
// Tools/Basecamp/scout.py writes triangle corners in centimetres, with two
// fractional digits. Each corner has three little-endian int16s and linear RGB8.
static UStaticMesh* BuildPart(UMaterialInterface* Material, const TArray<uint8>& Data, int32 Light, bool bPlanarUVs)
{
	FMeshDescription Geometry;
	FStaticMeshAttributes Attributes(Geometry);
	Attributes.Register();
	const FPolygonGroupID Group = Geometry.CreatePolygonGroup();
	const FName Slot(TEXT("Scout"));
	Attributes.GetPolygonGroupMaterialSlotNames()[Group] = Slot;
	auto UVs = Attributes.GetVertexInstanceUVs();
	UVs.SetNumChannels(1);
	const int32 Count = Data.Num() / 9;
	Geometry.ReserveNewVertices(Count);
	Geometry.ReserveNewVertexInstances(Count);
	Geometry.ReserveNewTriangles(Count / 3);
	auto Positions = Attributes.GetVertexPositions();
	auto Normals = Attributes.GetVertexInstanceNormals();
	auto Tangents = Attributes.GetVertexInstanceTangents();
	auto Signs = Attributes.GetVertexInstanceBinormalSigns();
	auto Colors = Attributes.GetVertexInstanceColors();
	const auto Read = [](const uint8* Channel)
	{
		return int16(uint16(Channel[0]) | (uint16(Channel[1]) << 8)) / 100.f;
	};
	for (int32 Index = 0; Index < Count; Index += 3)
	{
		FVector3f P[3];
		for (int32 J = 0; J < 3; ++J)
		{
			const uint8* Point = Data.GetData() + 9 * (Index + J);
			P[J] = FVector3f(Read(Point), Read(Point + 2), Read(Point + 4));
		}
		const FVector3f Normal = FVector3f::CrossProduct(P[2] - P[0], P[1] - P[0]).GetSafeNormal();
		if (Normal.IsNearlyZero())
		{
			continue;
		}
		// Project the same axis onto both triangles of a face. Using the first
		// edge per triangle would turn the wood grain along every diagonal.
		const FVector3f Axis = FMath::Abs(Normal.Y) < .85f ? FVector3f::YAxisVector : FVector3f::XAxisVector;
		const FVector3f Tangent = bPlanarUVs ? (Axis - Normal * (Axis | Normal)).GetSafeNormal() :
			(P[1] - P[0]).GetSafeNormal();
		FVertexInstanceID Corners[3];
		for (int32 J = 0; J < 3; ++J)
		{
			const FVertexID Vertex = Geometry.CreateVertex();
			Positions[Vertex] = P[J];
			const FVertexInstanceID Instance = Geometry.CreateVertexInstance(Vertex);
			Corners[J] = Instance;
			Normals[Instance] = Normal;
			Tangents[Instance] = Tangent;
			Signs[Instance] = 1.f;
			// StaticMesh.cpp:9235-9251 encodes to sRGB bytes during fast build.
			// Undo that encoding here so the shader receives the baked linear light.
			const uint8* RGB = Data.GetData() + 9 * (Index + J) + 6;
			FColor Baked(RGB[0], RGB[1], RGB[2]);
			if (Light != INDEX_NONE)
			{
				// The demo's vertex material is unlit. Bake the same three key
				// directions into the facets for maps without any scene lighting.
				const float Key = FMath::Max(0.f, FVector3f::DotProduct(Normal, FVector3f(-.37f, -.74f, .56f)));
				const float Rim = FMath::Max(0.f, FVector3f::DotProduct(Normal, FVector3f(.15f, .86f, .48f)));
				FLinearColor Gain, Bounce;
				if (Light == 0)
				{
					Gain = FLinearColor(1.0f + .3f * Key, .93f + .2f * Key, .89f + .05f * Key);
					Bounce = FLinearColor(.07f, .032f, .012f) * Key;
				}
				else if (Light == 1)
				{
					Gain = FLinearColor(.96f + .22f * Key, .56f + .26f * Key, 1.08f + .31f * Key);
					Bounce = FLinearColor(.14f, .025f, .22f) * Rim + FLinearColor(.08f, .01f, .055f) * Key;
				}
				else
				{
					Gain = FLinearColor(.35f + .19f * Key, .65f + .48f * Key, 1.f + .37f * Key);
					Bounce = FLinearColor(.01f, .34f, .30f) * Rim + FLinearColor(.01f, .065f, .10f) * Key;
				}
				Baked = (Baked.ReinterpretAsLinear() * Gain + Bounce).ToFColor(false);
			}
			const FLinearColor Color = FLinearColor::FromSRGBColor(Baked);
			Colors[Instance] = FVector4f(Color.R, Color.G, Color.B, 1.f);
			UVs.Set(Instance, 0, bPlanarUVs ? FVector2f(P[J] | Tangent, P[J] | (Normal ^ Tangent)) :
				FVector2f(J == 1 ? 1.f : 0.f, J == 2 ? 1.f : 0.f));
		}
		Geometry.CreateTriangle(Group, Corners);
	}
	if (Geometry.Triangles().Num() == 0)
	{
		return nullptr;
	}
	auto* Mesh = NewObject<UStaticMesh>(GetTransientPackage(), NAME_None, RF_Transient);
	// Fast build reuses an existing body setup (StaticMesh.cpp:9708-9713,10190-10202).
	// These pieces never collide. Skip the editor's attempt to cook triangle
	// collision from their GPU-only index buffers (BodySetup.cpp:424-434).
	Mesh->CreateBodySetup();
	Mesh->GetBodySetup()->bNeverNeedsCookedCollisionData = true;
	// These vertex-colored pieces have no streamed textures. Fast runtime builds
	// still need initialized UV densities (StaticMesh.cpp:5750-5755).
	FStaticMaterial& Surface = Mesh->GetStaticMaterials().Emplace_GetRef(Material, Slot);
	Surface.UVChannelData = FMeshUVChannelInfo(0.f);
	UStaticMesh::FBuildMeshDescriptionsParams Build;
	Build.bFastBuild = true;
	Build.bMarkPackageDirty = false;
	Build.bCommitMeshDescription = false;
	return Mesh->BuildFromMeshDescriptions({&Geometry}, Build) ? Mesh : nullptr;
}

// Cooked demos keep the mesh alongside the document in the mounted UI bundle.
// Only development builds have a loose DevUI tree to fall back to.
static bool ReadMesh(const FString& Path, FString& Source)
{
	if (const auto Lookup = FVaCuusBundleMountTable::GetLookup())
	{
		const FString Key = VaCuusBundleFormat::NormalizePath(Path);
		for (const auto& Mount : Lookup->Mounts)
		{
			if (const FVaCuusBundleEntry* Entry = Mount->FindEntry(Key))
			{
				if (Entry->Size > 1024 * 1024) return false;
				FFileHelper::BufferToString(Source, Mount->Base + Entry->Offset, static_cast<int32>(Entry->Size));
				Mount->ServedOpens.fetch_add(1, std::memory_order_relaxed);
				return true;
			}
		}
	}
#if UE_BUILD_SHIPPING
	return false;
#else
	const FString& Root = VaCuusContentPaths::GetVaCuusDocumentRoot();
	return !Root.IsEmpty() && FFileHelper::LoadFileToString(Source, *(Root / Path));
#endif
}

static bool LoadOutfit(int32 Index, int32 Light, FVaCuusScoutOutfit& Out)
{
	static const TSet<FName> Joints = {TEXT("boots"), TEXT("torso"), TEXT("head"), TEXT("eyes"), TEXT("hair"),
		TEXT("goggles"), TEXT("pack"), TEXT("left"), TEXT("right"), TEXT("scarf"), TEXT("trim")};
	return LoadParts(FString::Printf(TEXT("Basecamp/character/scout-%d.mesh.json"), Index), Joints, Light, Out);
}

bool LoadParts(const FString& Path, const TSet<FName>& Joints, int32 Light, FVaCuusScoutOutfit& Out,
	EMeshProfile Profile)
{
	// The vault packs all hardware into two rigid parts. Keep the smaller
	// per-joint budget for the eleven independently moving scout pieces.
	const int32 MaxFaces = Profile == EMeshProfile::Vault ? 16384 : 4096;
	FString Source;
	TSharedPtr<FJsonObject> Document;
	const TArray<TSharedPtr<FJsonValue>>* Pieces = nullptr;
	FString Format;
	if (!ReadMesh(Path, Source) || Source.Len() > 1024 * 1024 ||
		!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Source), Document) || !Document ||
		!Document->TryGetStringField(TEXT("format"), Format) || Format != TEXT("northbound-1") ||
		!Document->TryGetArrayField(TEXT("pieces"), Pieces) || !Pieces || Pieces->Num() != Joints.Num())
	{
		return false;
	}
	auto* Surface = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Engine/EngineDebugMaterials/VertexColorViewMode_ColorOnly.VertexColorViewMode_ColorOnly"));
	if (!Surface)
	{
		return false;
	}

	FVaCuusScoutOutfit Result;
	Result.Light = Light;
	for (const auto& Piece : *Pieces)
	{
		const TSharedPtr<FJsonObject>* Object = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Pivot = nullptr;
		FString Name, Encoded;
		int32 Faces = 0;
		FVector Anchor = FVector::ZeroVector;
		if (!Piece || !Piece->TryGetObject(Object) || !Object || !Object->IsValid() ||
			!(*Object)->TryGetStringField(TEXT("name"), Name) ||
			Name.Len() > 16 || !(*Object)->TryGetNumberField(TEXT("faces"), Faces) || Faces < 1 || Faces > MaxFaces ||
			!(*Object)->TryGetArrayField(TEXT("pivot"), Pivot) || !Pivot || Pivot->Num() != 3 ||
			!(*Pivot)[0]->TryGetNumber(Anchor.X) || !(*Pivot)[1]->TryGetNumber(Anchor.Y) ||
			!(*Pivot)[2]->TryGetNumber(Anchor.Z) || Anchor.ContainsNaN() || Anchor.GetAbsMax() > 300 ||
			!(*Object)->TryGetStringField(TEXT("vertices"), Encoded))
		{
			return false;
		}

		const FName Joint(*Name);
		TArray<uint8> EncodedData, Data;
		Data.SetNumZeroed(Faces * 27);
		if (!Joints.Contains(Joint) || Result.Pieces.Contains(Joint) || !FBase64::Decode(Encoded, EncodedData) ||
			EncodedData.IsEmpty() || !FCompression::UncompressMemory(NAME_Zlib, Data.GetData(), Data.Num(),
				EncodedData.GetData(), EncodedData.Num()))
		{
			return false;
		}
		UStaticMesh* Mesh = BuildPart(Surface, Data, Light, Profile == EMeshProfile::Vault);
		if (!Mesh)
		{
			return false;
		}
		Result.Pieces.Add(Joint, Mesh);
		Result.Pivots.Add(Joint, Anchor);
	}
	Out = MoveTemp(Result);
	return true;
}
#endif

AActor* SpawnHero(UWorld* World, UVaCuusView* View)
{
#if UE_BUILD_SHIPPING && !VACUUS_EXPEDITION_BOOT
	return nullptr;
#else
	check(IsInGameThread());
	if (!World || !World->IsGameWorld() || !IsValid(View) || !View->IsViewValid())
	{
		return nullptr;
	}
	FActorSpawnParameters Parameters;
	Parameters.ObjectFlags |= RF_Transient;
	AActor* Owner = World->SpawnActor<AActor>(Parameters);
	if (!Owner)
	{
		return nullptr;
	}
	auto* Hero = NewObject<UVaCuusBasecampHero>(Owner);
	Owner->SetRootComponent(Hero);
	Hero->SetWorldLocation(FVector(0, 0, 75000));
	Hero->StudioLighting.bUseSoftboxes = false; // Vertex-colour preview.
	Hero->RegisterComponent();
	if (!Hero->InitializeScout(View))
	{
		Owner->Destroy();
		return nullptr;
	}
	return Owner;
#endif
}
}

bool UVaCuusBasecampHero::InitializeScout(UVaCuusView* View)
{
	MaxFramesPerSecond = 0;
	if (!StartPreview(TEXT("vacuus-scout"), FIntPoint(1024, 1024)))
	{
		return false;
	}
	SetPreviewRotation(VaCuusBasecamp::Front);
	Outfits.SetNum(3);
	if (!SelectOutfit(0))
	{
		return false;
	}
	ScoutView = View;
	BindPreviewImage(View, 73, TEXT("inspect"));
	View->OnLoadCompleted.AddUObject(this, &UVaCuusBasecampHero::OnDocumentLoaded);
	View->OnJsEvent.AddDynamic(this, &UVaCuusBasecampHero::OnScoutEvent);
	return true;
}

void UVaCuusBasecampHero::OnDocumentLoaded(UVaCuusView* View, bool bLoaded)
{
	if (bLoaded && View == ScoutView.Get())
	{
		// Live reload starts a fresh drag accumulator in the new document.
		// Match its zero angle so Front returns to the same pose after a reload.
		SetPreviewRotation(VaCuusBasecamp::Front);
		if (const auto* Thread = FVaCuusModule::Get().GetUIThread(); Thread && Thread->HasScriptHost())
		{
			View->CallJs(TEXT("vacuus.basecampReady"), {});
		}
	}
}

void UVaCuusBasecampHero::OnUnregister()
{
	if (UVaCuusView* View = ScoutView.Get())
	{
		View->OnJsEvent.RemoveDynamic(this, &UVaCuusBasecampHero::OnScoutEvent);
		View->OnLoadCompleted.RemoveAll(this);
	}
	ScoutView.Reset();
	Outfits.Reset();
	Current = INDEX_NONE;
	Super::OnUnregister();
}

void UVaCuusBasecampHero::OnScoutEvent(FName Name, const TArray<FVaCuusJsKeyValue>& Payload)
{
	if (Name != TEXT("outfit"))
	{
		return;
	}
	for (const auto& Field : Payload)
	{
		const double Index = Field.Value.Number;
		if (Field.Key == TEXT("index") && Field.Value.Kind == EVaCuusJsValueKind::Number &&
			Index >= 0 && Index < Outfits.Num() && double(int32(Index)) == Index)
		{
			SelectOutfit(int32(Index));
			return;
		}
	}
}

bool UVaCuusBasecampHero::SelectOutfit(int32 Index, int32 Light)
{
#if UE_BUILD_SHIPPING && !VACUUS_EXPEDITION_BOOT
	return false;
#else
	if (Outfits.IsEmpty()) Outfits.SetNum(3);
	if (!Outfits.IsValidIndex(Index) || !GetPreviewMeshComponent() || Light < INDEX_NONE || Light > 2)
	{
		return false;
	}
	if (Index == Current && Outfits[Index].Light == Light)
	{
		return true;
	}
	auto& Outfit = Outfits[Index];
	if ((Outfit.Pieces.IsEmpty() || Outfit.Light != Light) && !VaCuusBasecamp::LoadOutfit(Index, Light, Outfit))
	{
		return false;
	}
	for (const auto& Piece : Outfit.Pieces)
	{
		if (!SetPreviewEquipment(Piece.Key, Piece.Value, NAME_None, FTransform::Identity))
		{
			return false;
		}
	}
	Current = Index;
	AdvancePreviewPose(0);
	return true;
#endif
}

bool UVaCuusBasecampHero::AdvancePreviewPose(float Seconds)
{
	if (!Outfits.IsValidIndex(Current) || (!bIdleMotion && Seconds > 0))
	{
		return false;
	}

	// Model-space pivots let a packed scarf, goggles and hair inherit the torso
	// motion without changing the rigid meshes when equipment is swapped.
	Time += Seconds;
	const double Breath = FMath::Sin(2.35 * Time);
	const double Breeze = FMath::Sin(3.83 * Time) + .4 * FMath::Sin(5.1 * Time);
	const auto& Pivots = Outfits[Current].Pivots;
	const auto Rotate = [&](FName Slot, FRotator Rotation, double ScaleZ = 1.0)
	{
		const FVector Pivot = Pivots.FindChecked(Slot);
		const FQuat Q = Rotation.Quaternion();
		// In the close three-person formation leave the neighbor's face clear.
		const bool bShortScarf = Outfits[Current].Light != INDEX_NONE && Slot == TEXT("scarf");
		const FVector Scale(1, bShortScarf ? .84 : 1., ScaleZ);
		return FTransform(Q, Pivot - Q.RotateVector(Pivot * Scale), Scale);
	};
	const FTransform BreathPose = Rotate(TEXT("torso"), FRotator(.8 * Breath, 0, 0));
	const FTransform Chest = BreathPose * FTransform(FVector(0, 0, .74 * Breath));
	const FTransform Head = Rotate(TEXT("head"),
		FRotator(-1.2 * Breath, 4.7 * FMath::Sin(Time * .87), 1.8 * FMath::Sin(Time * 1.23))) * Chest;
	const double BlinkPhase = FMath::Fmod(Time, 4.1);
	const double Blink = FMath::Clamp(FMath::Abs(BlinkPhase - 2.82) / .097, .08, 1.);
	const auto Pose = [this](FName Joint, const FTransform& Transform)
	{
		if (auto* Gear = GetPreviewEquipment(Joint))
		{
			Gear->SetRelativeTransform(Transform);
		}
	};
	Pose(TEXT("torso"), Chest);
	Pose(TEXT("left"), Chest);
	Pose(TEXT("right"), Rotate(TEXT("right"), FRotator(2.3 * Breath, 0, 1.2 * Breath)) * Chest);
	Pose(TEXT("pack"), Chest);
	Pose(TEXT("trim"), Rotate(TEXT("trim"), FRotator(0, 0, 4.8 * Breeze)) * Chest);
	Pose(TEXT("head"), Head);
	Pose(TEXT("eyes"), Rotate(TEXT("eyes"), FRotator::ZeroRotator, Blink) * Head);
	Pose(TEXT("goggles"), Head);
	Pose(TEXT("hair"), Rotate(TEXT("hair"), FRotator(0, Breeze * 4, Breath * 3)) * Head);
	Pose(TEXT("scarf"), Rotate(TEXT("scarf"), FRotator(0, Breeze * 5, Breath * 3.2)) * Chest);
	return true;
}
