// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"
#include "Tests/VaCuusSettingsProbe.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(VaCuusSettingsProbe)

#if WITH_DEV_AUTOMATION_TESTS

#include "VaCuus.h"
#include "VaCuusBasecampHero.h"
#include "VaCuusExpedition.h"
#include "VaCuusGameSettings.h"
#include "VaCuusMediaSurface.h"
#include "VaCuusPartyPreviewComponent.h"
#include "VaCuusSubsystem.h"
#include "VaCuusTextureRegistry.h"
#include "VaCuusUIThread.h"
#include "VaCuusView.h"
#include "VaCuusWorldComponent.h"

#include "Animation/AnimSequence.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "FileMediaSource.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Interfaces/IPluginManager.h"
#include "Kismet/GameplayStatics.h"
#include "MediaPlayer.h"
#include "MediaTexture.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "RHI.h"
#include "RenderingThread.h"
#include "TextureResource.h"
#include "UObject/StrongObjectPtr.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#endif

namespace VaCuusExpeditionTest
{
struct FSession
{
	TStrongObjectPtr<UGameInstance> Instance{NewObject<UGameInstance>(GEngine)};

	FSession()
	{
		Instance->InitializeStandalone();
	}

	UWorld* World() const { return Instance->GetWorld(); }

	~FSession()
	{
		UWorld* OldWorld = World();
		Instance->Shutdown();
		if (OldWorld)
		{
			GEngine->DestroyWorldContext(OldWorld);
			OldWorld->DestroyWorld(false);
		}
		FVaCuusModule::Get().StopUIThread();
		FlushRenderingCommands();
	}

