// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusBundleMount.h"
#include "VaCuusCaptureHarness.h"
#include "VaCuusRecordingRenderInterface.h"

#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Modules/ModuleManager.h"

#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/SystemInterface.h>

#if WITH_DEV_AUTOMATION_TESTS

namespace VaCuusAlphaMaskTest
{
/** A PNG whose alpha differs in every neighbouring texel and whose colour must not survive the decode. */
static bool MountPng(FIntPoint Size, TArray<uint8>& OutCoverage)
{
	TArray<uint8> Pixels;
	for (int32 Index = 0; Index < Size.X * Size.Y; ++Index)
	{
		OutCoverage.Add(uint8(Index * 13));
		Pixels.Append({uint8(Index * 7 + 3), uint8(Index * 5 + 90), uint8(255 - Index), OutCoverage.Last()});
	}

	const TSharedPtr<IImageWrapper> Encoder =
		FModuleManager::LoadModuleChecked<IImageWrapperModule>("ImageWrapper").CreateImageWrapper(EImageFormat::PNG);
	if (!Encoder.IsValid() || !Encoder->SetRaw(Pixels.GetData(), Pixels.Num(), Size.X, Size.Y, ERGBFormat::RGBA, 8))
	{
		return false;
	}
	TArray64<uint8> Payload = Encoder->GetCompressed();
	VaCuusBundleFormat::FCookedIndex Index;
	Index.PayloadSize = Payload.Num();
	Index.Entries.Add({TEXT("mask-test/icon.png"), 0, Payload.Num()});
	return !Payload.IsEmpty() && FVaCuusBundleMountTable::MountTransient(TEXT("AlphaMaskTest"),
		TEXT("in-memory mask fixture"), MoveTemp(Index), MoveTemp(Payload));
}
} // namespace VaCuusAlphaMaskTest

