// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusExpedition.h"

#include "VaCuus.h"
#include "VaCuusBasecampHero.h"
#include "VaCuusDefines.h"
#include "VaCuusFeedback.h"
#include "VaCuusGameSettings.h"
#include "VaCuusMediaSurface.h"
#include "VaCuusPartyPreviewComponent.h"
#include "VaCuusUIThread.h"
#include "VaCuusView.h"

#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "FileMediaSource.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformProperties.h"
#include "Interfaces/IPluginManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Sound/SoundBase.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(VaCuusExpedition)

namespace VaCuusExpedition
{
static const FName Names[] = { TEXT("Scout0"), TEXT("Scout1"), TEXT("Scout2") };
static FString SaveName(int32 Slot)
{
	return FString::Printf(TEXT("VaCuusExpedition_v1_%d"), Slot);
}

// Reject duplicate keys and type mismatches before changing the scene or the user's settings.
struct FRequest
{
	const TArray<FVaCuusJsKeyValue>& Fields;

	const FVaCuusJsValue* Get(const TCHAR* Key, EVaCuusJsValueKind Kind) const
	{
		const FVaCuusJsValue* Result = nullptr;
		for (const auto& Entry : Fields)
		{
			if (Entry.Key != Key) continue;
			if (Result || Entry.Value.Kind != Kind) return nullptr;
			Result = &Entry.Value;
		}
		return Result;
	}

	bool Index(const TCHAR* Key, int32& Out) const
	{
		const auto* Field = Get(Key, EVaCuusJsValueKind::Number);
		if (!Field || !(Field->Number >= 0 && Field->Number < 3) || double(int32(Field->Number)) != Field->Number)
			return false;
		Out = int32(Field->Number);
		return true;
	}

	bool Options(FVaCuusGameOptions& Out) const
	{
		const auto* Volume = Get(TEXT("volume"), EVaCuusJsValueKind::Number);
		const auto* FPS = Get(TEXT("fps"), EVaCuusJsValueKind::Number);
		const auto* Motion = Get(TEXT("motion"), EVaCuusJsValueKind::Bool);
		const auto* Haptics = Get(TEXT("haptics"), EVaCuusJsValueKind::Bool);
		const auto* Contrast = Get(TEXT("contrast"), EVaCuusJsValueKind::Bool);
		const auto* Sync = Get(TEXT("vsync"), EVaCuusJsValueKind::Bool);
		if (!Volume || !FPS || !Motion || !Haptics || !Contrast || !Sync ||
			!(Volume->Number >= 0 && Volume->Number <= 100) || !(FPS->Number >= 0 && FPS->Number <= 1000))
			return false;
		Out.Volume = float(Volume->Number * .01);
		Out.FrameRateLimit = float(FPS->Number);
		Out.bReducedMotion = !Motion->bBool;
		Out.bHighContrast = Contrast->bBool;
		Out.bVerticalSync = Sync->bBool;
		Out.bHaptics = Haptics->bBool;
		return true;
	}
};
}

bool UVaCuusExpeditionSave::IsValidPayload(const FString& Value)
{
	if (Value.IsEmpty() || Value.Len() > 2048) return false;
	TSharedPtr<FJsonObject> Root;
	double Version = 0;
	const TSharedPtr<FJsonObject>* Progress = nullptr;
	return FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Value), Root) && Root &&
		Root->TryGetNumberField(TEXT("version"), Version) && Version == 1 &&
		Root->TryGetObjectField(TEXT("progress"), Progress) && Progress && Progress->IsValid();
}

UVaCuusExpedition::UVaCuusExpedition()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bTickEvenWhenPaused = true;
}

AActor* UVaCuusExpedition::Spawn(UWorld* World, UVaCuusView* View)
{
#if UE_BUILD_SHIPPING && !VACUUS_EXPEDITION_BOOT
	return nullptr;
#else
	check(IsInGameThread());
	if (!World || !World->IsGameWorld() || World->GetNetMode() == NM_DedicatedServer ||
		!IsValid(View) || !View->IsViewValid()) return nullptr;
	FActorSpawnParameters Parameters;
	Parameters.ObjectFlags |= RF_Transient;
	auto* Host = World->SpawnActor<AActor>(Parameters);
	if (!Host) return nullptr;
	auto* Preview = NewObject<UVaCuusPartyPreviewComponent>(Host);
	Host->SetRootComponent(Preview);
	Preview->SetWorldLocation(FVector(0, 0, 78000));
	Preview->StudioLighting.bUseSoftboxes = false; // Vertex-colour preview.
	Preview->RegisterComponent();
	auto* Controller = NewObject<UVaCuusExpedition>(Host);
	Controller->RegisterComponent();
	Controller->Attach(View, Preview);
	return Host;
#endif
}

