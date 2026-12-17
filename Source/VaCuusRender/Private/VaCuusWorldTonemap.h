// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "CoreMinimal.h"
#include "SceneView.h"
#include "SceneViewExtension.h"

class FVaCuusWorldSink;

/** The same quad as the material path, in homogeneous clip coordinates. */
struct FVaCuusPanelQuad
{
	FVector4f Origin;
	FVector4f Across;
	FVector4f Down;

	static FVaCuusPanelQuad Project(const FMatrix& LocalToClip, FIntPoint Size, FVector2D Pivot);
};

/**
 * The scene proxy submits only the views in which its quad was visible.
 * Mesh gathering can be parallel, so only value snapshots cross into the
 * render-thread post process callback.
 */
class FVaCuusWorldTonemap final : public FSceneViewExtensionBase
{
public:
	explicit FVaCuusWorldTonemap(const FAutoRegister& AutoRegister) : FSceneViewExtensionBase(AutoRegister) {}
	static TSharedRef<FVaCuusWorldTonemap> Acquire_GameThread();

	bool Collect(const FSceneView& View, const FMatrix& LocalToWorld, FIntPoint Size, FVector2D Pivot,
		bool bTwoSided, const TSharedPtr<FVaCuusWorldSink>& Sink);

	virtual void SubscribeToPostProcessingPass(EPostProcessingPass Pass, const FSceneView& InView,
		FAfterPassCallbackDelegateArray& InOutPassCallbacks, bool bIsPassEnabled) override;
	virtual void PostRenderViewFamily_RenderThread(FRDGBuilder& GraphBuilder, FSceneViewFamily& Family) override;

private:
	struct FPanel
	{
		TSharedPtr<FVaCuusWorldSink> Sink;
		FVaCuusPanelQuad Quad;
		double DistanceSquared;
	};

	FCriticalSection Lock;
	struct FViewPanels
	{
		const FSceneViewFamily* Family = nullptr;
		TArray<FPanel> Panels;
	};
	TMap<const FSceneView*, FViewPanels> Visible;
};
