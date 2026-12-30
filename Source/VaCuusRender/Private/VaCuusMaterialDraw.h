// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "CoreMinimal.h"

#include "VaCuusEngineCompat.h"

#include "MaterialDomain.h"
#include "MaterialShader.h"
#include "MaterialShaderType.h"
#include "RHICommandList.h"
// Complete FViewUniformShaderParameters (SceneView.h:1157): the inline SetParameters
// below instantiates GetUniformBufferParameter<> with it, and MaterialShader.h:18 only
// forward-declares the struct. Surfaced by the M6 BuildPlugin -StrictIncludes leg.
#include "SceneView.h"

class FMaterialRenderProxy;
struct FVaCuusShaderDesc;

/**
 * MATERIALS AS DECORATORS — THE PRODUCTION TIER (M5 Task 5b, the spike's GO follow-up,
 * spec §3.3): an MD_UI UMaterial drawn INSIDE the replay pass, without Slate, filling
 * recorded RmlUi geometry — how `decorator: shader(<stylekey>)` reaches pixels.
 *
 * The shader pair below IS the spike's proven mechanism, kept verbatim (same type
 * names, same .usf, so shader maps and DDC carry over): a plugin-declared
 * FMaterialShader pair, permutation-gated on MD_UI with NO editor-only flag — the point
 * the spike's monolithic -game check proved runtime-real (TextureGraph's otherwise
 * identical pair compiles only under EShaderPermutationFlags::HasEditorOnlyData,
 * FxMaterial_DrawMaterial.h:37-40; Slate's in-engine MD_UI types and this pair are the
 * runtime proofs).
 *
 * What RETIRED with the spike: the process-global console registry (vacuus.MatSpike.*),
 * the injected post-replay draws, and the process-global forced-republish gate term.
 * The production shape: keys resolve game-side through UVaCuusStyleSet →
 * FVaCuusStyleRegistry (immutable snapshot over the command queue → the recorder mints
 * Kind=Material descs), the render thread resolves StableId → FMaterialRenderProxy from
 * the registry's mirror, and DrawMaterial below runs as a DrawShader case inside
 * ReplayCommands — recorded geometry, recorded scissor/transform state, per-view
 * forced republish driven by the recorder's own live-shader table.
 */

/** The production VS: transforms FVaCuusVertex by the replay pass's draw matrix. */
class FVaCuusMaterialVS : public FMaterialShader
{
	DECLARE_SHADER_TYPE(FVaCuusMaterialVS, Material);

public:
	FVaCuusMaterialVS() = default;
	FVaCuusMaterialVS(const ShaderMetaType::CompiledShaderInitializerType& Initializer)
		: FMaterialShader(Initializer)
	{
		ProjectionParameter.Bind(Initializer.ParameterMap, TEXT("VaCuusProjection"));
		DimensionsParameter.Bind(Initializer.ParameterMap, TEXT("VaCuusDimensions"));
		PaintBoxParameter.Bind(Initializer.ParameterMap, TEXT("VaCuusPaintBox"));
	}

	/**
	 * MD_UI only, and — THE LOAD-BEARING DIFFERENCE from TextureGraph — no
	 * HasEditorOnlyData requirement: this permutation must exist in cooked material
	 * shader maps or the tier is editor-only. Proven in the spike's monolithic -game
	 * check (spec §3.3's GO record: zero shader misses from cooked paks). The MD_UI test
	 * is Slate's own runtime-proven gate (SlateMaterialShader.cpp:29-32, :49-52).
	 */
	static bool ShouldCompilePermutation(const FMaterialShaderPermutationParameters& Parameters)
	{
		return Parameters.MaterialParameters.MaterialDomain == MD_UI;
	}

	static void ModifyCompilationEnvironment(const FMaterialShaderPermutationParameters& Parameters, FShaderCompilerEnvironment& OutEnvironment)
	{
		FMaterialShader::ModifyCompilationEnvironment(Parameters, OutEnvironment);
	}

