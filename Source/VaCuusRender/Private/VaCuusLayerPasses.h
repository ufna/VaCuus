// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "VaCuusCommandBuffer.h"

#include "RHIResources.h"

class FRHICommandList;

/**
 * Render-thread state for one view replay or cached shadow. Every layer shares the
 * render manager's stencil and scissor. Colour lives until the layer is consumed.
 */
class FVaCuusLayerPasses
{
public:
	struct FSurface
	{
		FTextureRHIRef Color;
		FTextureRHIRef Multisampled;
		FVaCuusLayerHandle Handle = 0;
	};

	static FSurface CreateSurface(FRHICommandList& Cmd, FIntPoint Size, int32 Samples, FVaCuusLayerHandle Handle);
	static FTextureRHIRef CreateStencil(FRHICommandList& Cmd, FIntPoint Size, int32 Samples);

	FVaCuusLayerPasses(FRHICommandList& Cmd, const TArray<FVaCuusCommand>& InCommands,
		const TMap<FVaCuusFilterHandle, FVaCuusFilterData>& InFilters, const TArray<FVaCuusFilterHandle>& InFiltersInOrder,
		const FSurface& Root, FRHITexture* InStencil);

	void SetScissor(FIntRect Rect);
	void HandleCommand(int32& Index, FRHIDepthStencilState* DepthState, uint32 StencilRef, int32& NumDrawCalls);
	void Finish();

private:
	bool WillSuspend(int32 Index) const;
	bool IsBackdrop(int32 Index) const;
	void Begin(int32 Index, bool bClear, bool bFirst);
	void End(bool bSample);
	void Composite(int32& Index, FRHIDepthStencilState* DepthState, uint32 StencilRef, int32& NumDrawCalls);

	FRHICommandList& RHICmdList;
	const TArray<FVaCuusCommand>& Commands;
	const TMap<FVaCuusFilterHandle, FVaCuusFilterData>& Filters;
	const TArray<FVaCuusFilterHandle>& FiltersInOrder;
	const FIntPoint Extent;
	const int32 SampleCount;
	FRHITexture* Stencil;
	FIntRect Scissor;
	bool bBackdrop = false;
	TArray<FSurface, TInlineAllocator<4>> Stack;
	TArray<FSurface, TInlineAllocator<4>> Pool;
	FSurface Mask;
	FVaCuusFilterHandle MaskHandle = 0;
	FTextureRHIRef BlurScratch;
	FTextureRHIRef FilterScratch;
};
