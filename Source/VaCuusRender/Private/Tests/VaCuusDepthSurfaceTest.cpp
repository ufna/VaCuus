// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusCaptureHarness.h"
#include "VaCuusTextureRegistry.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace VaCuusDepthSurfaceTest
{
static const FString Key(TEXT("vacuus-depth-test"));

static TUniquePtr<FVaCuusCommandBuffer> Quad(FIntPoint Source, FIntPoint Size)
{
	auto Buffer = MakeUnique<FVaCuusCommandBuffer>();
	Buffer->Generation = 1;
	Buffer->ViewSize = Size;
	Buffer->NewExternalTextures.Add(1).StableId = FVaCuusTextureRegistry::IdForKey(Key);
	FVaCuusGeometryData& Geometry = Buffer->NewGeometry.Add(1);
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const FVector2f Position(Index & 1 ? Size.X : 0, Index & 2 ? Size.Y : 0);
		Geometry.Vertices.Add(FVaCuusVertex{Position, FColor::White, Position / FVector2f(Source)});
	}
	Geometry.Indices = {0, 1, 2, 2, 1, 3};
	FVaCuusCommand& Draw = Buffer->Commands.AddDefaulted_GetRef();
	Draw.Type = EVaCuusCommandType::DrawGeometry;
	Draw.Geometry = 1;
	Draw.Texture = 1;
	return Buffer;
}
} // namespace VaCuusDepthSurfaceTest

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusDepthSurfaceTest, "VaCuus.Render.ExternalTexture.DepthSurface",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusDepthSurfaceTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusDepthSurfaceTest;
	ON_SCOPE_EXIT { FVaCuusTextureRegistry::UnregisterTexture(Key); };
	auto* Target = NewObject<UTextureRenderTarget2D>();
	Target->InitCustomFormat(8, 8, PF_B8G8R8A8, true);
	Target->UpdateResourceImmediate(true);
	for (auto Alpha : {EVaCuusTextureAlpha::Auto, EVaCuusTextureAlpha::Opaque, EVaCuusTextureAlpha::Premultiplied,
		EVaCuusTextureAlpha::Straight, EVaCuusTextureAlpha::SceneCapture})
	{
		if (!TestTrue(TEXT("Register depth target"), FVaCuusTextureRegistry::RegisterTexture(Key, Target, true,
			EVaCuusTextureEncoding::DepthSurface, Alpha)))
		{
			return false;
		}
		bool bMask = false;
		ENQUEUE_RENDER_COMMAND(VaCuusDepthBinding)([&bMask](FRHICommandListImmediate&)
		{
			FVaCuusExternalTextureBinding Binding;
			bMask = FVaCuusTextureRegistry::ResolveBinding_RenderThread(FVaCuusTextureRegistry::IdForKey(Key), Binding)
				&& Binding.Encoding == EVaCuusTextureEncoding::DepthSurface && Binding.Alpha == EVaCuusTextureAlpha::Premultiplied;
		});
		FlushRenderingCommands();
		TestTrue(TEXT("Render target resolves to premultiplied surface coverage for every alpha setting"), bMask);
	}

	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("Checked the binding modes. Pixel readback requires a rendering RHI."));
		return true;
	}

	const FIntPoint View(64, 64);
	for (FIntPoint Size : {FIntPoint(448, 448), FIntPoint(448, 447), FIntPoint(1792, 1344)})
	{
		// Packed constant Z, opaque black clear. Vertical lines at x=24, at the next rect's
		// boundary (x=40) and after a five-texel guard band (x=56, rect ends at 51).
		TArray<FColor> Depth;
		const FColor Plane(128, 0, 0, 255);
		Depth.Init(Plane, Size.X * Size.Y);
		for (int32 Y = 0; Y < Size.Y; ++Y)
		{
			for (int32 X = 16; X < View.X; ++X)
			{
				if (X != 24 && X != 40 && X != 56)
				{
					Depth[Y * Size.X + X] = FColor::Black;
				}
			}
		}

		// A unit slope towards the light. Increment packed depth in base 255
		// so a decoder that only reads red cannot pass the lighting check.
		const int32 Delta = FMath::RoundToInt(65025.f / (3.f * Size.X));
		for (int32 Y = 6; Y < 20; ++Y)
		{
			for (int32 X = 0; X < View.X; ++X)
			{
				const int32 Z = 32512 - X * Delta;
				Depth[Y * Size.X + X] = FColor(Z / 255, Z % 255, 0, 0);
			}
		}

		auto* Texture = UTexture2D::CreateTransient(Size.X, Size.Y, PF_B8G8R8A8, NAME_None,
			TConstArrayView64<uint8>(reinterpret_cast<const uint8*>(Depth.GetData()), Depth.Num() * sizeof(FColor)));
		if (!TestNotNull(TEXT("Linear packed depth texture"), Texture))
		{
			return false;
		}

		Texture->SRGB = false;
		Texture->UpdateResource();
		if (!TestTrue(TEXT("Register depth source"), FVaCuusTextureRegistry::RegisterTexture(Key, Texture, false,
			EVaCuusTextureEncoding::DepthSurface, EVaCuusTextureAlpha::Opaque)))
		{
			return false;
		}

		VaCuusCaptureHarness::FCaptureSink Sink;
		Sink.Buffers.Add(Quad(Size, View));
		const TArray<FColor> Pixels = VaCuusCaptureHarness::Draw(Sink, 1, View);
		if (!TestEqual(TEXT("Read surface pixels"), Pixels.Num(), View.X * View.Y))
		{
			return false;
		}

		const FColor* Row = Pixels.GetData() + 32 * View.X;
		TestTrue(TEXT("Flat surface shades to 65/255"), FMath::Abs(static_cast<int32>(Row[8].A) - 65) <= 1);
		TestEqual(TEXT("Clear is transparent even with Opaque"), static_cast<int32>(Row[32].A), 0);
		TestTrue(TEXT("One texel line retains 0.375 coverage"), FMath::Abs(static_cast<int32>(Row[24].A) - 96) <= 1);
		TestEqual(TEXT("Premultiplied white"), Row[24].R, Row[24].A);
		TestTrue(TEXT("Adjacent unpadded line bleeds into rect"), Row[39].A > 0);
		TestEqual(TEXT("Guard band isolates the empty rect"), static_cast<int32>(Row[50].A), 0);
		TestTrue(TEXT("Unit slope shades to 83/255"), FMath::Abs(int32(Pixels[12 * View.X + 32].A) - 83) <= 1);
		// With black padding, the first two columns are lit edges. At x=0
		// their combined weight is 10/16 and the flat interior contributes 1/16.
		TestEqual(TEXT("Texture edge uses transparent padding"), float(Row[0].A), (10.f * 255.f + 65.f) / 16.f, 1.f);
	}
	return true;
}
#endif
