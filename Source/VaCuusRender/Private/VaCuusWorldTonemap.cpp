// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusWorldTonemap.h"

#include "VaCuusUIShaders.h"
#include "VaCuusWorldSink.h"

#include "CommonRenderResources.h"
#include "GlobalShader.h"
#include "Misc/EngineVersionComparison.h"
#include "Misc/ScopeLock.h"
#include "PipelineStateCache.h"
#include "PostProcess/PostProcessMaterialInputs.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RHIStaticStates.h"
#include "SceneView.h"
#include "ScreenPass.h"
#include "StereoRendering.h"
#include "ShaderParameterStruct.h"

class FVaCuusPanelVS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FVaCuusPanelVS);
	SHADER_USE_PARAMETER_STRUCT(FVaCuusPanelVS, FGlobalShader);

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER(FVector4f, ClipOrigin)
		SHADER_PARAMETER(FVector4f, ClipAcross)
		SHADER_PARAMETER(FVector4f, ClipDown)
	END_SHADER_PARAMETER_STRUCT()
};

class FVaCuusPanelPS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FVaCuusPanelPS);
	SHADER_USE_PARAMETER_STRUCT(FVaCuusPanelPS, FGlobalShader);

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT_REF(FViewUniformShaderParameters, View)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, PanelTexture)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, PanelSceneDepth)
		SHADER_PARAMETER_SAMPLER(SamplerState, PanelSampler)
		SHADER_PARAMETER(FVector4f, OutputMinAndInvSize)
		SHADER_PARAMETER(uint32, DecodeToLinear)
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()
};

IMPLEMENT_GLOBAL_SHADER(FVaCuusPanelVS, "/Plugin/VaCuus/Private/VaCuusWorldPanel.usf", "MainVS", SF_Vertex);
IMPLEMENT_GLOBAL_SHADER(FVaCuusPanelPS, "/Plugin/VaCuus/Private/VaCuusWorldPanel.usf", "MainPS", SF_Pixel);

FVaCuusPanelQuad FVaCuusPanelQuad::Project(const FMatrix& LocalToClip, FIntPoint Size, FVector2D Pivot)
{
	// Preserve W through rasterization for near-plane clipping and perspective
	// interpolation. Local -Y is screen right and -Z is down on the panel.
	return {
		FVector4f(LocalToClip.TransformFVector4(FVector4(0, Size.X * Pivot.X, Size.Y * Pivot.Y, 1))),
		FVector4f(LocalToClip.TransformFVector4(FVector4(0, -Size.X, 0, 0))),
		FVector4f(LocalToClip.TransformFVector4(FVector4(0, 0, -Size.Y, 0)))
	};
}

