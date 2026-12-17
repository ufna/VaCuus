// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
#include "CoreMinimal.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Modules/ModuleManager.h"
#include "UnrealClient.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SWidget.h"
#include <time.h>

namespace
{
double ThreadUs()
{
	timespec Now{};
	clock_gettime(CLOCK_THREAD_CPUTIME_ID, &Now);
	return Now.tv_sec * 1e6 + Now.tv_nsec / 1000.;
}

class FUiBenchModule final : public FDefaultGameModuleImpl
{
	TStrongObjectPtr<UWidget> Root;
	TArray<UImage*> Items;
	TArray<double> Samples;
	int Frame = 0;
	double Start = 0.;
	bool bAnimated = false;
	static constexpr int Warmup = 240;
	static constexpr int Measure = 600;

	void Mount(UGameViewportClient& Viewport)
	{
		auto* Owner = Viewport.GetWorld()->GetGameInstance();
		bAnimated = FParse::Param(FCommandLine::Get(), TEXT("Animate"));
		FString ClassPath;
		if (FParse::Value(FCommandLine::Get(), TEXT("WidgetClass="), ClassPath))
		{
			UClass* Class = LoadClass<UWidget>(nullptr, *ClassPath);
			checkf(Class, TEXT("Cannot load adapter"));
			Root.Reset(NewObject<UWidget>(Owner, Class));
			auto* Load = Root->FindFunctionChecked(TEXT("LoadDocument"));
			check(Load->NumParms == 1 && CastField<FStrProperty>(Load->ChildProperties) && Load->ParmsSize == sizeof(FString));
			FString File;
			verify(FParse::Value(FCommandLine::Get(), TEXT("Document="), File));
			Root->ProcessEvent(Load, &File);
		}
		else if (!FParse::Param(FCommandLine::Get(), TEXT("Empty")))
		{
			auto* Panel = NewObject<UCanvasPanel>(Owner);
			Root.Reset(Panel);
			for (int i = 0; i < 192; ++i)
			{
				auto* Image = NewObject<UImage>(Panel);
				Image->SetColorAndOpacity(FLinearColor::FromSRGBColor(FColor(24, 180, 214)));
				auto* Slot = Panel->AddChildToCanvas(Image);
				Slot->SetPosition({ 24. + 76 * (i % 16), 24. + 54 * (i / 16) });
				Slot->SetSize({ 58., 34. });
				Items.Add(Image);
			}
		}
		if (Root.IsValid())
		{
			Viewport.AddViewportWidgetContent(Root->TakeWidget(), 100);
		}
		Samples.Reserve(Measure);
	}

	void Begin()
	{
		Start = ThreadUs();
		if (!GEngine || !GEngine->GameViewport || !GEngine->GameViewport->GetWorld()) return;
		if (!Frame) Mount(*GEngine->GameViewport);
		++Frame;
		if (bAnimated && Items.Num())
		{
			const float Phase = FMath::Frac(FPlatformTime::Seconds());
			const float Opacity = 0.55f + 0.45f * FMath::Abs(2 * Phase - 1);
			for (UImage* Item : Items) Item->SetRenderOpacity(Opacity);
		}
	}

	void End()
	{
		const double CpuUs = ThreadUs() - Start;
		if (!Frame) return;
		if (Frame == 75 || Frame == 115)
		{
			const auto File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / FString::Printf(TEXT("check%d.png"), Frame));
			FScreenshotRequest::RequestScreenshot(File, true, false);
		}
		if (Frame <= Warmup) return;
		Samples.Add(CpuUs);
		if (Samples.Num() == Measure)
		{
			FString Csv;
			for (double Us : Samples) Csv += FString::Printf(TEXT("%.3f\n"), Us);
			verify(FFileHelper::SaveStringToFile(Csv, *(FPaths::ProjectSavedDir() / TEXT("cpu.csv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
			FPlatformMisc::RequestExit(false);
		}
	}

public:
	virtual void StartupModule() override
	{
		if (!FParse::Param(FCommandLine::Get(), TEXT("UiBench"))) return;
		FCoreDelegates::OnBeginFrame.AddRaw(this, &FUiBenchModule::Begin);
		FCoreDelegates::OnEndFrame.AddRaw(this, &FUiBenchModule::End);
	}

	virtual void ShutdownModule() override
	{
		FCoreDelegates::OnBeginFrame.RemoveAll(this);
		FCoreDelegates::OnEndFrame.RemoveAll(this);
		Root.Reset();
	}
};
}

IMPLEMENT_PRIMARY_GAME_MODULE(FUiBenchModule, UiBench, "UiBench");
