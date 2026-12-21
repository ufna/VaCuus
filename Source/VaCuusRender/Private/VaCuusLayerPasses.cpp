// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusLayerPasses.h"
#include "VaCuusMaterialDraw.h"

#include "CommonRenderResources.h"
#include "GlobalRenderResources.h"
#include "GlobalShader.h"
#include "PipelineStateCache.h"
#include "RHICommandList.h"
#include "RHIStaticStates.h"
#include "ShaderParameterStruct.h"

class FVaCuusLayerVS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FVaCuusLayerVS);
	SHADER_USE_PARAMETER_STRUCT(FVaCuusLayerVS, FGlobalShader);
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
	END_SHADER_PARAMETER_STRUCT()
};

class FVaCuusLayerPS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FVaCuusLayerPS);
	SHADER_USE_PARAMETER_STRUCT(FVaCuusLayerPS, FGlobalShader);
	static constexpr int32 MaxPairs = 24;
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_TEXTURE(Texture2D, LayerTexture)
		SHADER_PARAMETER_TEXTURE(Texture2D, MaskTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, LayerSampler)
		SHADER_PARAMETER(FVector4f, InvSizeAndStep)
		SHADER_PARAMETER_ARRAY(FVector4f, Taps, [MaxPairs])
		SHADER_PARAMETER(float, CenterWeight)
		SHADER_PARAMETER(int32, TapPairs)
		SHADER_PARAMETER(uint32, HasMask)
	END_SHADER_PARAMETER_STRUCT()
};

IMPLEMENT_GLOBAL_SHADER(FVaCuusLayerVS, "/Plugin/VaCuus/Private/VaCuusLayer.usf", "MainVS", SF_Vertex);
IMPLEMENT_GLOBAL_SHADER(FVaCuusLayerPS, "/Plugin/VaCuus/Private/VaCuusLayer.usf", "MainPS", SF_Pixel);

namespace VaCuusLayerPrivate
{
static void FillKernel(FVaCuusLayerPS::FParameters& Params, float Sigma)
{
	Params.CenterWeight = 1.0f;
	Params.TapPairs = 0;
	if (Sigma < 0.25f)
	{
		return;
	}

	// Two neighbouring weights fit in one bilinear fetch. Above sigma=16
	// increase the spacing to keep the total cost bounded across large views.
	const float Stride = FMath::Max(1.0f, Sigma * 3.0f / (2 * FVaCuusLayerPS::MaxPairs));
	const float Scale = Stride / Sigma;
	const auto Weight = [Scale](float Offset) { return FMath::Exp(-0.5f * FMath::Square(Offset * Scale)); };
	float Sum = 1.0f;
	Params.TapPairs = FMath::Min(FVaCuusLayerPS::MaxPairs, FMath::CeilToInt(1.5f / Scale));
	for (int32 Pair = 0; Pair < Params.TapPairs; ++Pair)
	{
		const float Offset = float(Pair * 2 + 1);
		const float A = Weight(Offset);
		const float B = Weight(Offset + 1.0f);
		const float Combined = A + B;
		Params.Taps[Pair] = FVector4f(Combined, (Offset + B / Combined) * Stride, 0, 0);
		Sum += 2.0f * Combined;
	}
	Params.CenterWeight = 1.0f / Sum;
	for (int32 Pair = 0; Pair < Params.TapPairs; ++Pair)
	{
		Params.Taps[Pair].X /= Sum;
	}
}

static void Draw(FRHICommandList& Cmd, FRHITexture* Source, FRHITexture* Mask, float Sigma,
	bool bHorizontal, bool bBlend, FRHIDepthStencilState* DepthState, uint32 StencilRef)
{
	FGlobalShaderMap* ShaderMap = GetGlobalShaderMap(GMaxRHIFeatureLevel);
	TShaderMapRef<FVaCuusLayerVS> VS(ShaderMap);
	TShaderMapRef<FVaCuusLayerPS> PS(ShaderMap);
	FGraphicsPipelineStateInitializer Pipeline;
	Cmd.ApplyCachedRenderTargets(Pipeline);
	Pipeline.BlendState = bBlend
		? TStaticBlendState<CW_RGBA, BO_Add, BF_One, BF_InverseSourceAlpha, BO_Add, BF_One, BF_InverseSourceAlpha>::GetRHI()
		: TStaticBlendState<>::GetRHI();
	Pipeline.RasterizerState = TStaticRasterizerState<FM_Solid, CM_None>::GetRHI();
	Pipeline.DepthStencilState = DepthState;
	Pipeline.BoundShaderState.VertexDeclarationRHI = GEmptyVertexDeclaration.VertexDeclarationRHI;
	Pipeline.BoundShaderState.VertexShaderRHI = VS.GetVertexShader();
	Pipeline.BoundShaderState.PixelShaderRHI = PS.GetPixelShader();
	Pipeline.PrimitiveType = PT_TriangleList;
	SetGraphicsPipelineState(Cmd, Pipeline, StencilRef);

	const FIntPoint Size = Source->GetSizeXY();
	const float DX = 1.0f / Size.X;
	const float DY = 1.0f / Size.Y;
	FVaCuusLayerPS::FParameters Params{};
	Params.LayerTexture = Source;
	Params.MaskTexture = Mask ? Mask : GWhiteTexture->TextureRHI.GetReference();
	// Transparent black beyond the layer, so a blur can't smear the border pixel.
	Params.LayerSampler = TStaticSamplerState<SF_Bilinear, AM_Border, AM_Border, AM_Border>::GetRHI();
	Params.InvSizeAndStep = FVector4f(DX, DY, bHorizontal ? DX : 0.0f, bHorizontal ? 0.0f : DY);
	Params.HasMask = Mask ? 1u : 0u;
	FillKernel(Params, Sigma);
	FRHIBatchedShaderParameters& Batched = Cmd.GetScratchShaderParameters();
	SetShaderParameters(Batched, PS, Params);
	Cmd.SetBatchedShaderParameters(PS.GetPixelShader(), Batched);
	Cmd.DrawPrimitive(0, 1, 1);
}
} // namespace VaCuusLayerPrivate