namespace VaCuusPanelPrivate
{
static void AddPanel(FRDGBuilder& Graph, const FScreenPassTexture& Output, FRDGTextureRef Depth, FRDGTextureRef Texture,
	const FVaCuusPanelQuad& Quad, const TUniformBufferRef<FViewUniformShaderParameters>& ViewUB)
{
	const FIntRect Rect = Output.ViewRect;
	FVaCuusPanelPS::FParameters* Params = Graph.AllocParameters<FVaCuusPanelPS::FParameters>();
	Params->View = ViewUB;
	Params->PanelTexture = Texture;
	Params->PanelSceneDepth = Depth;
	Params->PanelSampler = TStaticSamplerState<SF_Trilinear, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI();
	Params->OutputMinAndInvSize = FVector4f(Rect.Min.X, Rect.Min.Y, 1.0f / Rect.Width(), 1.0f / Rect.Height());
	Params->DecodeToLinear = VaCuusCompositeWantsLinearOutput(Output.Texture->Desc.Format) ||
		EnumHasAnyFlags(Output.Texture->Desc.Flags, ETextureCreateFlags::SRGB);
	Params->RenderTargets[0] = FRenderTargetBinding(Output.Texture, ERenderTargetLoadAction::ELoad);

	Graph.AddPass(RDG_EVENT_NAME("VaCuusWorldAfterTonemap"), Params, ERDGPassFlags::Raster,
		[Params, Quad, Rect](FRHICommandList& Cmd)
		{
			FGlobalShaderMap* Map = GetGlobalShaderMap(GMaxRHIFeatureLevel);
			TShaderMapRef<FVaCuusPanelVS> VS(Map);
			TShaderMapRef<FVaCuusPanelPS> PS(Map);
			FGraphicsPipelineStateInitializer Pipeline;
			Cmd.ApplyCachedRenderTargets(Pipeline);
			Pipeline.BlendState = TStaticBlendState<CW_RGBA, BO_Add, BF_One, BF_InverseSourceAlpha,
				BO_Add, BF_One, BF_InverseSourceAlpha>::GetRHI();
			Pipeline.RasterizerState = TStaticRasterizerState<FM_Solid, CM_None>::GetRHI();
			Pipeline.DepthStencilState = TStaticDepthStencilState<false, CF_Always>::GetRHI();
			Pipeline.BoundShaderState.VertexDeclarationRHI = GEmptyVertexDeclaration.VertexDeclarationRHI;
			Pipeline.BoundShaderState.VertexShaderRHI = VS.GetVertexShader();
			Pipeline.BoundShaderState.PixelShaderRHI = PS.GetPixelShader();
			Pipeline.PrimitiveType = PT_TriangleStrip;
			SetGraphicsPipelineState(Cmd, Pipeline, 0);
			Cmd.SetViewport(float(Rect.Min.X), float(Rect.Min.Y), 0, float(Rect.Max.X), float(Rect.Max.Y), 1);

			FVaCuusPanelVS::FParameters Transform;
			Transform.ClipOrigin = Quad.Origin;
			Transform.ClipAcross = Quad.Across;
			Transform.ClipDown = Quad.Down;
			FRHIBatchedShaderParameters& VSBatch = Cmd.GetScratchShaderParameters();
			SetShaderParameters(VSBatch, VS, Transform);
			Cmd.SetBatchedShaderParameters(VS.GetVertexShader(), VSBatch);
			FRHIBatchedShaderParameters& PSBatch = Cmd.GetScratchShaderParameters();
			SetShaderParameters(PSBatch, PS, *Params);
			Cmd.SetBatchedShaderParameters(PS.GetPixelShader(), PSBatch);
			Cmd.DrawPrimitive(0, 2, 1);
		});
}

static bool HasTonemapPass(const FSceneView& View)
{
	// The renderer only subscribes extensions on the post-processing branch
	// (PostProcessing.cpp:280-296, :845-875). Keep the ordinary mesh elsewhere.
	if (!View.Family || !View.bIsGameView || View.bIsSceneCapture || View.bIsReflectionCapture ||
		View.bIsPlanarReflection || View.GetFeatureLevel() < ERHIFeatureLevel::SM5 || IStereoRendering::IsStereoEyeView(View))
	{
		return false;
	}
	const FEngineShowFlags& Flags = View.Family->EngineShowFlags;
	return Flags.PostProcessing && Flags.Tonemapper && !Flags.ShaderComplexity && !Flags.VisualizeMotionBlur &&
		!Flags.VisualizeDistanceFieldAO && !Flags.VisualizeShadingModels &&
		!Flags.VisualizeVolumetricCloudConservativeDensity && !Flags.VisualizeVolumetricCloudEmptySpaceSkipping;
}
} // namespace VaCuusPanelPrivate

TSharedRef<FVaCuusWorldTonemap> FVaCuusWorldTonemap::Acquire_GameThread()
{
	check(IsInGameThread());
	// The view family and proxies retain the extension while rendering. With
	// no opted-in components the engine can let its weak registration expire.
	static TWeakPtr<FVaCuusWorldTonemap> Weak;
	TSharedPtr<FVaCuusWorldTonemap> Extension = Weak.Pin();
	if (!Extension)
	{
		Extension = FSceneViewExtensions::NewExtension<FVaCuusWorldTonemap>();
		Weak = Extension;
	}
	return Extension.ToSharedRef();
}

