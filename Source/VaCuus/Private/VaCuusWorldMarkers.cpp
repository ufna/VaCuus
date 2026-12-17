// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusWorldMarkers.h"

#include "CollisionQueryParams.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "SceneView.h"
#include "UnrealClient.h"
#include "VaCuusView.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(VaCuusWorldMarkers)

namespace VaCuusMarkers
{
static bool Resolve(const FVaCuusMarkerTarget& Target, const APlayerController* Player, FVector& Point, AActor*& Owner)
{
	if (!Target.bEnabled || Target.Position.ContainsNaN() || !FMath::IsFinite(Target.MaxDistanceMeters)) return false;
	Point = Target.Position;
	if (Target.Anchor == EVaCuusMarkerAnchor::WorldPoint) return true;
	if (!Player || !Player->GetWorld()) return false;
	USceneComponent* Component = nullptr;
	if (Target.Anchor == EVaCuusMarkerAnchor::Component)
	{
		Component = Target.Component;
		if (!IsValid(Component) || !Component->IsRegistered() || !Component->IsVisible() ||
			(!Target.Socket.IsNone() && !Component->DoesSocketExist(Target.Socket)))
		{
			return false;
		}
		Owner = Component->GetOwner();
	}
	else
	{
		Owner = Target.Actor;
	}
	if (!IsValid(Owner) || Owner->IsActorBeingDestroyed() || Owner->GetWorld() != Player->GetWorld() ||
		Owner->IsHidden() || Player->HiddenActors.Contains(Owner) || (Target.bHideSelf && Owner == Player->GetPawn()))
	{
		return false;
	}
	if (!Component) Component = Owner->GetRootComponent();
	if (!IsValid(Component)) return false;
	if (const auto* Primitive = Cast<UPrimitiveComponent>(Component))
	{
		if (Player->HiddenPrimitiveComponents.Contains(Primitive)) return false;
	}
	Point += Target.Anchor == EVaCuusMarkerAnchor::Component && !Target.Socket.IsNone()
		? Component->GetSocketLocation(Target.Socket) : Component->GetComponentLocation();
	return !Point.ContainsNaN();
}

static bool Occluded(APlayerController* Player, AActor* Owner, const FVector& Origin, const FVector& Point, ECollisionChannel Channel)
{
	if (!Player || !Player->GetWorld() || Channel >= ECC_MAX) return true;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(VaCuusMarkerVisibility), false);
	if (Owner) Query.AddIgnoredActor(Owner);
	if (APawn* Pawn = Player->GetPawn()) Query.AddIgnoredActor(Pawn);
	if (AActor* Camera = Player->GetViewTarget()) Query.AddIgnoredActor(Camera);
	return Player->GetWorld()->LineTraceTestByChannel(Origin, Point, Channel, Query);
}
}

bool UVaCuusWorldMarkers::ProjectWorldMarkers(APlayerController* Player, const TArray<FVaCuusMarkerTarget>& Targets,
	const FVaCuusMarkerOptions& Options, FVaCuusMarkerFrame& Frame)
{
	check(IsInGameThread());
	const ULocalPlayer* Local = IsValid(Player) ? Player->GetLocalPlayer() : nullptr;
	FViewport* Viewport = Local && Local->ViewportClient ? Local->ViewportClient->Viewport : nullptr;
	FSceneViewProjectionData Camera;
	if (!Viewport || !Local->GetProjectionData(Viewport, Camera))
	{
		Frame = {};
		return false;
	}
	// LocalPlayer.cpp:1148-1166 adds the viewport's initial position to both split-screen rects.
	const FIntPoint Start = Viewport->GetInitialPositionXY();
	return ProjectWithCamera(Camera, FIntRect(Start, Start + Viewport->GetSizeXY()), Player, Targets, Options, Frame);
}