FVaCuusLayerPasses::FSurface FVaCuusLayerPasses::CreateSurface(
	FRHICommandList& Cmd, FIntPoint Size, int32 Samples, FVaCuusLayerHandle Handle)
{
	FSurface Result;
	Result.Handle = Handle;
	Result.Color = Cmd.CreateTexture(FRHITextureCreateDesc::Create2D(TEXT("VaCuusLayer"), Size, PF_B8G8R8A8)
		.SetFlags(ETextureCreateFlags::RenderTargetable | ETextureCreateFlags::ShaderResource)
		.SetClearValue(FClearValueBinding::Transparent)
		.SetInitialState(ERHIAccess::SRVMask));
	if (Samples > 1)
	{
		Result.Multisampled = Cmd.CreateTexture(FRHITextureCreateDesc::Create2D(TEXT("VaCuusLayerMSAA"), Size, PF_B8G8R8A8)
			.SetFlags(ETextureCreateFlags::RenderTargetable)
			.SetClearValue(FClearValueBinding::Transparent)
			.SetNumSamples(uint8(Samples))
			.SetInitialState(ERHIAccess::RTV));
	}
	return Result;
}

FTextureRHIRef FVaCuusLayerPasses::CreateStencil(FRHICommandList& Cmd, FIntPoint Size, int32 Samples)
{
	return Cmd.CreateTexture(FRHITextureCreateDesc::Create2D(TEXT("VaCuusClipMaskStencil"), Size, PF_DepthStencil)
		.SetFlags(ETextureCreateFlags::DepthStencilTargetable)
		.SetClearValue(FClearValueBinding::DepthZero)
		.SetNumSamples(uint8(Samples))
		.SetInitialState(ERHIAccess::DSVWrite));
}

FVaCuusLayerPasses::FVaCuusLayerPasses(FRHICommandList& Cmd, const TArray<FVaCuusCommand>& InCommands,
	const TMap<FVaCuusFilterHandle, FVaCuusFilterData>& InFilters, const TArray<FVaCuusFilterHandle>& InFiltersInOrder,
	const FSurface& Root, FRHITexture* InStencil)
	: RHICmdList(Cmd)
	, Commands(InCommands)
	, Filters(InFilters)
	, FiltersInOrder(InFiltersInOrder)
	, Extent(Root.Color->GetSizeXY())
	, SampleCount(Root.Multisampled.IsValid() ? Root.Multisampled->GetDesc().NumSamples : 1)
	, Stencil(InStencil)
	, Scissor(FIntPoint::ZeroValue, Extent)
{
	Stack.Add(Root);
	Begin(0, true, true);
}

bool FVaCuusLayerPasses::IsBackdrop(int32 Index) const
{
	// ElementEffects.cpp:278-306 pushes a temporary destination then immediately
	// copies the backdrop into it. Slate owns this effect over the live scene.
	return Commands.IsValidIndex(Index + 1) && Commands[Index + 1].Type == EVaCuusCommandType::CompositeLayers &&
		Commands[Index + 1].DestLayer == Commands[Index].SourceLayer;
}

