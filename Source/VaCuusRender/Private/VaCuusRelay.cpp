// Copyright 2027 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusRelay.h"

#include "VaCuusDefines.h"
#include "VaCuusFjord.h"
#include "VaCuusView.h"
#include "VaCuusWorldComponent.h"

#include "Engine/World.h"
#include "UnrealClient.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#if __has_include("FXSystemComponent.h")
#include "FXSystemComponent.h"
#else
#include "Particles/ParticleSystemComponent.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(VaCuusRelay)

namespace VaCuusVault
{
UFXSystemComponent* CreatePanelBurst(USceneComponent* Panel);
}

AVaCuusRelay::AVaCuusRelay()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("RelayRig")));
}

AActor* AVaCuusRelay::Spawn(UWorld* World, UVaCuusView* Overlay)
{
	check(IsInGameThread());
	auto* Player = World ? World->GetFirstPlayerController() : nullptr;
	if (!Player || !IsValid(Overlay) || !World->IsGameWorld()) return nullptr;
	auto* Rig = World->SpawnActor<AVaCuusRelay>();
	if (!Rig) return nullptr;
#if WITH_EDITOR
	if (auto* Scene = World->SpawnActor<AVaCuusFjord>())
	{
		if (Scene->Build())
		{
			Rig->Fjord = Scene;
			Rig->AddTickPrerequisiteActor(Scene);
			Scene->SetNight(true);
		}
		else Scene->Destroy();
	}
#endif
	Rig->HUD = Overlay;
	Rig->bTour = FParse::Param(FCommandLine::Get(), TEXT("VaCuusRelayTour"));
	Rig->bRecord = Rig->bTour && FParse::Param(FCommandLine::Get(), TEXT("VaCuusRelayFrames"));
	Overlay->OnLoadCompleted.AddUObject(Rig, &AVaCuusRelay::Loaded);
	const TCHAR* Paths[] = { TEXT("Relay/dock.rml"), TEXT("Relay/chassis.rml"), TEXT("Relay/lens.rml"), TEXT("Relay/payload.rml") };
	for (const TCHAR* Path : Paths)
	{
		const bool bDock = Rig->Panels.IsEmpty();
		auto* Panel = NewObject<UVaCuusWorldComponent>(Rig);
		Panel->SetupAttachment(Rig->GetRootComponent());
		Panel->DrawSize = bDock ? FIntPoint(620, 740) : FIntPoint(760, 760);
		Panel->DocumentPath = Path;
		// The dock shares the scene pass with translucent Niagara. Late-composited
		// art has crisp edges but would cover particles between the camera and dock.
		Panel->bAfterTonemap = !bDock;
		if (!bDock) Panel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Panel->RegisterComponent();
		Rig->Panels.Add(Panel);
		auto* View = Panel->GetView();
		if (!View)
		{
			Rig->Destroy();
			return nullptr;
		}
		View->OnLoadCompleted.AddUObject(Rig, &AVaCuusRelay::Loaded);
		if (bDock) View->OnJsEvent.AddDynamic(Rig, &AVaCuusRelay::OnCommand);
	}
#if !UE_BUILD_SHIPPING
	if (auto* FX = FParse::Param(FCommandLine::Get(), TEXT("VaCuusRelayUIFX")) ? nullptr : VaCuusVault::CreatePanelBurst(Rig->Panels[0]))
	{
		FX->SetTranslucentSortPriority(10);
		if (Rig->Panels[0]->BindPanelEffect(FX, 100, FVector2D(.90, .5), 6.f)) Rig->Sparks = FX;
	}
#endif
	Rig->UpdateLayout();
	UE_LOG(LogVaCuus, Display, TEXT("Gear Relay: four world panels, FX=%s, tour=%d"),
		Rig->Sparks.IsValid() ? *Rig->Sparks->GetClass()->GetName() : TEXT("UI fallback"), Rig->bTour);
	return Rig;
}

void AVaCuusRelay::EndPlay(const EEndPlayReason::Type Reason)
{
	check(IsInGameThread());
	if (HUD.IsValid()) HUD->OnLoadCompleted.RemoveAll(this);
	for (const auto& Panel : Panels)
	{
		if (auto* View = Panel->GetView())
		{
			View->OnJsEvent.RemoveDynamic(this, &AVaCuusRelay::OnCommand);
			View->OnLoadCompleted.RemoveAll(this);
		}
	}
	if (Fjord.IsValid() && !GetWorld()->bIsTearingDown) Fjord->Destroy();
	Super::EndPlay(Reason);
}

