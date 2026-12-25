// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once
#include "CoreMinimal.h"

#include "VaCuus.h"
#include "VaCuusCommandBuffer.h"
#include "VaCuusEngine.h"
#include "VaCuusFrameSink.h"
#include "VaCuusInputEvent.h"
#include "VaCuusReplayRenderer.h"
#include "VaCuusRmlDocumentHost.h"
#include "VaCuusUIThread.h"
#include "VaCuusViewStatus.h"

#include "HAL/PlatformProcess.h"
#include "Misc/ScopeExit.h"
#include "HAL/IConsoleManager.h"
#include "RenderingThread.h"
#include "RHICommandList.h"
#include "RHIGPUReadback.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace VaCuusCaptureHarness
{
class FCaptureSink final : public IVaCuusFrameSink
{
public:
	virtual void SetPendingBuffer_RenderThread(FRHICommandListImmediate&, TUniquePtr<FVaCuusCommandBuffer> InBuffer) override
	{
		check(IsInRenderingThread());
		Buffers.Add(MoveTemp(InBuffer));
	}

	virtual void ReleaseResources_RenderThread() override
	{
		check(IsInRenderingThread());
		Buffers.Empty();
	}

	/** No replayer, so no census: 0 allocated is the interface's "cannot say" (VaCuus-cyn). */
	virtual void GetPublishedTextureCensus(uint64& OutLogicalBytes, uint64& OutAllocatedBytes) const override
	{
		OutLogicalBytes = 0;
		OutAllocatedBytes = 0;
	}

	/** Written on the render thread, read on the game thread AFTER FlushRenderingCommands(). */
	TArray<TUniquePtr<FVaCuusCommandBuffer>> Buffers;
};

/** One UI frame at a time; the wake event coalesces, so N triggers are not N frames. */
inline bool RunFrames(FVaCuusUIThread& UIThread, int32 NumFrames)
{
	for (int32 Index = 0; Index < NumFrames; ++Index)
	{
		const uint64 Before = UIThread.GetFrameCount();
		UIThread.Trigger();
		if (!UIThread.WaitForFrameCount(Before + 1, 5.0))
		{
			return false;
		}
	}

	return true;
}

inline TArray<FColor> Draw(const FCaptureSink& Sink, int32 Samples, FIntPoint Size)
{
	IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("vacuus.ViewSampleCount"));
	const int32 Saved = CVar->GetInt();
	CVar->Set(Samples, ECVF_SetByCode);

	TArray<FColor> Pixels;
	ENQUEUE_RENDER_COMMAND(VaCuusLayerReadback)
	([&Pixels, &Sink, Size](FRHICommandListImmediate& RHICmdList)
		{
			FVaCuusReplayRenderer Replayer;
			// Production starts the large uploads of every queued buffer before the replay
			// pass consumes any of them. A payload under vacuus.AsyncTextureUploadBytes
			// stays in its buffer, so a caller can draw the same sink twice.
			for (const TUniquePtr<FVaCuusCommandBuffer>& Buffer : Sink.Buffers)
			{
				Replayer.BeginAsyncTextureUploads(RHICmdList, *Buffer);
			}
			// A backlogged Slate sink skips the original shadow draw. The next
			// published frame references the cached textures by handle alone.
			for (int32 Index = 0; Index + 1 < Sink.Buffers.Num(); ++Index)
			{
				Replayer.ConsumeResources(RHICmdList, *Sink.Buffers[Index]);
			}
			Replayer.Replay(RHICmdList, *Sink.Buffers.Last());
			if (FRHITexture* Target = Replayer.GetOutputRT())
			{
				if (Target->GetSizeXY() != Size)
				{
					Replayer.ReleaseResources();
					return;
				}
				RHICmdList.Transition(FRHITransitionInfo(Target, ERHIAccess::SRVMask, ERHIAccess::CopySrc));
				FRHIGPUTextureReadback Readback(TEXT("VaCuusLayerReadback"));
				Readback.EnqueueCopy(RHICmdList, Target);
				RHICmdList.SubmitAndBlockUntilGPUIdle();
				int32 Pitch = 0;
				if (Readback.IsReady())
				{
					if (const void* Data = Readback.Lock(Pitch))
					{
						const FColor* Rows = static_cast<const FColor*>(Data);
						for (int32 Y = 0; Y < Size.Y; ++Y)
						{
							Pixels.Append(Rows + int64(Y) * Pitch, Size.X);
						}
						Readback.Unlock();
					}
				}
			}
			Replayer.ReleaseResources();
		});
	FlushRenderingCommands();
	CVar->Set(Saved, ECVF_SetByCode);
	return Pixels;
}
} // namespace VaCuusCaptureHarness
#endif
