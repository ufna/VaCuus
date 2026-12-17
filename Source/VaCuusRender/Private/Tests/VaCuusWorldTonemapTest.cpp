// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"

#include "VaCuusMaterialDraw.h"
#include "VaCuusReplayRenderer.h"
#include "VaCuusWorldTonemap.h"
#include "VaCuusWorldSink.h"

#include "PostProcess/PostProcessMaterialInputs.h"

#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RenderingThread.h"
#include "RHIGPUReadback.h"
#include "ScreenPass.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusAfterTonemapTest, "VaCuus.Render.World.AfterTonemap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusAfterTonemapTest::RunTest(const FString& Parameters)
{
	// A corner pivot changes position while the local -Y/-Z axes stay fixed.
	const FVaCuusPanelQuad Corner = FVaCuusPanelQuad::Project(FMatrix::Identity, FIntPoint(32, 16), FVector2D(0, 1));
	TestTrue(TEXT("bottom-left pivot"), Corner.Origin.Equals(FVector4f(0, 0, 16, 1)));
	TestTrue(TEXT("U follows local -Y"), Corner.Across.Equals(FVector4f(0, -32, 0, 0)));
	TestTrue(TEXT("V follows local -Z"), Corner.Down.Equals(FVector4f(0, 0, -16, 0)));

	if (GUsingNullRHI)
	{
		AddInfo(TEXT("NullRHI checked projection. Depth and blending require a GPU."));
		return true;
	}

	// The production view extension receives only gathered geometry. A view
	// created before registration must keep the material until it has a hook.
	const TSharedRef<FVaCuusWorldTonemap> Extension = FVaCuusWorldTonemap::Acquire_GameThread();
	FSceneViewFamilyContext Family(FSceneViewFamily::ConstructionValues(nullptr, nullptr, FEngineShowFlags(ESFIM_Game))
		.SetTime(FGameTime::GetTimeSinceAppStart()));
	FSceneViewInitOptions Init;
	Init.ViewFamily = &Family;
	Init.SetViewRectangle(FIntRect(0, 0, 64, 32));
	FSceneView View(Init);
	View.bIsGameView = true;
	const TSharedRef<FVaCuusWorldSink> Sink = MakeShared<FVaCuusWorldSink>();

	// At device Z 0.5 the panel is behind the left half of this depth image
	// and in front of the right half. Different depth and colour extents and
	// an offset output rect catch direct SV_Position lookups after upscaling.
	TArray<FColor> Pixels;
	bool bFallbackBeforeRegistration = false;
	bool bFallbackDisabled = false;
	bool bLate = false;
	bool bSubscribed = false;
	ENQUEUE_RENDER_COMMAND(VaCuusWorldTonemapDepth)
	([&](FRHICommandListImmediate& Cmd)
		{
			FRHIGPUTextureReadback Readback(TEXT("VaCuusWorldTonemapDepth"));
			{
				const FMatrix PanelToWorld(FPlane(0, 0, 1, 0), FPlane(-0.75, 0, 0, 0),
					FPlane(0, 0.75, 0, 0), FPlane(0, 0, 0.5, 1));
				const auto Collect = [&]()
				{
					return Extension->Collect(View, PanelToWorld, FIntPoint(2, 2), FVector2D(0.5, 0.5), true, Sink);
				};
				bFallbackBeforeRegistration = !Collect();
				Family.ViewExtensions.Add(Extension);
				Family.EngineShowFlags.SetPostProcessing(false);
				bFallbackDisabled = !Collect();
				Family.EngineShowFlags.SetPostProcessing(true);
				bLate = Collect();
				FAfterPassCallbackDelegateArray Callbacks;
				Extension->SubscribeToPostProcessingPass(ISceneViewExtension::EPostProcessingPass::Tonemap, View, Callbacks, true);
				bSubscribed = Callbacks.Num() == 1;
				if (!bSubscribed)
				{
					return;
				}

				FTextureRHIRef Panel = Cmd.CreateTexture(FRHITextureCreateDesc::Create2D(TEXT("TestPanelUI"), FIntPoint(16, 16), PF_B8G8R8A8)
					.SetFlags(ETextureCreateFlags::RenderTargetable | ETextureCreateFlags::ShaderResource)
					.SetClearValue(FClearValueBinding::Transparent)
					.SetInitialState(ERHIAccess::SRVMask));
				Sink->SetDestination_RenderThread(Cmd, Panel);
				FRDGBuilder Graph(Cmd);
				const auto MakeTarget = [&Graph](FIntPoint Size, EPixelFormat Format, const TCHAR* Name)
				{
					return Graph.CreateTexture(FRDGTextureDesc::Create2D(Size, Format, FClearValueBinding::Transparent,
						TexCreate_RenderTargetable | TexCreate_ShaderResource), Name);
				};
				const FIntPoint DepthSize(64, 32);
				FRDGTextureRef Depth = MakeTarget(DepthSize, PF_R32_FLOAT, TEXT("TestPanelDepth"));
				FRDGTextureRef Color = MakeTarget(FIntPoint(160, 80), PF_B8G8R8A8, TEXT("TestPanelScene"));
				FRDGTextureRef UI = RegisterExternalTexture(Graph, Panel, TEXT("TestPanelUI"));
				AddClearRenderTargetPass(Graph, Depth, FLinearColor(0.25f, 0, 0, 1));
				AddClearRenderTargetPass(Graph, Depth, FLinearColor(0.75f, 0, 0, 1), FIntRect(0, 0, 32, 32));
				AddClearRenderTargetPass(Graph, Color, FLinearColor::Blue);
				AddClearRenderTargetPass(Graph, UI, FLinearColor(0, 0.5f, 0, 0.5f));

				View.ViewUniformBuffer = VaCuusMaterialDraw::CreateViewUniformBuffer(DepthSize,
					VaCuusReplay::MakePixelToClipMatrix(DepthSize));
				FPostProcessMaterialInputs Inputs;
				Inputs.SetInput(Graph, EPostProcessMaterialInput::SceneColor,
					FScreenPassTexture(Color, FIntRect(16, 8, 144, 72)));
				auto* Scene = Graph.AllocParameters<FSceneTextureUniformParameters>();
				Scene->SceneDepthTexture = Depth;
				Inputs.SceneTextures.SceneTextures = Graph.CreateUniformBuffer(Scene);
				const FScreenPassTexture Output = Callbacks[0].Execute(Graph, View, Inputs);
				AddEnqueueCopyPass(Graph, &Readback, Output.Texture);
				Graph.Execute();
				View.ViewUniformBuffer.SafeRelease();
				Sink->ReleaseResources_RenderThread();
			}
			Cmd.SubmitAndBlockUntilGPUIdle();
			int32 Pitch = 0;
			if (Readback.IsReady())
			{
				if (const void* Data = Readback.Lock(Pitch))
				{
					Pixels.Append(static_cast<const FColor*>(Data) + int64(40) * Pitch, 160);
					Readback.Unlock();
				}
			}
		});
	FlushRenderingCommands();
	TestTrue(TEXT("material before extension registration"), bFallbackBeforeRegistration);
	TestTrue(TEXT("material when post-processing is disabled"), bFallbackDisabled);
	TestTrue(TEXT("late route when the hook is active"), bLate);
	TestTrue(TEXT("exactly one callback for this view"), bSubscribed);
	if (!TestEqual(TEXT("GPU readback row"), Pixels.Num(), 160))
	{
		return false;
	}
	TestEqual(TEXT("near opaque geometry hides the panel"), Pixels[48], FColor::Blue);
	TestEqual(TEXT("occlusion reaches the viewport midpoint"), Pixels[79], FColor::Blue);
	for (int32 X : {80, 112})
	{
		const FColor Actual = Pixels[X];
		TestTrue(FString::Printf(TEXT("distant geometry receives premultiplied green at %d, saw %s"), X, *Actual.ToString()),
			Actual.R == 0 && FMath::Abs(int32(Actual.G) - 128) <= 1 &&
			FMath::Abs(int32(Actual.B) - 127) <= 1 && Actual.A == 255);
	}
	TestEqual(TEXT("outside the projected panel"), Pixels[136], FColor::Blue);
	TestEqual(TEXT("outside this view"), Pixels[152], FColor::Blue);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