bool UVaCuusWorldMarkers::ProjectWithCamera(const FSceneViewProjectionData& Camera, const FIntRect& Viewport,
	APlayerController* Player, TConstArrayView<FVaCuusMarkerTarget> Targets, const FVaCuusMarkerOptions& Options,
	FVaCuusMarkerFrame& Frame)
{
	check(IsInGameThread());
	const FIntRect& Canvas = Options.bFullViewport ? Viewport : Camera.GetViewRect();
	const FIntRect& Image = Camera.GetConstrainedViewRect();
	const FVector2D Half = FVector2D(Image.Size()) * .5;
	const FVector2D Inset = Options.EdgePadding;
	const FVector2D Limit = Half - Inset;
	if (!Camera.IsValidViewRectangle() || Canvas.Width() <= 0 || Canvas.Height() <= 0 ||
		Image.Min.X < Canvas.Min.X || Image.Min.Y < Canvas.Min.Y || Image.Max.X > Canvas.Max.X || Image.Max.Y > Canvas.Max.Y ||
		Inset.ContainsNaN() || Inset.X < 0 || Inset.Y < 0 || Limit.X <= 0 || Limit.Y <= 0 || Camera.ViewOrigin.ContainsNaN())
	{
		Frame = {};
		return false;
	}

	Player = IsValid(Player) ? Player : nullptr;
	const UWorld* World = Player ? Player->GetWorld() : nullptr;
	const AWorldSettings* WorldSettings = World ? World->GetWorldSettings() : nullptr;
	const double UnitsPerMeter = WorldSettings && WorldSettings->WorldToMeters > 0.f ? WorldSettings->WorldToMeters : 100.;
	const FVector2D Center = FVector2D(Image.Min - Canvas.Min) + Half;
	const FMatrix ViewProjection = Camera.ComputeViewProjectionMatrix();
	Frame.Width = Canvas.Width();
	Frame.Height = Canvas.Height();
	Frame.Markers.Reset(Targets.Num());
	TSet<FString> Seen;
	Seen.Reserve(Targets.Num());
	for (const FVaCuusMarkerTarget& Target : Targets)
	{
		bool bDuplicate = false;
		Seen.Add(Target.Id, &bDuplicate);
		if (bDuplicate || Target.Id.IsEmpty())
		{
			Frame = {};
			return false;
		}
		FVaCuusScreenMarker& Row = Frame.Markers.AddDefaulted_GetRef();
		Row.Id = Target.Id;
		FVector Point;
		AActor* Owner = nullptr;
		if (!VaCuusMarkers::Resolve(Target, Player, Point, Owner)) continue;
		const FVector Relative = Point - Camera.ViewOrigin;
		const double Distance = Relative.Size() / UnitsPerMeter;
		if (!FMath::IsFinite(Distance) || Distance <= UE_SMALL_NUMBER || Distance > MAX_flt ||
			(Target.MaxDistanceMeters > 0.f && Distance > Target.MaxDistanceMeters)) continue;

		const FVector4 Clip = ViewProjection.TransformFVector4(FVector4(Point, 1.));
		if (Clip.ContainsNaN()) continue;
		const bool bBehind = Camera.IsPerspectiveProjection() ? Clip.W <= UE_SMALL_NUMBER :
			Camera.ViewRotationMatrix.TransformVector(Relative).Z <= 0.;
		// UE's CPU projection uses reversed depth (SceneView.h:60-61). Near/far
		// clipping a point in front must not turn it into a marker behind the player.
		if (!bBehind && (Clip.Z < 0. || Clip.Z > Clip.W)) continue;

		// Clip XY still points towards the target behind the camera. Dividing by
		// signed W first would mirror both axes and break down on the camera plane.
		FVector2D Direction(Clip.X * Half.X, -Clip.Y * Half.Y);
		if (Direction.ContainsNaN()) continue;
		if (bBehind && Direction.IsNearlyZero()) Direction = FVector2D(0., 1.);
		const double Edge = FMath::Max(FMath::Abs(Direction.X) / Limit.X, FMath::Abs(Direction.Y) / Limit.Y);
		const bool bOffscreen = bBehind || Edge > Clip.W;
		if ((bOffscreen && !Target.bShowOffscreen) || (bBehind && !Target.bShowBehind)) continue;
		if (Target.bTestOcclusion && VaCuusMarkers::Occluded(Player, Owner, Camera.ViewOrigin, Point, Options.OcclusionChannel)) continue;

		const FVector2D Position = Center + Direction / (bOffscreen ? Edge : Clip.W);
		Row.X = static_cast<float>(Position.X);
		Row.Y = static_cast<float>(Position.Y);
		Row.Angle = Direction.IsNearlyZero() ? 0.f : static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Direction.Y, Direction.X)));
		Row.Distance = static_cast<float>(Distance);
		Row.Label = Target.Label.ToString();
		Row.Behind = bBehind;
		Row.Offscreen = bOffscreen;
		Row.Visible = true;
	}
	return true;
}

bool UVaCuusWorldMarkers::UpdateWorldMarkers(UVaCuusView* View, APlayerController* Player,
	const TArray<FVaCuusMarkerTarget>& Targets, const FVaCuusMarkerOptions& Options, const FString& ModelName)
{
	check(IsInGameThread());
	if (!IsValid(View) || !View->IsViewValid()) return false;
	FVaCuusMarkerFrame Frame;
	const bool bReady = ProjectWorldMarkers(Player, Targets, Options, Frame);
	// A controller can disappear during travel. Publish the empty frame as well
	// so a network client's previous nameplates cannot linger in a reused HUD.
	return View->BindOrUpdateModel(ModelName, FVaCuusMarkerFrame::StaticStruct(), &Frame) && bReady;
}