bool FVaCuusLayerPasses::WillSuspend(int32 Index) const
{
	// A suspended parent needs a store so its *multisampled* colour survives.
	// Resolve only on the final span. Each command is scanned at most once.
	bool bGlass = false;
	for (; Index < Commands.Num(); ++Index)
	{
		switch (Commands[Index].Type)
		{
			case EVaCuusCommandType::PushLayer:
				bGlass = IsBackdrop(Index);
				if (!bGlass)
				{
					return true;
				}
				break;
			case EVaCuusCommandType::CompositeLayers:
			case EVaCuusCommandType::PopLayer:
				if (!bGlass)
				{
					return false;
				}
				bGlass = Commands[Index].Type != EVaCuusCommandType::PopLayer;
				break;
			default:
				break;
		}
	}
	return false;
}

void FVaCuusLayerPasses::Begin(int32 Index, bool bClear, bool bFirst)
{
	const FSurface& Current = Stack.Last();
	const bool bSuspend = WillSuspend(Index);
	const bool bResolve = SampleCount > 1 && !bSuspend;
	if (bClear)
	{
		RHICmdList.Transition(FRHITransitionInfo(Current.Color, ERHIAccess::SRVMask,
			SampleCount > 1 ? ERHIAccess::ResolveDst : ERHIAccess::RTV));
	}

	const ERenderTargetActions Action = bResolve
		? (bClear ? ERenderTargetActions::Clear_Resolve : ERenderTargetActions::Load_Resolve)
		: (bClear ? ERenderTargetActions::Clear_Store : ERenderTargetActions::Load_Store);
	FRHIRenderPassInfo Pass(SampleCount > 1 ? Current.Multisampled.GetReference() : Current.Color.GetReference(),
		Action, bResolve ? Current.Color.GetReference() : nullptr);
	if (Stencil)
	{
		// One stencil for the entire stack. A child may build a clip used on
		// the subsequent parent composite (GeometryBoxShadow.cpp:206-230).
		auto& Depth = Pass.DepthStencilRenderTarget;
		Depth.DepthStencilTarget = Stencil;
		Depth.ExclusiveDepthStencil = FExclusiveDepthStencil::DepthWrite_StencilWrite;
		Depth.Action = bFirst
			? (bSuspend ? EDepthStencilTargetActions::ClearDepthStencil_StoreDepthStencil :
						   EDepthStencilTargetActions::ClearDepthStencil_DontStoreDepthStencil)
			: EDepthStencilTargetActions::LoadDepthStencil_StoreDepthStencil;
	}

	RHICmdList.BeginRenderPass(Pass, TEXT("VaCuusReplay"));
	RHICmdList.SetViewport(0, 0, 0, float(Extent.X), float(Extent.Y), 1);
	SetScissor(Scissor);
}

void FVaCuusLayerPasses::SetScissor(FIntRect Rect)
{
	Scissor = Rect;
	RHICmdList.SetScissorRect(Rect != FIntRect(FIntPoint::ZeroValue, Extent),
		Rect.Min.X, Rect.Min.Y, Rect.Max.X, Rect.Max.Y);
}

void FVaCuusLayerPasses::End(bool bSample)
{
	RHICmdList.EndRenderPass();
	if (bSample)
	{
		RHICmdList.Transition(FRHITransitionInfo(Stack.Last().Color,
			SampleCount > 1 ? ERHIAccess::ResolveDst : ERHIAccess::RTV, ERHIAccess::SRVMask));
	}
}

void FVaCuusLayerPasses::HandleCommand(int32& Index, FRHIDepthStencilState* DepthState, uint32 StencilRef, int32& NumDrawCalls)
{
	const FVaCuusCommand& Command = Commands[Index];
	if (Command.Type == EVaCuusCommandType::PushLayer)
	{
		bBackdrop = IsBackdrop(Index);
		if (!bBackdrop)
		{
			End(false);
			FSurface Layer = Pool.IsEmpty() ? CreateSurface(RHICmdList, Extent, SampleCount, Command.SourceLayer)
											: Pool.Pop(EAllowShrinking::No);
			Layer.Handle = Command.SourceLayer;
			Stack.Add(MoveTemp(Layer));
			Begin(Index + 1, true, false);
		}
	}
	else if (bBackdrop)
	{
		bBackdrop = Command.Type != EVaCuusCommandType::PopLayer;
	}
	else if (Stack.Num() > 1 && Command.Type == EVaCuusCommandType::PopLayer)
	{
		End(true);
		FSurface Layer = Stack.Pop(EAllowShrinking::No);
		if (Command.Texture & VaCuusMaskFilterBit)
		{
			Mask = MoveTemp(Layer);
			MaskHandle = Command.Texture;
		}
		else
		{
			Pool.Add(MoveTemp(Layer));
		}
		Begin(Index + 1, false, false);
	}
	else if (Stack.Num() > 1)
	{
		Composite(Index, DepthState, StencilRef, NumDrawCalls);
	}
}