	/**
	 * PaintBoxPx is FVaCuusShaderDesc::Dimensions rounded to whole pixels and clamped to >= 1
	 * by DrawMaterial_RenderThread — channel 3 of the vertex table in VaCuusMaterial.usf, the
	 * Slate "Pixel Size" a pixel-snapping material divides by. It is a VERTEX-stage input
	 * since bead VaCuus-x3k: the material's customized-UV pass runs here, and the pixel
	 * stage reads whatever that pass interpolated.
	 *
	 * The bind is SPF_Optional (ShaderParameters.h:65) BY NECESSITY, not by choice: a material
	 * that reads no texture coordinate compiles the uniform away, the bind then finds nothing,
	 * and SetShaderValue on an unbound parameter writes zero bytes (ShaderParameterUtils.h
	 * :38-40). So a mistyped name here fails nothing on this side — the contract's only
	 * observables are the two probes, VaCuus.Render.Decorator.MaterialPixelSizeSlot and
	 * .MaterialCustomizedUVs.
	 *
	 * PaintBox is slot 4's source: xy = paint-box origin, zw = its size, px; zw = 0 keeps slot 4
	 * = tex_coord (stock shader()). Same SPF_Optional bind; probe .MaterialNormalizedSlot.
	 */
	void SetParameters(FRHIBatchedShaderParameters& BatchedParameters,
		const TUniformBufferRef<FViewUniformShaderParameters>& ViewUniformBuffer, const FMatrix44f& Projection,
		const FVector2f& PaintBoxPx, const FVector4f& PaintBox)
	{
		// The synthetic view UB (the Slate recipe, SlateRHIRenderingPolicy.cpp:706-756):
		// bound if the compiled VS half references View at all; harmless no-op otherwise.
		SetUniformBufferParameter(BatchedParameters, GetUniformBufferParameter<FViewUniformShaderParameters>(), ViewUniformBuffer);
		SetShaderValue(BatchedParameters, ProjectionParameter, Projection);
		SetShaderValue(BatchedParameters, DimensionsParameter, PaintBoxPx);
		SetShaderValue(BatchedParameters, PaintBoxParameter, PaintBox);
	}

private:
	LAYOUT_FIELD(FShaderParameter, ProjectionParameter);
	LAYOUT_FIELD(FShaderParameter, DimensionsParameter);
	LAYOUT_FIELD(FShaderParameter, PaintBoxParameter);
};

/** The production PS: evaluates the material and premultiplies per blend mode (see the .usf). */
class FVaCuusMaterialPS : public FMaterialShader
{
	DECLARE_SHADER_TYPE(FVaCuusMaterialPS, Material);

public:
	FVaCuusMaterialPS() = default;
	FVaCuusMaterialPS(const ShaderMetaType::CompiledShaderInitializerType& Initializer)
		: FMaterialShader(Initializer)
	{
		LayerInput.Bind(Initializer.ParameterMap, TEXT("VaCuusLayerInput"));
		LayerKind.Bind(Initializer.ParameterMap, TEXT("VaCuusLayerKind"));
	}

	static bool ShouldCompilePermutation(const FMaterialShaderPermutationParameters& Parameters)
	{
		return Parameters.MaterialParameters.MaterialDomain == MD_UI;
	}

	static void ModifyCompilationEnvironment(const FMaterialShaderPermutationParameters& Parameters, FShaderCompilerEnvironment& OutEnvironment)
	{
		FMaterialShader::ModifyCompilationEnvironment(Parameters, OutEnvironment);
	}

	void SetParameters(FRHIBatchedShaderParameters& BatchedParameters,
		const TUniformBufferRef<FViewUniformShaderParameters>& ViewUniformBuffer,
		const FMaterialRenderProxy* MaterialRenderProxy, const FMaterial& Material,
		FRHITexture* Input, uint32 InputKind)
	{
		if (LayerInput.IsBound())
		{
			SetTextureParameter(BatchedParameters, LayerInput, Input);
		}
		SetShaderValue(BatchedParameters, LayerKind, InputKind);
		SetUniformBufferParameter(BatchedParameters, GetUniformBufferParameter<FViewUniformShaderParameters>(), ViewUniformBuffer);
		// The FSceneView-free, batched-parameters overload with null Scene — an
		// explicitly handled input (ShaderBaseClasses.cpp:264: feature level falls back
		// to GMaxRHIFeatureLevel, parameter collections to the process defaults).
		// Routed through the engine-version seam: the overload's 5.6/5.7 presence is
		// unconfirmed (VaCuusEngineCompat.h hotspot 3, M6 spec §2(f)).
		VaCuusCompat::SetMaterialShaderParameters_NullScene(*this, BatchedParameters, MaterialRenderProxy, Material);
	}

private:
	LAYOUT_FIELD(FShaderResourceParameter, LayerInput);
	LAYOUT_FIELD(FShaderParameter, LayerKind);
};

namespace VaCuusMaterialDraw
{
void PublishTime_GameThread();

/** A synthetic view with a full-size viewport for scene-independent UI passes. */
TUniformBufferRef<FViewUniformShaderParameters> CreateViewUniformBuffer(FIntPoint RTSize, const FMatrix44f& Projection);

/**
 * Per-replay-pass state the material path keeps on the caller's stack: the synthetic
 * view uniform buffer, built LAZILY by the first material draw of the pass (a pass with
 * no material draws pays nothing) and shared by the rest — ONE UB per pass, the cost
 * the spike priced. Also the bound-PS memo that keeps N consecutive draws with the same
 * material at one PSO bind.
 */
struct FPassState
{
	TUniformBufferRef<FViewUniformShaderParameters> ViewUB;

	/** The material PS bound by the previous material draw of this pass, if any. */
	FRHIPixelShader* BoundMaterialPS = nullptr;