bool FVaCuusWorldTonemap::Collect(const FSceneView& View, const FMatrix& LocalToWorld, FIntPoint Size,
	FVector2D Pivot, bool bTwoSided, const TSharedPtr<FVaCuusWorldSink>& Sink)
{
	check(IsInParallelRenderingThread());
	// Registration can follow the collection of this frame's view extensions.
	// Keep the material draw until the current family actually has our hook.
	if (!Sink || !VaCuusPanelPrivate::HasTonemapPass(View) ||
		!View.Family->ViewExtensions.ContainsByPredicate([this](const auto& Entry) { return &Entry.Get() == this; }))
	{
		return false;
	}
	const FVector Origin = LocalToWorld.GetOrigin();
	const FVector EyeVector = View.ViewMatrices.GetViewOrigin() - Origin;
	const FVector Facing = View.IsPerspectiveProjection() ? EyeVector : -View.GetViewDirection();
	if (!bTwoSided && FVector::DotProduct(LocalToWorld.GetScaledAxis(EAxis::X), Facing) <= 0.0)
	{
		return true;
	}

#if UE_VERSION_OLDER_THAN(5, 8, 0)
	const FMatrix LocalToClip = LocalToWorld * View.ViewMatrices.GetViewMatrix() * View.ViewMatrices.GetProjectionNoAAMatrix();
#else
	const FMatrix LocalToClip = LocalToWorld * View.ViewMatrices.GetWorldToView() * View.ViewMatrices.GetViewToClipNoAA();
#endif
	const FPanel Panel{Sink, FVaCuusPanelQuad::Project(LocalToClip, Size, Pivot), EyeVector.SizeSquared()};
	FScopeLock Guard(&Lock);
	FViewPanels& Batch = Visible.FindOrAdd(&View);
	Batch.Family = View.Family;
	Batch.Panels.Add(Panel);
	return true;
}

void FVaCuusWorldTonemap::SubscribeToPostProcessingPass(EPostProcessingPass Pass, const FSceneView& InView,
	FAfterPassCallbackDelegateArray& InOutPassCallbacks, bool bIsPassEnabled)
{
	if (Pass != EPostProcessingPass::Tonemap || !bIsPassEnabled)
	{
		return;
	}
	check(IsInRenderingThread());
	FViewPanels Batch;
	{
		FScopeLock Guard(&Lock);
		if (!Visible.RemoveAndCopyValue(&InView, Batch))
		{
			return;
		}
	}
	Batch.Panels.Sort([](const FPanel& A, const FPanel& B) { return A.DistanceSquared > B.DistanceSquared; });
	InOutPassCallbacks.Add(FAfterPassCallbackDelegate::CreateLambda(
		[Panels = MoveTemp(Batch.Panels)](FRDGBuilder& Graph, const FSceneView& View, const FPostProcessMaterialInputs& Inputs)
		{
			// This handles the last-pass override and any required format conversion
			// (PostProcessMaterial.cpp:1513-1528). Blend only into that returned target.
			const FScreenPassTexture Output = Inputs.ReturnUntouchedSceneColorForPostProcessing(Graph);
			const auto Scene = Inputs.SceneTextures.SceneTextures;
			FRDGTextureRef Depth = Scene ? Scene->GetContents()->SceneDepthTexture : nullptr;
			if (!Depth || Depth->Desc.NumSamples != 1 || !View.ViewUniformBuffer.IsValid() ||
				!Output.IsValid() || Output.ViewRect.IsEmpty())
			{
				return Output;
			}
			for (const FPanel& Panel : Panels)
			{
				if (FRHITexture* Target = Panel.Sink->GetDestination_RenderThread())
				{
					FRDGTextureRef Texture = RegisterExternalTexture(Graph, Target, TEXT("VaCuusWorldPanel"));
					VaCuusPanelPrivate::AddPanel(Graph, Output, Depth, Texture, Panel.Quad, View.ViewUniformBuffer);
				}
			}
			return Output;
		}));
}

void FVaCuusWorldTonemap::PostRenderViewFamily_RenderThread(FRDGBuilder&, FSceneViewFamily& Family)
{
	check(IsInRenderingThread());
	// A suppressed post chain has no subscription callback. Discard its
	// references before the view pointers can be recycled.
	FScopeLock Guard(&Lock);
	for (auto It = Visible.CreateIterator(); It; ++It)
	{
		if (It.Value().Family == &Family)
		{
			It.RemoveCurrent();
		}
	}
}