	bool Drain(FVaCuusUIThread* Thread)
	{
		for (int32 I = 0; I < 3; ++I)
		{
			const auto Frame = Thread->GetFrameCount();
			Thread->Trigger();
			if (!Thread->WaitForFrameCount(Frame + 1, 5.)) return false;
		}
		return true;
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusOptionsTest, "VaCuus.Expedition.Settings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusOptionsTest::RunTest(const FString& Parameters)
{
	if (!GEngine || !FSlateApplication::IsInitialized()) return true;
	VaCuusExpeditionTest::FSession Game;
	auto* Host = Game.World()->SpawnActor<AActor>();
	auto* Settings = NewObject<UVaCuusGameSettings>(Host);
	auto* Other = NewObject<UVaCuusGameSettings>(Host);
	Settings->RegisterComponent();
	Other->RegisterComponent();
	auto* Config = NewObject<UVaCuusSettingsProbe>();
	Config->SetFrameRateLimit(90);
	Config->SetVSyncEnabled(true);
	Config->SetOverallScalabilityLevel(2);
	Config->SetShadowQuality(0);
	const auto Original = Config->ScalabilityQuality;
	if (!TestTrue(TEXT("Registered components can use an explicit UE profile"),
		Settings->InitializeSettings(Config, false) && Other->InitializeSettings(Config, false))) return false;
	auto Candidate = Settings->ReadSettings();
	TestEqual(TEXT("Mixed quality starts as custom"), Candidate.Quality, -1);
	Candidate.Volume = .35f;
	Candidate.bHaptics = false;
	Candidate.bHighContrast = true;
	Candidate.bReducedMotion = true;
	Candidate.FrameRateLimit = 60;
	Candidate.bVerticalSync = false;
	Candidate.Quality = 1;
	TestTrue(TEXT("Volume can be auditioned"), Settings->PreviewSettings(Candidate));
	TestTrue(TEXT("Volume and accessibility values are exposed during preview"),
		FMath::IsNearlyEqual(Settings->ReadSettings().Volume, .35f) && !Settings->ReadSettings().bHaptics &&
		Settings->ReadSettings().bHighContrast && Settings->ReadSettings().bReducedMotion);
	TestTrue(TEXT("No renderer writes before Apply"), Config->RendererUpdates == 0 && Config->GetFrameRateLimit() == 90);
	TestFalse(TEXT("A second menu cannot overwrite this transaction"), Other->ApplySettings(Candidate));
	TestTrue(TEXT("Apply waits for the user's answer"), Settings->ApplySettings(Candidate) &&
		Settings->IsConfirmationPending() && Settings->GetConfirmationTimeRemaining() > 0);
	TestTrue(TEXT("Pending frame limit, quality and sync reached UE"), Config->GetFrameRateLimit() == 60 &&
		Config->GetShadowQuality() == 1 && !Config->IsVSyncEnabled() && Config->RendererUpdates == 1);
	TestFalse(TEXT("Cannot replace the snapshot during confirmation"), Settings->PreviewSettings(Candidate));
	TestTrue(TEXT("Revert succeeds"), Settings->RevertSettings());
	TestTrue(TEXT("Revert restores even mixed quality and the sound gain"),
		Config->ScalabilityQuality == Original && Config->GetFrameRateLimit() == 90 && Config->IsVSyncEnabled() &&
		Settings->ReadSettings().Volume == 1 && !Settings->IsConfirmationPending());
	TestTrue(TEXT("A short confirmation can expire"), Settings->ApplySettings(Candidate, .1f));
	FPlatformProcess::Sleep(.12f);
	Settings->TickComponent(0.f, LEVELTICK_PauseTick, &Settings->PrimaryComponentTick);
	TestTrue(TEXT("A paused game rolls back on wall time"), !Settings->IsConfirmationPending() &&
		Config->GetFrameRateLimit() == 90 && !Settings->ConfirmSettings(false));
	TestTrue(TEXT("Confirmation retains settings for the session"), Settings->ApplySettings(Candidate) &&
		Settings->ConfirmSettings(false) && Config->GetFrameRateLimit() == 60);
	Candidate.FrameRateLimit = 30;
	TestTrue(TEXT("A new transaction starts after confirmation"), Settings->ApplySettings(Candidate));
	Settings->UnregisterComponent();
	TestTrue(TEXT("Closing the menu restores the last confirmed state"), Config->GetFrameRateLimit() == 60);
	TestTrue(TEXT("Ownership was released"), Other->ApplySettings(Candidate) && Other->RevertSettings());
	Candidate.Volume = 2;
	TestFalse(TEXT("Out-of-range volume is refused"), Other->PreviewSettings(Candidate));
	Candidate.Volume = 1;
	Candidate.Resolution = FIntPoint(20, 10);
	TestFalse(TEXT("Bogus resolutions are refused"), Other->ApplySettings(Candidate));
	TestEqual(TEXT("Preview, timeout and session-only confirmation never save"), Config->DiskWrites, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusPartyTest, "VaCuus.Expedition.PartyViewport",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusPartyTest::RunTest(const FString& Parameters)
{
	if (!GEngine || !FSlateApplication::IsInitialized()) return true;
	VaCuusExpeditionTest::FSession Game;
	auto* Host = Game.World()->SpawnActor<AActor>();
	auto* Group = NewObject<UVaCuusPartyPreviewComponent>(Host);
	Host->SetRootComponent(Group);
	Group->RegisterComponent();
	const auto Baseline = FVaCuusTextureRegistry::GetNumEntries_GameThread();
	if (!TestTrue(TEXT("Shared camera starts"), Group->StartPreview(TEXT("party-test"), FIntPoint(240,160)))) return false;
	Group->MaxFramesPerSecond = 0;
	const auto Tick = [Group](float Seconds)
	{
		Group->TickComponent(Seconds, LEVELTICK_All, &Group->PrimaryComponentTick);
	};
	auto* A = Group->AddPartyMember(TEXT("Leader"), FTransform(FVector(0, -55, 0)));
	auto* B = Group->AddPartyMember(TEXT("Guest"), FTransform(FVector(0, 55, 0)));
	if (!TestNotNull(TEXT("Leader"), A) || !TestNotNull(TEXT("Guest"), B)) return false;
	TestNull(TEXT("Duplicate slot refused"), Group->AddPartyMember(TEXT("Guest"), FTransform::Identity));
	TestFalse(TEXT("Participants cannot hijack the shared camera"), A->StartPreview(TEXT("extra"), FIntPoint(64, 64)));
	auto* StudioHost = Group->GetPreviewRoot()->GetOwner();
	TestTrue(TEXT("Party shares one isolated world"), StudioHost->GetWorld() != Game.World() &&
		A->GetWorld() == StudioHost->GetWorld() && B->GetWorld() == StudioHost->GetWorld());
	const auto Cameras = TInlineComponentArray<USceneCaptureComponent2D*>(StudioHost);
	if (!TestEqual(TEXT("Two subjects share one capture"), Cameras.Num(), 1)) return false;
	TestEqual(TEXT("One texture allocation"), FVaCuusTextureRegistry::GetNumEntries_GameThread(), Baseline + 1);
	auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("Mesh"), Cube)) return false;
#if WITH_EDITOR
	auto* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Engine/Tutorial/SubEditors/TutorialAssets/Character/TutorialTPP.TutorialTPP"));
	auto* Walk = LoadObject<UAnimSequence>(nullptr, TEXT("/Engine/Tutorial/SubEditors/TutorialAssets/Character/Tutorial_Walk_Fwd.Tutorial_Walk_Fwd"));
	if (!TestNotNull(TEXT("Body"), Mesh) || !TestNotNull(TEXT("Walk"), Walk)) return false;
	UObject* Inputs[] = {Cube, Mesh, Walk};
	FAssetCompilingManager::Get().FinishCompilationForObjects(Inputs);
	TestTrue(TEXT("Two independent UE characters"), A->SetPreviewCharacter(Mesh, Walk) && B->SetPreviewCharacter(Mesh, Walk));
	B->SetPreviewAnimationPaused(true);
#else
	A->SetPreviewMesh(Cube);
	B->SetPreviewMesh(Cube);
#endif
	if (!TestTrue(TEXT("Independent customization"),
		A->SetPreviewEquipment(TEXT("Pack"), Cube, NAME_None, FTransform::Identity))) return false;
	TestNull(TEXT("Gear belongs to only one member"), B->GetPreviewEquipment(TEXT("Pack")));
	FVaCuusPortraitLight Light;
	Light.Intensity = 83.f;
	TestTrue(TEXT("Group lighting accepted"), Group->SetPortraitLight(TEXT("Key"), Light));
	auto* Lamp = StudioHost->FindComponentByClass<UPointLightComponent>();
	if (!TestNotNull(TEXT("Light component"), Lamp)) return false;
	TestTrue(TEXT("Key light uses a dedicated channel"), Lamp->LightingChannels.bChannel2 &&
		!Lamp->LightingChannels.bChannel0 && Lamp->GetRelativeLocation().Equals(Light.Position));
	Group->RotatePreview(27);
	Group->SetPreviewCamera(1.6f, FVector2D(0, 24));
	A->SetPreviewCamera(2.f, FVector2D(0, 66));
	Tick(.12f);
	TestTrue(TEXT("Both subjects turn in place"), FMath::IsNearlyEqual(A->GetRelativeRotation().Yaw, 27., .01) &&
		FMath::IsNearlyEqual(B->GetRelativeRotation().Yaw, 27., .01) && A->GetRelativeLocation().Y == -55);
	TestTrue(TEXT("One camera controls the whole party"), Cameras[0]->GetRelativeLocation().Z == 24);
	Group->DegreesPerSecond = 24.f;
	Tick(.5f);
	Group->DegreesPerSecond = 0.f;
	TestTrue(TEXT("Group speed turns both slots without a mesh at the root"),
		FMath::IsNearlyEqual(A->GetRelativeRotation().Yaw, 39., .01) &&
		FMath::IsNearlyEqual(B->GetRelativeRotation().Yaw, 39., .01));
	TestTrue(TEXT("Equipment receives portrait light"), A->GetPreviewEquipment(TEXT("Pack"))->LightingChannels.bChannel2);
#if WITH_EDITOR
	TestTrue(TEXT("One paused member does not freeze another"), A->GetPreviewAnimationTime() > 0 && B->GetPreviewAnimationTime() == 0);
	A->SetPreviewAnimationPaused(true);
#endif
	Tick(.1f);
	const int64 Paused = Group->GetCaptureCount();
	Tick(.1f);
	TestEqual(TEXT("A resting group retains the last image"), Group->GetCaptureCount(), Paused);
	B->RotatePreview(5);
	Tick(.1f);
	TestEqual(TEXT("A child alone can invalidate the capture"), Group->GetCaptureCount(), Paused + 1);
	TestTrue(TEXT("Remove just the guest"), Group->RemovePartyMember(TEXT("Guest")) && !IsValid(B) &&
		Group->GetPartyMember(TEXT("Leader")) == A && IsValid(Cameras[0]));
	Group->ClearPortraitLights();
	TestTrue(TEXT("Clearing the light restores normal channels"), !IsValid(Lamp) &&
		A->GetPreviewEquipment(TEXT("Pack"))->LightingChannels.bChannel0);
	Group->StopPreview();
	TestTrue(TEXT("Group teardown frees all dependent resources"),
		!IsValid(A) && !IsValid(Cameras[0]) && FVaCuusTextureRegistry::GetNumEntries_GameThread() == Baseline);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusMediaBindingTest, "VaCuus.Expedition.MediaBinding",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusMediaBindingTest::RunTest(const FString& Parameters)
{
	if (!GEngine || !FSlateApplication::IsInitialized()) return true;
	VaCuusExpeditionTest::FSession Game;
	auto* Host = Game.World()->SpawnActor<AActor>();
	auto* Surface = NewObject<UVaCuusMediaSurface>(Host);
	Surface->RegisterComponent();
	auto* Second = NewObject<UVaCuusMediaSurface>(Host);
	Second->RegisterComponent();
	auto* Player = NewObject<UMediaPlayer>(Host);
	const FString Key(TEXT("media-test"));
	const int32 Original = FVaCuusTextureRegistry::GetNumEntries_GameThread();
	TestFalse(TEXT("Null source refused"), Surface->OpenMedia(nullptr, Key));
	if (!TestTrue(TEXT("An existing UE player can be bound"), Surface->BindMediaPlayer(Player, Key))) return false;
	auto* Video = Surface->GetMediaTexture();
	TestTrue(TEXT("Media texture exposes 2D pixels"), Video && Video->GetMediaPlayer() == Player &&
		Video->NewStyleOutput && FVaCuusTextureRegistry::IsRegisteredTexture(Key, Video));
	TestFalse(TEXT("A live key cannot be stolen"), Second->BindMediaPlayer(Player, Key));
	TestFalse(TEXT("A negative seek is refused"), Surface->SeekMedia(-1));
	Surface->CloseMedia();
	TestTrue(TEXT("Close disposes the owned texture"), Video && !Video->GetMediaPlayer() &&
		FVaCuusTextureRegistry::GetNumEntries_GameThread() == Original);
	auto* Existing = NewObject<UMediaTexture>(Host);
	Existing->SetMediaPlayer(Player);
	Existing->NewStyleOutput = false;
	TestFalse(TEXT("An external sampler cannot be read as a Texture2D"), Surface->BindMediaPlayer(Player, Key, Existing));
	Existing->NewStyleOutput = true;
	Existing->UpdateResource();
	TestTrue(TEXT("An explicit player and texture pair can be reused"), Surface->BindMediaPlayer(Player, Key, Existing));
	auto* Other = NewObject<UMediaPlayer>(Host);
	TestFalse(TEXT("Texture/player mismatch is refused"), Second->BindMediaPlayer(Other, TEXT("other"), Existing));
	auto* Replacement = NewObject<UTextureRenderTarget2D>(Host);
	Replacement->InitCustomFormat(64, 64, PF_B8G8R8A8, true);
	FVaCuusTextureRegistry::RegisterTexture(Key, Replacement);
	Surface->TickComponent(.1f, LEVELTICK_All, &Surface->PrimaryComponentTick);
	TestTrue(TEXT("Losing the key drops the binding, preserving the replacement"),
		Surface->GetMediaState() == EVaCuusMediaState::Failed && FVaCuusTextureRegistry::IsRegisteredTexture(Key, Replacement));
	TestTrue(TEXT("Borrowed textures keep their original player"), Existing->GetMediaPlayer() == Player);
	FVaCuusTextureRegistry::UnregisterTexture(Key);
	return true;
}

#if !UE_BUILD_SHIPPING
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusExpeditionViewTest, "VaCuus.Expedition.Document",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusExpeditionViewTest::RunTest(const FString& Parameters)
{
	if (!GEngine || !FSlateApplication::IsInitialized() || !FPlatformProcess::SupportsMultithreading()) return true;
	// Exercise UE save serialization in memory. Running the suite must never overwrite a player's slots.
	auto* Save = NewObject<UVaCuusExpeditionSave>();
	Save->Data = TEXT("{\"version\":1,\"progress\":{\"leader\":1,\"size\":2}}");
	TArray<uint8> Binary;
	if (!TestTrue(TEXT("Serialize a bounded versioned record"), UVaCuusExpeditionSave::IsValidPayload(Save->Data) &&
		UGameplayStatics::SaveGameToMemory(Save, Binary))) return false;
	auto* Copy = Cast<UVaCuusExpeditionSave>(UGameplayStatics::LoadGameFromMemory(Binary));
	TestTrue(TEXT("The save image round trips"), Copy && Copy->Data == Save->Data);
	TestFalse(TEXT("Refuse oversized records"), UVaCuusExpeditionSave::IsValidPayload(Save->Data + FString::ChrN(2048, ' ')));
	TestFalse(TEXT("Refuse unknown save versions"),
		UVaCuusExpeditionSave::IsValidPayload(TEXT("{\"version\":5,\"progress\":{}}")));
	TestFalse(TEXT("A progress object is required"),
		UVaCuusExpeditionSave::IsValidPayload(TEXT("{\"version\":1,\"progress\":123}")));

	VaCuusExpeditionTest::FSession Game;
	auto* UI = Game.Instance->GetSubsystem<UVaCuusSubsystem>();
	auto* Thread = FVaCuusModule::Get().GetOrStartUIThread();
	if (!TestNotNull(TEXT("UI subsystem"), UI) || !TestNotNull(TEXT("Worker thread"), Thread)) return false;
	if (!Thread->HasScriptHost())
	{
		AddInfo(TEXT("The Expedition JS round trip needs the optional script host."));
		return true;
	}
	const int32 Original = FVaCuusTextureRegistry::GetNumEntries_GameThread();
	auto* Panel = NewObject<UVaCuusWorldComponent>(Game.World()->SpawnActor<AActor>());
	Panel->DrawSize = FIntPoint(176, 120);
	Panel->bGenerateMips = false;
	Panel->RegisterComponentWithWorld(Game.World());
	auto* View = Panel->GetView();
	auto* Host = UVaCuusExpedition::Spawn(Game.World(), View);
	if (!TestNotNull(TEXT("Expedition host"), Host)) return false;
	auto* Party = Host->FindComponentByClass<UVaCuusPartyPreviewComponent>();
	auto* Settings = Host->FindComponentByClass<UVaCuusGameSettings>();
	if (!TestNotNull(TEXT("Party"), Party) || !TestNotNull(TEXT("Game options"), Settings)) return false;
	const auto Before = Settings->ReadSettings();
	View->LoadDocumentFromMemory(TEXT("<rml><head><style>body,img{display:block;width:176px;height:120px;}</style>")
		TEXT("<script>var once=true;vacuus.expeditionReady=function(scene,media){if(scene)vacuus.emit('party',")
		TEXT("{leader:1,size:2,slot0:2,slot1:0,slot2:1});};vacuus.expeditionSave=function(){};")
		TEXT("vacuus.expeditionSettings=function(data){var s=JSON.parse(data);if(once&&s.ok){once=false;")
		TEXT("vacuus.emit('inspect',{light:2,yaw:-22,zoom:1.3});")
		TEXT("vacuus.emit('settings',{op:'preview',volume:37,motion:false,contrast:true,haptics:false,vsync:s.vsync,fps:s.fps});}};")
		TEXT("</script></head><body><img vacuus-measure=\"91\" src=\"unreal://expedition-team\"/></body></rml>"));
	if (!TestTrue(TEXT("Load the document"), Game.Drain(Thread))) return false;
	View->PollStatus();
	if (!TestTrue(TEXT("Call the JS entry points"), Game.Drain(Thread))) return false;
	UI->Tick(.016f);
	auto* First = Cast<UVaCuusBasecampHero>(Party->GetPartyMember(TEXT("Scout0")));
	auto* Second = Cast<UVaCuusBasecampHero>(Party->GetPartyMember(TEXT("Scout1")));
	TestTrue(TEXT("JS replaced the first two outfits"), First && Second &&
		First->GetOutfitIndex() == 2 && Second->GetOutfitIndex() == 0);
	TestNull(TEXT("A two-person team removes the third subject"), Party->GetPartyMember(TEXT("Scout2")));
	TestTrue(TEXT("The new leader comes to the front"), First && Second &&
		Second->GetRelativeLocation().X < First->GetRelativeLocation().X);
	TestTrue(TEXT("Inspection controls update the same camera"), FMath::IsNearlyEqual(Party->CameraZoom, 1.3f) &&
		FMath::IsNearlyEqual(Party->ItemRotation.Yaw, -22., .01));
	const auto Draft = Settings->ReadSettings();
	TestTrue(TEXT("The live JS preview adjusts gain and motion"), Draft.bReducedMotion && Draft.bHighContrast &&
		!Draft.bHaptics && FMath::IsNearlyEqual(Draft.Volume, .37f));
	TestTrue(TEXT("Discarding the draft preserves previous preferences"),
		Settings->RevertSettings() && FMath::IsNearlyEqual(Settings->ReadSettings().Volume, Before.Volume));
	Host->Destroy();
	Panel->UnregisterComponent();
	if (!TestTrue(TEXT("Drain teardown"), Game.Drain(Thread))) return false;
	TestEqual(TEXT("Scene and optional media keys released"), FVaCuusTextureRegistry::GetNumEntries_GameThread(), Original);
	return true;
}

namespace VaCuusExpeditionTest
{
class FDecoder : public IAutomationLatentCommand
{
public:
	explicit FDecoder(FAutomationTestBase* InTest) : Test(InTest) {}

	virtual bool Update() override
	{
		if (!Game)
		{
			const auto Plugin = IPluginManager::Get().FindPlugin(TEXT("VaCuus"));
			if (!Test->TestTrue(TEXT("Locate plugin"), Plugin.IsValid())) return true;
			auto* Source = NewObject<UFileMediaSource>();
			Source->SetFilePath(FPaths::ConvertRelativePathToFull(Plugin->GetContentDir() / TEXT("Movies/expedition-sky.webm")));
			if (!Test->TestTrue(TEXT("Expedition movie present"), Source->Validate())) return true;
			if (!NewObject<UMediaPlayer>()->CanPlaySource(Source))
			{
				Test->AddInfo(TEXT("No WebM decoder. Enable a compatible media plugin to run the video leg."));
				return true;
			}
			Game = MakeUnique<FSession>();
			Surface = NewObject<UVaCuusMediaSurface>(Game->World()->SpawnActor<AActor>());
			Surface->RegisterComponent();
			if (!Test->TestTrue(TEXT("Open the supplied VP8 movie"), Surface->OpenMedia(Source, TEXT("video-leg")))) return true;
			Deadline = FPlatformTime::Seconds() + 15;
			return false;
		}

		Surface->TickComponent(.016f, LEVELTICK_All, &Surface->PrimaryComponentTick);
		if (Surface->GetMediaState() == EVaCuusMediaState::Failed || FPlatformTime::Seconds() > Deadline)
		{
			Test->AddError(TEXT("The decoder did not deliver the movie to the VaCuus media texture."));
			return true;
		}
		if (!Surface->HasVideoFrame() || Surface->GetMediaPlayer()->GetTime().GetTotalSeconds() < .08) return false;
		auto* Texture = Surface->GetMediaTexture();
		Test->TestTrue(TEXT("A decoded 720p frame is bound to the document key"),
			Texture->GetWidth() == 1280 && Texture->GetHeight() == 720 &&
			FVaCuusTextureRegistry::IsRegisteredTexture(TEXT("video-leg"), Texture));
		auto* Thread = FVaCuusModule::Get().GetOrStartUIThread();
		if (!Test->TestNotNull(TEXT("Movie view thread"), Thread)) return true;
		auto* Panel = NewObject<UVaCuusWorldComponent>(Game->World()->SpawnActor<AActor>());
		Panel->DrawSize = FIntPoint(160, 90);
		Panel->bGenerateMips = false;
		Panel->RegisterComponentWithWorld(Game->World());
		auto* View = Panel->GetView();
		if (!Test->TestNotNull(TEXT("Movie view"), View)) return true;
		View->LoadDocumentFromMemory(TEXT("<rml><head><style>body,img{display:block;width:160px;height:90px;}</style></head>")
			TEXT("<body><img src=\"unreal://video-leg\"/></body></rml>"));
		if (!Test->TestTrue(TEXT("Draw the decoded frame"), Game->Drain(Thread))) return true;
		FlushRenderingCommands();
		TArray<FColor> Pixels;
		auto* Resource = Panel->GetRenderTarget()->GameThread_GetRenderTargetResource();
		if (!Test->TestTrue(TEXT("Read video pixels"), Resource && Resource->ReadPixels(Pixels))) return true;
		int32 Warm = 0, Cool = 0;
		for (FColor Pixel : Pixels)
		{
			Warm += Pixel.R > Pixel.B + 16 && Pixel.R > 170;
			Cool += Pixel.B > Pixel.R + 32;
		}
		Test->TestTrue(TEXT("Both the golden moon and blue sky reach the UI"), Warm > 150 && Cool > 1200);
		Test->TestTrue(TEXT("Movie can pause"), Surface->SetMediaPlaying(false));
		Test->TestTrue(TEXT("Movie can resume"), Surface->SetMediaPlaying(true));
		Panel->UnregisterComponent();
		Surface->CloseMedia();
		Test->TestFalse(TEXT("Closing the player unregisters its image"),
			FVaCuusTextureRegistry::IsRegisteredTexture(TEXT("video-leg"), Texture));
		return true;
	}

private:
	FAutomationTestBase* Test;
	TUniquePtr<FSession> Game;
	UVaCuusMediaSurface* Surface = nullptr;
	double Deadline = 0;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusMovieTest, "VaCuus.Expedition.MediaPlayback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusMovieTest::RunTest(const FString& Parameters)
{
	if (!FApp::CanEverRender() || GUsingNullRHI || !GEngine || !FSlateApplication::IsInitialized() ||
		!FPlatformProcess::SupportsMultithreading())
	{
		AddInfo(TEXT("The video readback requires a rendering RHI."));
		return true;
	}
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<VaCuusExpeditionTest::FDecoder>(this));
	return true;
}
#endif
#endif
