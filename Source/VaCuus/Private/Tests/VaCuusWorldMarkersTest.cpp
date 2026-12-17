// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "VaCuusWorldMarkers.h"

#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Math/PerspectiveMatrix.h"
#include "Misc/ScopeExit.h"
#include "SceneView.h"

namespace VaCuusMarkerTest
{
static FSceneViewProjectionData Camera()
{
	// A second player's 800x600 region with 100-pixel letterbox bars.
	// Use camera space directly, so +Z is forward with one unit of near clip.
	FSceneViewProjectionData Data;
	Data.SetViewRectangle(FIntRect(800, 0, 1600, 600));
	Data.SetConstrainedViewRectangle(FIntRect(800, 100, 1600, 500));
	Data.ProjectionMatrix = FReversedZPerspectiveMatrix(UE_DOUBLE_PI / 4., UE_DOUBLE_PI / 4., 1., 1., 1., 1.);
	return Data;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusMarkersProjectionTest, "VaCuus.Game.Markers.Projection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusMarkersProjectionTest::RunTest(const FString& Parameters)
{
	FSceneViewProjectionData Camera = VaCuusMarkerTest::Camera();
	const FIntRect Full(0, 0, 1600, 600);
	FVaCuusMarkerOptions Options;
	Options.EdgePadding = FVector2D(20, 20);
	TArray<FVaCuusMarkerTarget> Targets;
	auto Point = [&Targets](const TCHAR* Id, FVector Position)
	{
		auto& Target = Targets.AddDefaulted_GetRef();
		Target.Id = Id;
		Target.Anchor = EVaCuusMarkerAnchor::WorldPoint;
		Target.Position = Position;
		Target.bShowOffscreen = true;
		Target.bShowBehind = true;
		return Targets.Num() - 1;
	};
	const int32 Front = Point(TEXT("front"), FVector(0, 0, 100));
	const int32 Diagonal = Point(TEXT("diagonal"), FVector(200, 100, 100));
	const int32 Behind = Point(TEXT("behind"), FVector(40, 0, -100));
	const int32 Rear = Point(TEXT("rear"), FVector(0, 0, -100));
	const int32 Side = Point(TEXT("side"), FVector(-10, 0, 0));
	const int32 Near = Point(TEXT("near"), FVector(0, 0, .5));
	const int32 Distant = Point(TEXT("distant"), FVector(0, 0, 1000));
	Targets[Distant].MaxDistanceMeters = 5.f;
	const int32 Disabled = Point(TEXT("disabled"), FVector(0, 0, 20));
	Targets[Disabled].bEnabled = false;
	FVaCuusMarkerFrame Frame;
	const auto Project = [&]() { return UVaCuusWorldMarkers::ProjectWithCamera(Camera, Full, nullptr, Targets, Options, Frame); };
	if (!TestTrue(TEXT("Projected second player"), Project()) ||
		!TestEqual(TEXT("One stable row for each target"), Frame.Markers.Num(), Targets.Num())) return false;
	const auto& Rows = Frame.Markers;
	TestTrue(TEXT("Local canvas includes letterboxing"), Frame.Width == 800 && Frame.Height == 600);
	TestTrue(TEXT("Center in local pixels"), Rows[Front].Visible && !Rows[Front].Offscreen && Rows[Front].X == 400 && Rows[Front].Y == 300);
	TestEqual(TEXT("Camera distance in meters"), Rows[Front].Distance, 1.f);
	TestTrue(TEXT("Ray hits the inset edge without distorting its slope"), Rows[Diagonal].Visible && Rows[Diagonal].Offscreen &&
		FMath::IsNearlyEqual(Rows[Diagonal].X, 780.f, .01f) && FMath::IsNearlyEqual(Rows[Diagonal].Y, 205.f, .01f));
	TestTrue(TEXT("Behind-camera right stays right"), Rows[Behind].Visible && Rows[Behind].Behind &&
		Rows[Behind].Offscreen && Rows[Behind].X == 780.f && Rows[Behind].Angle == 0.f);
	TestTrue(TEXT("Directly behind uses the bottom edge of the image"), Rows[Rear].Y == 480.f && Rows[Rear].Angle == 90.f);
	TestTrue(TEXT("Zero W has a finite direction"), Rows[Side].Visible && Rows[Side].X == 20.f && FMath::IsFinite(Rows[Side].Angle));
	TestFalse(TEXT("Near plane clipped"), Rows[Near].Visible);
	TestFalse(TEXT("Distance limit applied"), Rows[Distant].Visible);
	TestFalse(TEXT("Disabled target hidden"), Rows[Disabled].Visible);
	Options.bFullViewport = true;
	Targets[Behind].bShowBehind = false;
	Targets[Diagonal].bShowOffscreen = false;
	if (!TestTrue(TEXT("Full overlay projection"), Project())) return false;
	TestTrue(TEXT("Full overlay includes split offset"), Frame.Width == 1600 && Rows[Front].X == 1200);
	TestFalse(TEXT("Behind indicator disabled"), Rows[Behind].Visible);
	TestFalse(TEXT("Offscreen indicator disabled"), Rows[Diagonal].Visible);

	Targets.AddDefaulted_GetRef().Id = TEXT("front");
	TestFalse(TEXT("Duplicate identities fail the frame"), Project());
	TestTrue(TEXT("Rejected frames clear stale data"), Frame.Markers.IsEmpty() && Frame.Width == 0);
	TestFalse(TEXT("Missing local viewport fails closed"), UVaCuusWorldMarkers::ProjectWorldMarkers(nullptr, Targets, Options, Frame));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusMarkersVisibilityTest, "VaCuus.Game.Markers.Visibility",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusMarkersVisibilityTest::RunTest(const FString& Parameters)
{
	UWorld::InitializationValues Init;
	Init.AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
	if (!TestNotNull(TEXT("World"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	APlayerController* First = World->SpawnActor<APlayerController>();
	APlayerController* Second = World->SpawnActor<APlayerController>();
	AActor* Actor = World->SpawnActor<AActor>();
	AActor* Obstacle = World->SpawnActor<AActor>();
	if (!TestTrue(TEXT("Independent controllers and actors"), First && Second && Actor && Obstacle)) return false;

	USceneComponent* Root = NewObject<USceneComponent>(Actor);
	Actor->SetRootComponent(Root);
	Root->RegisterComponent();
	Root->SetWorldLocation(FVector(0, 0, 100));
	UBoxComponent* Wall = NewObject<UBoxComponent>(Obstacle);
	Obstacle->SetRootComponent(Wall);
	Wall->SetBoxExtent(FVector(10, 10, 10));
	Wall->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Wall->SetCollisionResponseToAllChannels(ECR_Block);
	Wall->RegisterComponent();
	Wall->SetWorldLocation(FVector(0, 0, 50));

	FVaCuusMarkerTarget Target;
	Target.Id = TEXT("friendly");
	Target.Label = FText::FromString(TEXT("Quinn"));
	Target.Actor = Actor;
	FVaCuusMarkerFrame Frame;
	auto Visible = [&](APlayerController* Viewer)
	{
		const bool bReady = UVaCuusWorldMarkers::ProjectWithCamera(VaCuusMarkerTest::Camera(),
			FIntRect(0, 0, 1600, 600), Viewer, MakeArrayView(&Target, 1), FVaCuusMarkerOptions(), Frame);
		return bReady && Frame.Markers.Num() == 1 && Frame.Markers[0].Visible;
	};
	if (!TestTrue(TEXT("Nameplate comes from the live actor"), Visible(First))) return false;
	TestEqual(TEXT("Label projected as text"), Frame.Markers[0].Label, FString(TEXT("Quinn")));
	First->HiddenActors.Add(Actor);
	TestFalse(TEXT("First player cannot see the hidden actor"), Visible(First));
	TestTrue(TEXT("Hidden marker omits its label"), Frame.Markers[0].Label.IsEmpty());
	TestTrue(TEXT("Second player's view is independent"), Visible(Second));
	Target.bTestOcclusion = true;
	TestFalse(TEXT("Visibility trace hits the intervening wall"), Visible(Second));
	Wall->SetWorldLocation(FVector(100, 0, 50));
	TestTrue(TEXT("Moving the obstacle reveals the nameplate"), Visible(Second));
	Target.Anchor = EVaCuusMarkerAnchor::Component;
	Target.Component = Root;
	Root->SetWorldLocation(FVector(25, 0, 100));
	TestTrue(TEXT("Registered component tracks movement"), Visible(Second) && FMath::IsNearlyEqual(Frame.Markers[0].X, 500.f, .01f));
	Root->SetVisibility(false);
	TestFalse(TEXT("Component visibility respected"), Visible(Second));
	Target.Anchor = EVaCuusMarkerAnchor::Actor;
	Actor->Destroy();
	TestFalse(TEXT("Destroyed target cannot become a world-origin marker"), Visible(Second));
	return true;
}

#endif
