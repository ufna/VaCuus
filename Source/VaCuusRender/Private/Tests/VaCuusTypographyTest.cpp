// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "VaCuusEngine.h"
#include "VaCuusRecordingRenderInterface.h"
#include "VaCuusReplayRenderer.h"
#include "RenderingThread.h"
#include "RHICommandList.h"
#include "RHIGPUReadback.h"
#include <RmlUi/Core.h>

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusTypographyTest, "VaCuus.Font.Typography",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusTypographyTest::RunTest(const FString& Parameters)
{
	if (!TestFalse(TEXT("RmlUi is down before the test"), FVaCuusEngine::Get().IsInitialized()))
		return false;
	TArray<uint8> Font;
	if (!TestTrue(TEXT("Unreal Arabic font fixture"), FFileHelper::LoadFileToArray(Font,
		*(FPaths::EngineContentDir() / TEXT("Slate/Fonts/NotoNaskhArabicUI-Regular.ttf")))))
		return false;
	FVaCuusRecordingRenderInterface Recorder;
	FVaCuusEngine::Get().SetRenderInterface(&Recorder);
	const bool bInitialized = FVaCuusEngine::Get().Initialize();
	Rml::Context* Context = nullptr;
	ON_SCOPE_EXIT
	{
		if (Context) Rml::RemoveContext("vacuus_typography");
		if (bInitialized) FVaCuusEngine::Get().Shutdown();
		FVaCuusEngine::Get().SetRenderInterface(nullptr);
	};
	if (!TestTrue(TEXT("Initialize"), bInitialized)) return false;
	Context = Rml::CreateContext("vacuus_typography", {800, 200});
	if (!TestNotNull(TEXT("Context"), Context)) return false;
	if (!TestTrue(TEXT("Arabic fallback registered"), Rml::LoadFontFace({Font.GetData(), size_t(Font.Num())},
		"VaCuusArabic", Rml::Style::FontStyle::Normal, Rml::Style::FontWeight::Normal, true)))
		return false;
	auto* Engine = Rml::GetFontEngineInterface();
	const auto Face = Engine->GetFontFaceHandle("latolatin", Rml::Style::FontStyle::Normal, Rml::Style::FontWeight::Normal, 32);
	if (!TestTrue(TEXT("Primary Latin face"), Face != 0)) return false;

	const Rml::String Language = "ar";
	Rml::TextShapingContext Shaping{Language};
	Shaping.text_direction = Rml::Style::Direction::Ltr;
	auto Draw = [&](const Rml::String& Text)
	{
		const int32 Width = Engine->GetStringWidth(Face, Text, Shaping);
		Rml::TexturedMeshList Meshes;
		const int32 Drawn = Engine->GenerateString(Context->GetRenderManager(), Face, 0, Text,
			{0.f, 40.f}, Rml::ColourbPremultiplied(255, 255), 1.f, Shaping, Meshes);
		TestEqual(TEXT("Measurement matches generated geometry"), Drawn, Width);
		TArray<float> Tops;
		for (const auto& Mesh : Meshes)
			for (size_t I = 0; I + 3 < Mesh.mesh.vertices.size(); I += 4)
				Tops.Add(Mesh.mesh.vertices[I].position.y);
		return Tops;
	};

	// Alef does not join the following beh. Their distinct tops identify both
	// glyphs independently of atlas packing and subpixel offsets in X.
	const Rml::String Alef = "\xd8\xa7";
	const Rml::String Beh = "\xd8\xa8";
	const auto A = Draw(Alef);
	const auto B = Draw(Beh);
	const auto Ltr = Draw("A" + Alef + Beh);
	Shaping.text_direction = Rml::Style::Direction::Rtl;
	const auto Rtl = Draw("A" + Alef + Beh);
	const auto Joined = Draw(Beh + Beh);
	if (!TestTrue(TEXT("All test characters produced quads"), A.Num() == 1 && B.Num() == 1 &&
		Ltr.Num() == 3 && Rtl.Num() == 3 && Joined.Num() == 2)) return false;
	TestTrue(TEXT("Fallback face supplies distinct glyphs"), A[0] != B[0]);
	TestTrue(TEXT("LTR base places Arabic after Latin in visual order"), Ltr[1] == B[0] && Ltr[2] == A[0]);
	TestTrue(TEXT("RTL base places Arabic before Latin in visual order"), Rtl[0] == B[0] && Rtl[1] == A[0]);
	TestTrue(TEXT("Contextual initial and final beh differ"), Joined[0] != Joined[1]);

	Shaping.text_direction = Rml::Style::Direction::Ltr;
	Shaping.font_rendering = Rml::Style::FontRendering::Shaped;
	TestEqual(TEXT("LatoLatin ffi ligature uses one quad"), Draw("ffi").Num(), 1);

#if __has_include("ThirdParty/msdfgen/msdfgen.cpp")
	const char* Source = R"(<rml><head><style>body{display:block;font-family:LatoLatin;font-size:32px;color:#ffffff;font-rendering:msdf;}
div{display:block;}</style></head><body><div>ATM</div></body></rml>)";
	auto* Document = Context->LoadDocumentFromMemory(Source, "vacuus://typography.rml");
	if (!TestNotNull(TEXT("MSDF document"), Document)) return false;
	Document->Show();
	Recorder.BeginFrame({800, 200});
	Context->Update();
	Context->Render();
	auto Frame = Recorder.EndFrameAndPublish();
	if (!TestTrue(TEXT("MSDF frame recorded"), Frame.IsValid())) return false;
	int32 Multi = 0, Inside = 0, Outside = 0;
	for (const auto& Pair : Frame->NewTextures)
	{
		if (!Pair.Value.bMsdf) continue;
		const auto& Bytes = Pair.Value.RGBA;
		for (int32 I = 0; I + 3 < Bytes.Num(); I += 4)
		{
			if (Bytes[I + 3] != 255) continue;
			const int32 R = Bytes[I], G = Bytes[I + 1], Bc = Bytes[I + 2];
			const int32 Median = R + G + Bc - FMath::Min3(R, G, Bc) - FMath::Max3(R, G, Bc);
			if (R != G || G != Bc) ++Multi;
			if (Median > 160) ++Inside;
			if (Median < 64) ++Outside;
		}
	}
	TestTrue(TEXT("Inherited MSDF creates a labelled multichannel atlas"), Multi > 5);
	TestTrue(TEXT("Median separates ink from the outside"), Inside > 5 && Outside > Inside);

	if (!GUsingNullRHI)
	{
		// The atlas is opaque and multi-coloured. The decoded text must instead
		// have antialiased coverage and equal premultiplied white channels.
		int32 Ink = 0, Edge = 0, ColourLeak = 0;
		ENQUEUE_RENDER_COMMAND(VaCuusTypographyReadback)
		([&Frame, &Ink, &Edge, &ColourLeak](FRHICommandListImmediate& RHICmdList)
		{
			FVaCuusReplayRenderer Replayer;
			Replayer.Replay(RHICmdList, *Frame);
			if (FRHITexture* Target = Replayer.GetOutputRT())
			{
				RHICmdList.Transition(FRHITransitionInfo(Target, ERHIAccess::SRVMask, ERHIAccess::CopySrc));
				FRHIGPUTextureReadback Readback(TEXT("VaCuusTypographyReadback"));
				Readback.EnqueueCopy(RHICmdList, Target);
				RHICmdList.SubmitAndBlockUntilGPUIdle();
				int32 Pitch = 0;
				if (Readback.IsReady())
				{
					if (const auto* Pixels = static_cast<const FColor*>(Readback.Lock(Pitch)))
					{
						for (int32 Y = 0; Y < 200; ++Y)
							for (int32 X = 0; X < 800; ++X)
							{
								const auto Pixel = Pixels[Y * Pitch + X];
								if (Pixel.A >= 128) ++Ink;
								if (Pixel.A > 8 && Pixel.A < 247) ++Edge;
								if (Pixel.R != Pixel.A || Pixel.G != Pixel.A || Pixel.B != Pixel.A) ++ColourLeak;
							}
						Readback.Unlock();
					}
				}
			}
			Replayer.ReleaseResources();
		});
		FlushRenderingCommands();
		TestTrue(FString::Printf(TEXT("MSDF glyphs cover ink (%d pixels), with antialiased edges (%d)"), Ink, Edge),
			Ink > 150 && Ink < 1100 && Edge > 10);
		TestEqual(TEXT("Distance channels do not leak into white text"), ColourLeak, 0);
	}
#endif
	return true;
}

#endif