void UVaCuusExpedition::Attach(UVaCuusView* View, UVaCuusPartyPreviewComponent* Preview)
{
	Document = View;
	Party = Preview;
	Party->MaxFramesPerSecond = 0;
	if (Party->StartPreview(TEXT("expedition-team"), FIntPoint(1320, 900)))
	{
		Party->BindPreviewImage(View, 91, TEXT("inspect"));
		bSceneReady = ArrangeParty();
	}
	UE_LOG(LogVaCuus, Display, TEXT("Expedition party preview: %s"), bSceneReady ? TEXT("3D") : TEXT("stills"));
	Settings = NewObject<UVaCuusGameSettings>(GetOwner());
	Settings->RegisterComponent();
	if (Settings->InitializeSettings()) Settings->OnSettingsChanged.AddDynamic(this, &UVaCuusExpedition::OptionsChanged);
	else Settings = nullptr;

	Feedback = NewObject<UVaCuusFeedback>(this);
	auto* Sound = LoadObject<USoundBase>(nullptr, TEXT("/Engine/EngineSounds/1kSineTonePing.1kSineTonePing"));
	for (const FName CueName : { FName(TEXT("reward")), FName(TEXT("accept")), FName(TEXT("select")), FName(TEXT("boost")) })
	{
		auto& Cue = Feedback->Cues.Add(CueName);
		Cue.Sound = Sound;
		Cue.Volume = CueName == TEXT("reward") ? .18f : .08f;
		Cue.PulseStrength = CueName == TEXT("reward") ? .32f : .15f;
		Cue.PulseSeconds = .08f;
	}
	if (!Feedback->BindToView(View, GetWorld()->GetFirstPlayerController())) Feedback->BindToView(View);
	Feedback->bHapticsEnabled = Settings && Settings->ReadSettings().bHaptics;

#if PLATFORM_LINUX || PLATFORM_WINDOWS || PLATFORM_MAC
	const auto Plugin = IPluginManager::Get().FindPlugin(TEXT("VaCuus"));
	if (Plugin)
	{
		const FString Path = FPaths::ConvertRelativePathToFull(Plugin->GetContentDir() / TEXT("Movies/expedition-sky.webm"));
		if (FPaths::FileExists(Path))
		{
			Sky = NewObject<UVaCuusMediaSurface>(GetOwner());
			Sky->RegisterComponent();
			auto* Source = NewObject<UFileMediaSource>(Sky);
			Source->SetFilePath(Path);
			if (!Sky->OpenMedia(Source, TEXT("expedition-sky"))) Sky = nullptr;
		}
	}
#endif
	UpdateMotion();
	View->OnLoadCompleted.AddUObject(this, &UVaCuusExpedition::DocumentLoaded);
	View->OnJsEvent.AddDynamic(this, &UVaCuusExpedition::OnRequest);
}

bool UVaCuusExpedition::ArrangeParty()
{
	using namespace VaCuusExpedition;
	FVaCuusPortraitLight Key;
	Key.Color = Lighting == 0 ? FLinearColor(1.f,.72f,.41f) :
		Lighting == 1 ? FLinearColor(1.f,.38f,.84f) : FLinearColor(.29f,.83f,1.f);
	Party->SetPortraitLight(TEXT("Key"), Key);
	FVaCuusPortraitLight Fill;
	Fill.Position = FVector(0, 155, 64);
	Fill.Color = Lighting == 2 ? FLinearColor(.11f,1.f,.74f) : FLinearColor(.35f,.48f,1.f);
	Fill.Intensity = 18.f;
	Party->SetPortraitLight(TEXT("Rim"), Fill);

	int32 Side = -1;
	for (int32 I = 0; I < 3; ++I)
	{
		if (I >= Size)
		{
			Party->RemovePartyMember(Names[I]);
			continue;
		}
		const bool bFront = Leader == I;
		const double Horizontal = Size == 1 ? 0. : Size == 2 ? (bFront ? 47. : -49.) : bFront ? 0. : Side * 94.;
		const FRotator Rotation(0, bFront ? -16 : (Side < 0 ? -43 : 32), 0);
		const FTransform Pose(Rotation, FVector(bFront ? -16. : 22., Horizontal, bFront ? -2. : -4.),
			FVector(bFront ? .97 : .85));
		if (!bFront) Side = 1;
		auto* Member = Cast<UVaCuusBasecampHero>(Party->GetPartyMember(Names[I]));
		if (!Member)
		{
			Member = Cast<UVaCuusBasecampHero>(Party->AddSubject(Names[I], Pose, UVaCuusBasecampHero::StaticClass()));
			if (!Member) return false;
			Member->SetIdlePhase(I * 1.21f);
		}
		else Party->SetPartyPose(Names[I], Pose);
		if (!Member->SelectOutfit(Skins[I], Lighting)) return false;
	}
	return true;
}