/**
 * `<img src="mask://<path>">`: one coverage byte per texel from the decode to the GPU.
 *
 * The decode half needs no RHI and runs everywhere. The GPU half compares the mask with the
 * RGBA8 texture it replaces, the same coverage in all four channels, under a translucent tint.
 * It draws the mask through both upload paths, because each computes its own row pitch. The
 * width is odd so that a pitch taken from the wrong texel size shears the rows.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusAlphaMaskTest, "VaCuus.Render.Texture.AlphaMask",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusAlphaMaskTest::RunTest(const FString& Parameters)
{
	FVaCuusEngine& Engine = FVaCuusEngine::Get();
	if (!TestFalse(TEXT("RmlUi is down before the test"), Engine.IsInitialized()) ||
		!TestTrue(TEXT("Initialized"), Engine.Initialize()))
	{
		return false;
	}
	ON_SCOPE_EXIT { Engine.Shutdown(); };

	const FIntPoint Size(17, 8);
	const int32 NumTexels = Size.X * Size.Y;
	TArray<uint8> Coverage;
	if (!TestTrue(TEXT("Mounted the PNG in a bundle"), VaCuusAlphaMaskTest::MountPng(Size, Coverage)))
	{
		return false;
	}
	ON_SCOPE_EXIT { FVaCuusBundleMountTable::UnmountBundle(TEXT("AlphaMaskTest")); };

	// The document directory must not be joined in front of the scheme.
	Rml::String Joined;
	Rml::GetSystemInterface()->JoinPath(Joined, "HUD/panel.rml", "mask://mask-test/icon.png");
	TestTrue(TEXT("mask:// reaches the recorder verbatim"), Joined == "mask://mask-test/icon.png");

	FVaCuusRecordingRenderInterface Recorder;
	Recorder.BeginFrame(Size);
	Rml::Vector2i MaskDimensions(0, 0);
	Rml::Vector2i ColorDimensions(0, 0);
	const Rml::TextureHandle Mask = Recorder.LoadTexture(MaskDimensions, Joined);
	const Rml::TextureHandle Color = Recorder.LoadTexture(ColorDimensions, "mask-test/icon.png");
	Recorder.EndFrameAndPublish();
	if (!TestTrue(TEXT("Both sources loaded"), Mask != 0 && Color != 0 && Mask != Color) ||
		!TestTrue(TEXT("Decodes completed"), Recorder.WaitForTextureDecodes(FTimespan::FromSeconds(30.0))))
	{
		return false;
	}
	TestTrue(TEXT("The mask reports the image size to layout"), MaskDimensions == Rml::Vector2i(Size.X, Size.Y));
	TestEqual(TEXT("The budget counts one byte per mask texel and four per color texel"),
		Recorder.GetTrackedTextureBytes(), uint64(NumTexels) * 5);

	Recorder.BeginFrame(Size);
	TUniquePtr<FVaCuusCommandBuffer> Buffer = Recorder.EndFrameAndPublish();
	if (!TestTrue(TEXT("Both payloads arrived"), Buffer && Buffer->NewTextures.Contains(Mask) && Buffer->NewTextures.Contains(Color)))
	{
		return false;
	}
	const FVaCuusTextureData& ColorData = Buffer->NewTextures.FindChecked(Color);
	TestTrue(TEXT("The same file without the scheme stays RGBA8"), !ColorData.bAlphaMask && ColorData.RGBA.Num() == NumTexels * 4);
	FVaCuusTextureData& MaskData = Buffer->NewTextures.FindChecked(Mask);
	TestTrue(TEXT("The payload is a mask"), MaskData.bAlphaMask);
	TestTrue(TEXT("The payload is the alpha channel, texel for texel"), MaskData.RGBA == Coverage);

	Recorder.BeginFrame(Size);
	Recorder.ReleaseTexture(Mask);
	Recorder.EndFrameAndPublish();
	TestEqual(TEXT("Releasing the mask leaves the color texture tracked"), Recorder.GetTrackedTextureBytes(), uint64(NumTexels) * 4);

	if (GUsingNullRHI)
	{
		AddInfo(TEXT("GPU readback skipped under NullRHI."));
		return true;
	}

	FVaCuusGeometryData& Geometry = Buffer->NewGeometry.Add(1);
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const FVector2f UV(Index & 1 ? 1.0f : 0.0f, Index & 2 ? 1.0f : 0.0f);
		Geometry.Vertices.Add(FVaCuusVertex{UV * FVector2f(Size), FColor(60, 120, 180, 200), UV});
	}
	Geometry.Indices = {0, 1, 2, 2, 1, 3};
	FVaCuusCommand& Draw = Buffer->Commands.AddDefaulted_GetRef();
	Draw.Type = EVaCuusCommandType::DrawGeometry;
	Draw.Geometry = 1;
	Draw.Texture = FVaCuusTextureHandle(Mask);
	VaCuusCaptureHarness::FCaptureSink Sink;
	Sink.Buffers.Add(MoveTemp(Buffer));

	const TArray<FColor> Inline = VaCuusCaptureHarness::Draw(Sink, 1, Size);

	TArray<FColor> Async;
	{
		IConsoleVariable* Threshold = IConsoleManager::Get().FindConsoleVariable(TEXT("vacuus.AsyncTextureUploadBytes"));
		const int32 Saved = Threshold->GetInt();
		Threshold->SetWithCurrentPriority(1);
		ON_SCOPE_EXIT { Threshold->SetWithCurrentPriority(Saved); };
		Async = VaCuusCaptureHarness::Draw(Sink, 1, Size, /*bStartAsyncUploads=*/true);
	}
	TestEqual(TEXT("The second draw moved the payload to the async upload"), MaskData.RGBA.Num(), 0);

	// The color payload went async with it, and an empty payload is a corrupt one to the inline path.
	Sink.Buffers[0]->NewTextures.Remove(FVaCuusTextureHandle(Color));
	MaskData.bAlphaMask = false;
	for (const uint8 Value : Coverage)
	{
		MaskData.RGBA.Append({Value, Value, Value, Value});
	}
	const TArray<FColor> Reference = VaCuusCaptureHarness::Draw(Sink, 1, Size);

	if (TestEqual(TEXT("Read back every pixel"), Reference.Num(), NumTexels))
	{
		TestTrue(TEXT("Neighbouring texels differ, so the comparison is not blank against blank"), Reference[1] != Reference[2]);
		TestTrue(TEXT("Inline R8 draws the pixels of premultiplied white RGBA8"), Inline == Reference);
		TestTrue(TEXT("Async R8 draws the pixels of premultiplied white RGBA8"), Async == Reference);
	}
	return true;
}

#endif	// WITH_DEV_AUTOMATION_TESTS
