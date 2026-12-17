// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"
#include "VaCuusCaptureHarness.h"
#include "VaCuusTestClock.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"

#include "Serialization/JsonSerializer.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING && !UE_BUILD_TEST

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusPreviewParityTest, "VaCuus.Render.PreviewParity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusPreviewParityTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusCaptureHarness;
	check(IsInGameThread());
	const TCHAR* Args = FCommandLine::Get();
	FString Capture;
	const bool bExport = FParse::Value(Args, TEXT("VaCuusCaptureId="), Capture);
	if (GUsingNullRHI)
	{
		if (bExport) AddError(TEXT("Preview parity needs a GPU readback, remove -nullrhi"));
		else AddInfo(TEXT("Preview parity requires a rendering RHI"));
		return !bExport;
	}

	FIntPoint Size(320,180);
	FString Path(TEXT("Tests/preview_parity.rml"));
	int32 Frames = 8;
	if (bExport)
	{
		FGuid Id;
		if (!FGuid::ParseExact(Capture, EGuidFormats::Digits, Id) ||
			!FParse::Value(Args, TEXT("VaCuusDocument="), Path) ||
			!Path.EndsWith(TEXT(".rml")) || !FPaths::IsRelative(Path) || Path.Contains(TEXT("..")) ||
			!FParse::Value(Args,TEXT("VaCuusWidth="), Size.X) || !FParse::Value(Args,TEXT("VaCuusHeight="), Size.Y) ||
			Size.X < 1 || Size.Y < 1 || Size.X > 8192 || Size.Y > 8192 || int64(Size.X) * Size.Y > 16777216 ||
			!FParse::Value(Args,TEXT("VaCuusPulses="), Frames) || Frames < 1 || Frames > 3601)
		{
			AddError(TEXT("Invalid Preview parity request"));
			return false;
		}
	}
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("Automation/VaCuus");
	const bool bReplay = bExport && FParse::Param(Args, TEXT("VaCuusReplay"));
	TArray<TSharedPtr<FJsonValue>> Actions;
	TArray<TSharedPtr<FJsonValue>> Trace;
	int32 Cursor = 0;
	if (bReplay)
	{
		const FString File = Dir / (Capture + TEXT(".actions"));
		FString Raw;
		if (IFileManager::Get().FileSize(*File) > 2 * 1024 * 1024 ||
			!FFileHelper::LoadFileToString(Raw, *File) ||
			!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Raw), Actions) || Actions.Num() > 512)
		{
			AddError(TEXT("Invalid replay input"));
			return false;
		}
	}
	if (!TestFalse(TEXT("Requires an isolated editor"), FVaCuusEngine::Get().IsInitialized())) return false;
	if (bExport) VaCuusTestClock::SetPreviewTick(0);
	ON_SCOPE_EXIT { if (bExport) VaCuusTestClock::SetPreviewTick(-1); };
	FVaCuusModule& Module = FVaCuusModule::Get();
	FVaCuusUIThread* Thread = Module.GetOrStartUIThread();
	if (!TestNotNull(TEXT("UI thread"), Thread)) return false;
	ON_SCOPE_EXIT { Module.StopUIThread(); };
	const auto Sink = MakeShared<FCaptureSink>();
	const auto Status = MakeShared<FVaCuusViewStatus>();
	const uint32 Id = Thread->AllocateViewId();
	Thread->EnqueueAddView(Id, MakeUnique<FVaCuusRmlDocumentHost>(Sink), Size, Status);
	Thread->EnqueueLoadDocumentFile(Id, Path, 1);
	for (int32 Tick = 0; Tick < Frames; ++Tick)
	{
		if (bExport) VaCuusTestClock::SetPreviewTick(Tick);
		TArray<TSharedRef<FVaCuusAgentQuery>> Pending;
		while (Cursor < Actions.Num())
		{
			const TSharedPtr<FJsonObject>* Step = nullptr;
			int32 Frame = 0;
			if (!Actions[Cursor]->TryGetObject(Step) || !(*Step)->TryGetNumberField(TEXT("tick"), Frame) || Frame < Tick)
			{
				AddError(TEXT("Invalid scenario timeline"));
				return false;
			}
			if (Frame != Tick) break;
			auto Action = MakeShared<FVaCuusAgentQuery>();
			FJsonSerializer::Serialize(Step->ToSharedRef(), TJsonWriterFactory<>::Create(&Action->Request));
			Thread->EnqueueAgent(Id, Action);
			Pending.Add(Action);
			++Cursor;
		}
		if (!TestTrue(TEXT("Capture pulse"), RunFrames(*Thread, 1))) return false;
		for (const auto& Entry : Pending)
		{
			TSharedPtr<FJsonObject> Response;
			if (!Entry->Ready.load(std::memory_order_acquire) ||
				!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Entry->Response), Response))
			{
				AddError(FString::Printf(TEXT("Replay action incomplete at tick %d"), Tick));
				return false;
			}
			Trace.Add(MakeShared<FJsonValueObject>(Response));
		}
	}
	if (bReplay)
	{
		FString Raw;
		FJsonSerializer::Serialize(Trace, TJsonWriterFactory<>::Create(&Raw));
		if (!TestEqual(TEXT("All steps reached"), Cursor, Actions.Num()) ||
			!TestTrue(TEXT("Trace written"), FFileHelper::SaveStringToFile(Raw, *(Dir / (Capture + TEXT(".trace"))),
				FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))) return false;
	}
	FlushRenderingCommands();
	if (!TestTrue(TEXT("Document loaded"), Status->LoadCompletedSerial.load() == 1 &&
		Status->LoadResult.load() == uint8(EVaCuusLoadResult::Succeeded)) ||
		!TestTrue(TEXT("Published frame"), !Sink->Buffers.IsEmpty())) return false;

	TArray<FColor> Pixels = Draw(*Sink, 1, Size);
	if (!TestEqual(TEXT("GPU readback"), Pixels.Num(), Size.X * Size.Y)) return false;
	if (!bExport)
	{
		TestEqual(TEXT("Blue middle track"), Pixels[32 * Size.X + 160], FColor(90,232,255));
		TestEqual(TEXT("Spanning second row"), Pixels[96 * Size.X + 160], FColor(240,82,72));
		return true;
	}

	// The RT stores premultiplied bytes. Both PNGs must use straight alpha.
	for (FColor& Pixel : Pixels)
	{
		if (Pixel.A == 0 || Pixel.A == 255) continue;
		auto Straight = [Alpha = int32(Pixel.A)](uint8 C) { return uint8(FMath::Min(255,(C * 255 + Alpha/2) / Alpha)); };
		Pixel.R = Straight(Pixel.R);
		Pixel.G = Straight(Pixel.G);
		Pixel.B = Straight(Pixel.B);
	}
	TArray64<uint8> Encoded;
	FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Encoded);
	IFileManager::Get().MakeDirectory(*Dir, true);
	return TestTrue(TEXT("Capture written"), !Encoded.IsEmpty() &&
		FFileHelper::SaveArrayToFile(Encoded, *(Dir / (Capture + TEXT(".png")))));
}

#endif