void AVaCuusRelay::Loaded(UVaCuusView* View, bool bLoaded)
{
	if (bLoaded) Sync(View);
	else { UE_LOG(LogVaCuus, Warning, TEXT("Gear Relay failed to load a document")); }
}

void AVaCuusRelay::Sync(UVaCuusView* View)
{
	if (!View || !View->IsViewValid()) return;
	using V = FVaCuusJsValue;
	View->CallJs(TEXT("vacuus.syncRelay"), {V::MakeNumber(Current), V::MakeNumber(Equipped), V::MakeBool(bOpen),
		V::MakeBool(bQuiet), V::MakeBool(Sparks.IsValid()), V::MakeNumber(Shot)});
}

void AVaCuusRelay::OnCommand(FName Name, const TArray<FVaCuusJsKeyValue>& Payload)
{
	check(IsInGameThread());
	if (Name != TEXT("relay") || Payload.Num() != 1 || Panels.Num() != 4) return;
	const auto& Arg = Payload[0];
	if (Arg.Key == TEXT("layers") && Arg.Value.Kind == EVaCuusJsValueKind::Bool) bOpen = Arg.Value.bBool;
	else if (Arg.Key == TEXT("quiet") && Arg.Value.Kind == EVaCuusJsValueKind::Bool)
	{
		bQuiet = Arg.Value.bBool;
		if (bQuiet)
		{
			Shot = 0;
			bAwaitingBurst = false;
			if (Sparks.IsValid()) Sparks->DeactivateImmediate();
		}
		if (Fjord.IsValid()) Fjord->SetActorTickEnabled(!bQuiet);
	}
	else if ((Arg.Key == TEXT("preview") || Arg.Key == TEXT("equip")) && Arg.Value.Kind == EVaCuusJsValueKind::Number)
	{
		const double Value = Arg.Value.Number;
		if (Value != 0 && Value != 1 && Value != 2) return;
		Current = int32(Value);
		bOpen = Current != Equipped;
		if (Arg.Key == TEXT("equip"))
		{
			Equipped = Current;
			bOpen = false;
			if (!bQuiet)
			{
				++Shot;
				if (auto* FX = Sparks.Get())
				{
					FX->DeactivateImmediate();
					Panels[0]->BindPanelEffect(FX, 100 + Current, FVector2D(.90, .5), 6.f);
					FX->Activate(true);
					bAwaitingBurst = true;
				}
			}
		}
	}
	else return;
	Sync(HUD.Get());
	for (const auto& Panel : Panels) Sync(Panel->GetView());
}

void AVaCuusRelay::UpdateLayout()
{
	auto* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || Panels.Num() != 4) return;
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	if (Fjord.IsValid())
	{
		Eye = Fjord->GetActorLocation();
		Look = Fjord->GetActorRotation();
	}
	SetActorLocationAndRotation(Eye, Look);
	int32 Width = 0, Height = 0;
	PC->GetViewportSize(Width, Height);
	const double Distance = Height > 0 ? 600. * FMath::Max(1., Width * 9. / (Height * 16.)) : 600.;
	const float Open = FMath::SmoothStep(0.f, 1.f, Separation);
	const double Sway = FMath::Sin(Clock * .84);
	const double Lift = FMath::Sin(Clock * 1.24);
	Panels[0]->SetRelativeLocationAndRotation(FVector(Distance + 3, -224 + 5*Sway, 4*Lift), FRotator(2, 163 + 3*Sway, -2));
	Panels[0]->SetRelativeScale3D(FVector(.486));
	// Separate real meshes along a tilted axis. Each panel keeps its own
	// render target, so moving a static plane costs no UI layout or repaint.
	for (int32 Index = 1; Index < 4; ++Index)
	{
		const int32 Z = 2 - Index;
		const double Depth = Z * (22 + 60 * Open);
		const double Y = 141 + Z * (10 + 96 * Open) + 8 * Sway;
		const double Pitch = Index == 3 ? 0 : -5 - 8 * Open;
		const double Yaw = 180 + (Index == 3 ? -6 : 7 + 31 * Open) + 5 * Sway;
		auto* Panel = Panels[Index].Get();
		Panel->SetRelativeLocationAndRotation(FVector(Distance + 30 + Depth, Y, 3 - Z*Open*22 + 6*Lift),
			FRotator(Pitch, Yaw, Index == 3 ? 2 * Lift : 0));
		Panel->SetRelativeScale3D(FVector(.494));
	}
}