void UVaCuusExpedition::UpdateMotion()
{
	const bool bAnimate = bSkyRequested && (!Settings || !Settings->ReadSettings().bReducedMotion);
	if (Sky) Sky->SetMediaPlaying(bAnimate);
	for (FName Name : VaCuusExpedition::Names)
		if (auto* Member = Cast<UVaCuusBasecampHero>(Party->GetPartyMember(Name))) Member->SetIdleMotion(bAnimate);
}

void UVaCuusExpedition::SendReady()
{
	if (!bLoadedDocument || !Document.IsValid()) return;
	bLastVideo = Sky && Sky->HasVideoFrame();
	Document->CallJs(TEXT("vacuus.expeditionReady"),
		{FVaCuusJsValue::MakeBool(bSceneReady), FVaCuusJsValue::MakeBool(bLastVideo),
		 FVaCuusJsValue::MakeString(ANSI_TO_TCHAR(FPlatformProperties::PlatformName()))});
}

void UVaCuusExpedition::ReplySlot(int32 Slot, FString Data, bool bSuccess)
{
	if (bLoadedDocument && Document.IsValid())
		Document->CallJs(TEXT("vacuus.expeditionSave"), {FVaCuusJsValue::MakeNumber(Slot),
			FVaCuusJsValue::MakeString(MoveTemp(Data)), FVaCuusJsValue::MakeBool(bSuccess)});
}

void UVaCuusExpedition::ReplySettings(bool bSuccess)
{
	if (!bLoadedDocument || !Document.IsValid()) return;
	const auto Options = Settings ? Settings->ReadSettings() : FVaCuusGameOptions{};
	const auto Out = MakeShared<FJsonObject>();
	Out->SetBoolField(TEXT("ok"), bSuccess && Settings != nullptr);
	Out->SetBoolField(TEXT("pending"), Settings && Settings->IsConfirmationPending());
	Out->SetBoolField(TEXT("motion"), !Options.bReducedMotion);
	Out->SetBoolField(TEXT("haptics"), Options.bHaptics);
	Out->SetBoolField(TEXT("vsync"), Options.bVerticalSync);
	Out->SetBoolField(TEXT("contrast"), Options.bHighContrast);
	Out->SetNumberField(TEXT("fps"), Options.FrameRateLimit);
	Out->SetNumberField(TEXT("volume"), FMath::RoundToInt(Options.Volume * 100));
	FString Json;
	FJsonSerializer::Serialize(Out, TJsonWriterFactory<>::Create(&Json));
	Document->CallJs(TEXT("vacuus.expeditionSettings"), {FVaCuusJsValue::MakeString(MoveTemp(Json))});
}

void UVaCuusExpedition::OptionsChanged()
{
	Feedback->bHapticsEnabled = Settings->ReadSettings().bHaptics;
	UpdateMotion();
	ReplySettings(true);
}