void FVaCuusLayerPasses::Composite(int32& Index, FRHIDepthStencilState* DepthState, uint32 StencilRef, int32& NumDrawCalls)
{
	const FVaCuusCommand& Command = Commands[Index];
	// All remaining composites consume the top layer and immediately pop it
	// (ElementEffects.cpp:331-338, GeometryBoxShadow.cpp:225-231).
	if (!ensure(Stack.Last().Handle == Command.SourceLayer && Stack.Last(1).Handle == Command.DestLayer &&
			Commands.IsValidIndex(Index + 1) && Commands[Index + 1].Type == EVaCuusCommandType::PopLayer))
	{
		return;
	}
	++Index;
	End(true);
	FSurface Source = Stack.Pop(EAllowShrinking::No);
	FRHITexture* Input = Source.Color;
	FRHITexture* MaskTexture = nullptr;
	// Only adjacent Gaussian passes commute. A material between two blurs must
	// consume the first result before the next blur starts.
	const auto RenderStep = [&](float Radius, bool bHorizontal, uint64 MaterialId)
	{
		auto& Output = Input == BlurScratch.GetReference() ? FilterScratch : BlurScratch;
		if (!Output.IsValid())
		{
			Output = CreateSurface(RHICmdList, Extent, 1, 0).Color;
		}
		RHICmdList.Transition(FRHITransitionInfo(Output, ERHIAccess::SRVMask, ERHIAccess::RTV));
		FRHIRenderPassInfo Pass(Output, MaterialId ? ERenderTargetActions::Clear_Store : ERenderTargetActions::DontLoad_Store);
		RHICmdList.BeginRenderPass(Pass, TEXT("VaCuusLayerFilter"));
		RHICmdList.SetViewport(0, 0, 0, float(Extent.X), float(Extent.Y), 1);
		RHICmdList.SetScissorRect(false, 0, 0, 0, 0);
		bool bRendered = true;
		if (MaterialId)
		{
			bRendered = VaCuusMaterialDraw::Filter_RenderThread(RHICmdList, Extent, MaterialId, Input, false);
		}
		else
		{
			VaCuusLayerPrivate::Draw(RHICmdList, Input, nullptr, Radius, bHorizontal, false,
				TStaticDepthStencilState<false, CF_Always>::GetRHI(), 0);
		}
		RHICmdList.EndRenderPass();
		RHICmdList.Transition(FRHITransitionInfo(Output, ERHIAccess::RTV, ERHIAccess::SRVMask));
		if (bRendered)
		{
			++NumDrawCalls;
			Input = Output;
		}
	};

	float Variance = 0.0f;
	const auto FlushBlur = [&](bool bComposite)
	{
		const float Sigma = FMath::Min(FMath::Sqrt(Variance), float(FMath::Max(Extent.X, Extent.Y)));
		Variance = 0;
		if (Sigma >= 0.25f)
		{
			RenderStep(Sigma, true, 0);
			if (!bComposite)
			{
				RenderStep(Sigma, false, 0);
			}
		}
		return Sigma;
	};

	for (int32 FilterIndex = 0; FilterIndex < Command.FilterCount; ++FilterIndex)
	{
		const FVaCuusFilterHandle Handle = FiltersInOrder[Command.FilterOffset + FilterIndex];
		if (Handle & VaCuusMaskFilterBit)
		{
			if (ensure(Handle == MaskHandle))
			{
				MaskTexture = Mask.Color;
			}
		}
		else if (const FVaCuusFilterData* Filter = Filters.Find(Handle))
		{
			if (Filter->Kind == EVaCuusFilterKind::Blur && Filter->Sigma > 0)
			{
				Variance += FMath::Square(Filter->Sigma);
			}
			else if (Filter->Kind == EVaCuusFilterKind::Material)
			{
				FlushBlur(false);
				RenderStep(0, false, Filter->MaterialId);
			}
		}
	}

	const float Sigma = FlushBlur(true);
	Begin(Index + 1, false, false);
	VaCuusLayerPrivate::Draw(RHICmdList, Input, MaskTexture, Sigma, false,
		Command.Blend == EVaCuusBlendMode::Blend, DepthState, StencilRef);
	++NumDrawCalls;
	Pool.Add(MoveTemp(Source));
	if (MaskHandle)
	{
		Pool.Add(MoveTemp(Mask));
		MaskHandle = 0;
	}
}

void FVaCuusLayerPasses::Finish()
{
	ensure(Stack.Num() == 1 && !MaskHandle);
	End(true);
}