bool AVaCuusRelay::Press(int32 MeasureId)
{
	auto* Panel = Panels[0].Get();
	FVector Local;
	if (!Panel->GetPanelAnchor(MeasureId, FVector2D(.5, .5), 0.f, Local)) return false;
	const FVector Origin = GetActorLocation();
	const FVector Target = Panel->GetComponentTransform().TransformPosition(Local);
	const FVector Ray = (Target - Origin).GetSafeNormal();
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Origin, Target + Ray * 5, ECC_Visibility) ||
		Hit.GetComponent() != Panel) return false;
	return Panel->SendPanelRay(EVaCuusRayPhase::Press, Origin, Ray, 0, 0)
		&& Panel->SendPanelRay(EVaCuusRayPhase::Release, Origin, Ray, 0, 0);
}

void AVaCuusRelay::Tour(float Seconds)
{
	// Exercise the same collision, hit testing and input queue as controller rays.
	struct FBeat { float At; int32 Key; };
	static constexpr FBeat Steps[] = {{.85f,103},{2.1f,101},{3.55f,103},{4.8f,102},{6.1f,103},{7.55f,100}};
	TourTime += Seconds;
	if (Beat >= UE_ARRAY_COUNT(Steps)) return;
	if (TourTime >= Steps[Beat].At)
	{
		const int32 Key = Steps[Beat++].Key;
		if (Press(Key)) { UE_LOG(LogVaCuus, Display, TEXT("Gear Relay: world ray hit %d"), Key); }
		else { UE_LOG(LogVaCuus, Warning, TEXT("Gear Relay: world ray missed %d"), Key); }
	}
}

void AVaCuusRelay::Tick(float Seconds)
{
	Super::Tick(Seconds);
	check(IsInGameThread());
	if (Panels.Num() != 4) return;
	const float Target = bOpen ? 1.f : 0.f;
	if (!bQuiet) Clock += Seconds;
	Separation = bQuiet ? Target : FMath::FInterpConstantTo(Separation, Target, Seconds, 1.65f);
	UpdateLayout();
	if (bAwaitingBurst && Sparks.IsValid() && Sparks->IsActive())
	{
		bAwaitingBurst = false;
		UE_LOG(LogVaCuus, Log, TEXT("Gear Relay: active Niagara at measure %d, location %s"),
			100 + Equipped, *Sparks->GetRelativeLocation().ToString());
	}
	if (bTour)
	{
		Tour(Seconds);
		if (bRecord && TourTime < 10.f && !GIsDumpingMovie && !FScreenshotRequest::IsScreenshotRequested())
		{
			FScreenshotRequest::RequestScreenshot(TEXT("RelayFrame"), true, true);
		}
	}
	else if (auto* PC = GetWorld()->GetFirstPlayerController())
	{
		const auto Pressed = [PC](const FKey& Key) { return PC->WasInputKeyJustPressed(Key); };
		const bool bNext = Pressed(EKeys::Down) || Pressed(EKeys::Gamepad_DPad_Down);
		if (bNext || Pressed(EKeys::Up) || Pressed(EKeys::Gamepad_DPad_Up))
		{
			if (auto* View = Panels[0]->GetView())
			{
				View->CallJs(TEXT("vacuus.focusModule"), {FVaCuusJsValue::MakeNumber((Current + (bNext ? 1 : 2)) % 3)});
			}
		}
		if (Pressed(EKeys::Enter) || Pressed(EKeys::Gamepad_FaceButton_Bottom)) Press(100 + Current);
		if (Pressed(EKeys::L) || Pressed(EKeys::Gamepad_FaceButton_Left)) Press(103);
		if (Pressed(EKeys::F) || Pressed(EKeys::Gamepad_FaceButton_Top)) Press(104);
	}
}