void UVaCuusExpedition::DocumentLoaded(UVaCuusView* View, bool bLoaded)
{
	const auto* Thread = FVaCuusModule::Get().GetUIThread();
	bLoadedDocument = false;
	if (Settings) Settings->RevertSettings();
	if (!bLoaded || View != Document.Get() || !Thread || !Thread->HasScriptHost()) return;
	bLoadedDocument = true;
	Party->SetPreviewRotation(FRotator::ZeroRotator);
	SendReady();
	ReplySettings(true);
	for (int32 I = 0; I < 3; ++I)
	{
		const FString Slot = VaCuusExpedition::SaveName(I);
		if (!UGameplayStatics::DoesSaveGameExist(Slot, 0)) continue;
		auto* Save = Cast<UVaCuusExpeditionSave>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
		const bool bValid = Save && UVaCuusExpeditionSave::IsValidPayload(Save->Data);
		ReplySlot(I, bValid ? Save->Data : FString(), bValid);
	}
}

void UVaCuusExpedition::OnRequest(FName Event, const TArray<FVaCuusJsKeyValue>& Payload)
{
	using namespace VaCuusExpedition;
	if (!bLoadedDocument || !Document.IsValid()) return;
	const FRequest Request{Payload};
	if (Event == TEXT("settings"))
	{
		const auto* Op = Request.Get(TEXT("op"), EVaCuusJsValueKind::String);
		if (Settings && Op)
		{
			if (Op->String == TEXT("revert"))
			{
				if (!Settings->RevertSettings()) ReplySettings(true);
				return;
			}
			if (Op->String == TEXT("confirm"))
			{
				if (Settings->ConfirmSettings()) return;
			}
			else
			{
				auto Options = Settings->ReadSettings();
				if (Request.Options(Options) &&
					((Op->String == TEXT("preview") && Settings->PreviewSettings(Options)) ||
					 (Op->String == TEXT("apply") && Settings->ApplySettings(Options)))) return;
			}
		}
		ReplySettings(false);
	}
	else if (Event == TEXT("save"))
	{
		int32 Index;
		if (!Request.Index(TEXT("slot"), Index)) return;
		const auto* Data = Request.Get(TEXT("data"), EVaCuusJsValueKind::String);
		if (Data && UVaCuusExpeditionSave::IsValidPayload(Data->String))
		{
			auto* Save = NewObject<UVaCuusExpeditionSave>();
			Save->Data = Data->String;
			if (UGameplayStatics::SaveGameToSlot(Save, SaveName(Index), 0))
			{
				ReplySlot(Index, Save->Data, true);
				return;
			}
		}
		ReplySlot(Index, {}, false);
	}
	else if (Event == TEXT("sky"))
	{
		if (const auto* Value = Request.Get(TEXT("playing"), EVaCuusJsValueKind::Bool))
		{
			bSkyRequested = Value->bBool;
			UpdateMotion();
		}
	}
	else if (bSceneReady && (Event == TEXT("party") || Event == TEXT("inspect")))
	{
		if (Event == TEXT("party"))
		{
			const auto* Count = Request.Get(TEXT("size"), EVaCuusJsValueKind::Number);
			int32 Index, Suit[3];
			if (!Count || !(Count->Number >= 1 && Count->Number <= 3) || double(int32(Count->Number)) != Count->Number ||
				!Request.Index(TEXT("leader"), Index) || Index >= Count->Number ||
				!Request.Index(TEXT("slot0"), Suit[0]) || !Request.Index(TEXT("slot1"), Suit[1]) ||
				!Request.Index(TEXT("slot2"), Suit[2])) return;
			Size = int32(Count->Number);
			Leader = Index;
			for (int32 I = 0; I < 3; ++I) Skins[I] = Suit[I];
		}
		else
		{
			int32 Preset;
			if (!Request.Index(TEXT("light"), Preset) || Preset == Lighting) return;
			Lighting = Preset;
		}
		bSceneReady = ArrangeParty();
		if (!bSceneReady) SendReady();
		UpdateMotion();
	}
}

void UVaCuusExpedition::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (bLoadedDocument && bLastVideo != bool(Sky && Sky->HasVideoFrame())) SendReady();
}

void UVaCuusExpedition::OnUnregister()
{
	bLoadedDocument = false;
	if (Feedback) Feedback->Unbind();
	if (Settings)
	{
		Settings->OnSettingsChanged.RemoveDynamic(this, &UVaCuusExpedition::OptionsChanged);
		Settings->RevertSettings();
	}
	if (auto* View = Document.Get())
	{
		View->OnJsEvent.RemoveDynamic(this, &UVaCuusExpedition::OnRequest);
		View->OnLoadCompleted.RemoveAll(this);
	}
	Document.Reset();
	Super::OnUnregister();
}