	/**
	 * The depth-stencil state and reference the previous material draw of this pass bound
	 * (bead VaCuus-4ik). -1 = "no material pipeline is bound", which is what the caller writes
	 * when it binds one of its own.
	 *
	 * PART OF THE MEMO KEY, NOT DECORATION: a material bound while no clip mask was active must
	 * REBIND when one becomes active, or the material fill would be the one element in the
	 * document that escapes its scroll container. Two fields because the state and the reference
	 * change independently -- the state only when masking turns on or off, the reference on every
	 * mask level -- and only the state costs a pipeline switch.
	 */
	FRHIDepthStencilState* BoundDepthStencil = nullptr;
	int64 BoundStencilRef = -1;
};

/** The tier's master switch: vacuus.MaterialDecorators (default 1 since Task 5b). Any thread. */
bool IsEnabled();

/** The freeze-remedy kill-switch: vacuus.MaterialForcedRepublish (default 1). Any thread. */
bool IsForcedRepublishEnabled();

/**
 * RENDER THREAD, inside the replay render pass: draw the recorded geometry filled by the
 * material behind Desc — a Kind == Material desc, whose MaterialId is the registry's stable
 * id, BuiltinKey the style key (diagnostics only) and Dimensions the paint box. Resolves the
 * proxy from the style registry's mirror, walks the proxy chain for the FVaCuusMaterial*
 * pair, binds the full pipeline (a material draw is a new PSO — the VS differs too, not just
 * the PS), and issues the indexed draw. Recorded scissor state applies — this is a recorded
 * command's draw, not an injection.
 *
 * Desc.Dimensions is what fills channel 3 of the material's vertex table (VaCuusMaterial.usf,
 * MainVS): the fill size of the decorator's paint area (DecoratorShader.cpp:33-34,
 * GetRenderBox(paint_area).GetFillSize()), in RT pixels, untouched by the element's
 * transform — which is the same layout-only size Slate reports (LocalSize * DrawScale, no
 * render transform in it, RenderingCommon.h:298-299). It is passed as recorded and rounded
 * and clamped where it is set (the SetParameters call in the .cpp says why), never in the
 * recorder: the desc is the CompileShader dictionary verbatim (VaCuusCommandBuffer.h:331-334).
 * Taking the desc rather than three of its fields is what keeps a second caller from
 * passing RTSize, or a transform-scaled extent, where the paint box belongs.
 *
 * Returns true when a draw was issued. False = skipped, in one of two named ways:
 *  - the id no longer resolves (key unregistered under a live draw): latched Warning;
 *  - the whole proxy chain is pair-less (shader map still async-compiling — the spike's
 *    frame-2 transient): one Verbose line per pass until the walk yields, which it does
 *    by itself once the map lands. Nothing is drawn in that window — there is no default
 *    UI material to fall back to (WalkForShaders) — which is why the registration-time
 *    pre-warm exists: it makes the window end before the first draw.
 *
 * DepthStencilState/StencilRef come from the caller's clip-mask state (bead VaCuus-4ik): the
 * material tier binds a FULL pipeline of its own, so it is the one draw path that would not
 * inherit the replayer's stencil test and would render unclipped inside a masked subtree.
 * Passing them in rather than reading them here keeps the whole protocol in ReplayCommands.
 */
bool DrawMaterial_RenderThread(FRHICommandList& RHICmdList, FPassState& PassState, FIntPoint RTSize,
	const FMatrix44f& DrawMatrix, const FVaCuusShaderDesc& Desc,
	FRHIBuffer* VertexBuffer, FRHIBuffer* IndexBuffer, int32 NumVertices, int32 NumIndices,
	FRHIDepthStencilState* DepthStencilState, uint32 StencilRef,
	FRHITexture* Input = nullptr, uint32 InputKind = 0);

/** Draw the previous layer as straight linear VertexColor in a User Interface material. */
bool Filter_RenderThread(FRHICommandList& Cmd, FIntPoint Size, uint64 MaterialId, FRHITexture* Source, bool bBackdrop);

/**
 * RENDER THREAD, at registration (the style registry's pre-warm hook, Task 5b.2): run
 * the uniform-expression-cache refresh and the TryGetShaders walk once, so the work —
 * and any pair-less transient — happens at registration rate, before a document can
 * draw. Logs the outcome at Verbose; the measurement the report wants is whether a
 * first draw still misses after this ran.
 */
void PreWarmProxy_RenderThread(FRHICommandListImmediate& RHICmdList, const FMaterialRenderProxy* Proxy);

/** Total material draws issued this process — the test/demo observable. */
int64 GetDrawCount();

/** Draws skipped because the walk found no shader pair — the transient's observable. */
int64 GetShaderMissCount();

/** Draws skipped because the id did not resolve in the mirror — the unregistration observable. */
int64 GetUnresolvedCount();
} // namespace VaCuusMaterialDraw
