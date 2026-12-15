// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.

#include "Misc/AutomationTest.h"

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

namespace VaCuusLayerCaptureTest
{
static const FIntPoint GViewSize(256, 150);

// A coloured mask exposes accidental draws into the parent. The hover target
// forces a new frame without changing any of the shadow cache keys.
static const TCHAR* GDocument = TEXT(R"(<rml>
<head><style>
body { display: block; width: 100%; height: 100%; }
div { display: block; position: absolute; width: 40px; height: 32px; top: 16px; background-color: #0000FF; }
#hard { left: 16px; box-shadow: 12px 0px 0px #FF00FF; }
#soft { left: 96px; box-shadow: 12px 0px 8px #FF0000; }
#inner { left: 184px; box-shadow: inset 12px 0px 0px #00FF00; }
#masked { top: 76px; left: 16px; width: 100px; mask-image: linear-gradient(to right, #00FF00, #00FF0000); }
#nested { top: 76px; left: 128px; height: 48px; background-color: #00000000; mask-image: linear-gradient(to right, #00000080, #00000080); }
#nested div { top: 0px; left: 0px; mask-image: linear-gradient(to right, #00000080, #00000080); }
#control { top: 76px; left: 184px; }
#control:hover { background-color: #FFFF00; }
#blur { left: 16px; top: 118px; height: 20px; filter: blur(4px); }
#combo { left: 88px; top: 118px; height: 20px; filter: blur(4px); mask-image: linear-gradient(to right, #00000080, #00000080); }
</style></head>
<body>
	<div id="hard"/>
	<div id="soft"/>
	<div id="inner"/>
	<div id="masked"/>
	<div id="nested"><div/></div>
	<div id="blur"/>
	<div id="combo"/>
	<div id="control"/>
</body>
</rml>)");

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
static bool RunFrames(FVaCuusUIThread& UIThread, int32 NumFrames)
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

static TArray<FColor> Draw(const FCaptureSink& Sink, int32 Samples)
{
	IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("vacuus.ViewSampleCount"));
	const int32 Saved = CVar->GetInt();
	CVar->Set(Samples, ECVF_SetByCode);

	TArray<FColor> Pixels;
	ENQUEUE_RENDER_COMMAND(VaCuusLayerReadback)
	([&Pixels, &Sink](FRHICommandListImmediate& RHICmdList)
		{
			FVaCuusReplayRenderer Replayer;
			// A backlogged Slate sink skips the original shadow draw. The next
			// published frame references the cached textures by handle alone.
			for (int32 Index = 0; Index + 1 < Sink.Buffers.Num(); ++Index)
			{
				Replayer.ConsumeResources(RHICmdList, *Sink.Buffers[Index]);
			}
			Replayer.Replay(RHICmdList, *Sink.Buffers.Last());
			if (FRHITexture* Target = Replayer.GetOutputRT())
			{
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
						for (int32 Y = 0; Y < GViewSize.Y; ++Y)
						{
							Pixels.Append(Rows + int64(Y) * Pitch, GViewSize.X);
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
} // namespace VaCuusLayerCaptureTest

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusLayerCaptureTest, "VaCuus.Render.LayerCapture.ShadowsAndMasks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusLayerCaptureTest::RunTest(const FString& Parameters)
{
	using namespace VaCuusLayerCaptureTest;

	if (!FPlatformProcess::SupportsMultithreading())
	{
		AddInfo(TEXT("Skipped: no multithreading support, so there is no UI thread to drive"));
		return true;
	}

	if (!TestFalse(TEXT("RmlUi is down before the test"), FVaCuusEngine::Get().IsInitialized()))
	{
		return false;
	}

	FVaCuusModule& Module = FVaCuusModule::Get();
	FVaCuusUIThread* UIThread = Module.GetOrStartUIThread();
	if (!TestNotNull(TEXT("UI thread"), UIThread))
	{
		return false;
	}

	ON_SCOPE_EXIT
	{
		Module.StopUIThread();
	};

	const TSharedRef<FCaptureSink> Sink = MakeShared<FCaptureSink>();
	const TSharedRef<FVaCuusViewStatus> Status = MakeShared<FVaCuusViewStatus>();

	TUniquePtr<FVaCuusRmlDocumentHost> OwnedHost = MakeUnique<FVaCuusRmlDocumentHost>(Sink);

	const uint32 ViewId = UIThread->AllocateViewId();
	UIThread->EnqueueAddView(ViewId, MoveTemp(OwnedHost), GViewSize, Status);
	UIThread->EnqueueLoadDocumentFromMemory(ViewId, GDocument, 1);
	if (!TestTrue(TEXT("initial frames ran"), RunFrames(*UIThread, 10)))
	{
		return false;
	}
	FlushRenderingCommands();
	const int32 Published = Sink->Buffers.Num();
	if (!TestTrue(TEXT("initial document published"), Published > 0) ||
		!TestTrue(TEXT("idle frames ran"), RunFrames(*UIThread, 20)))
	{
		return false;
	}
	FlushRenderingCommands();
	TestEqual(TEXT("static shadows and masks allow the view to sleep"), Sink->Buffers.Num(), Published);

	UIThread->EnqueueInput(ViewId, FVaCuusInputEvent::MouseMove(FIntPoint(200, 86), {}));
	if (!TestTrue(TEXT("hover frames ran"), RunFrames(*UIThread, 3)))
	{
		return false;
	}
	FlushRenderingCommands();
	if (!TestTrue(TEXT("hover published a new frame"), Sink->Buffers.Num() > Published))
	{
		return false;
	}

	const FVaCuusCommandBuffer& Last = *Sink->Buffers.Last();
	TestTrue(TEXT("hover reuses cached textures"), Last.NewLayerTextures.IsEmpty());
	int32 NumCaptures = 0;
	for (const auto& Buffer : Sink->Buffers)
	{
		for (const FVaCuusLayerTextureData& Capture : Buffer->NewLayerTextures)
		{
			++NumCaptures;
			TestTrue(TEXT("captured shadow includes its draw commands"), !Capture.Commands.IsEmpty());
			TestTrue(TEXT("the hover frame references the cached shadow"), Last.Commands.ContainsByPredicate(
				[&Capture](const FVaCuusCommand& Command)
				{
					return Command.Type == EVaCuusCommandType::DrawGeometry && Command.Texture == Capture.Texture;
				}));
		}
	}
	TestEqual(TEXT("each distinct shadow captured once"), NumCaptures, 3);

	int32 NumMasks = 0;
	for (const FVaCuusCommand& Command : Last.Commands)
	{
		if (Command.Type == EVaCuusCommandType::PopLayer && (Command.Texture & VaCuusMaskFilterBit))
		{
			++NumMasks;
			TestTrue(TEXT("mask consumed by a composite"), Last.CompositeFilters.Contains(Command.Texture));
		}
	}
	TestEqual(TEXT("all four masks captured"), NumMasks, 4);
	// BoxShadowCache.cpp:37-59 stores a callback texture and geometry owned
	// by one render manager. The next view needs its own resources even if
	// every byte of its stylesheet matches a document that is still alive.
	const auto SecondSink = MakeShared<FCaptureSink>();
	const uint32 SecondView = UIThread->AllocateViewId();
	UIThread->EnqueueAddView(SecondView, MakeUnique<FVaCuusRmlDocumentHost>(SecondSink), GViewSize, MakeShared<FVaCuusViewStatus>());
	UIThread->EnqueueLoadDocumentFromMemory(SecondView, GDocument, 1);
	if (!TestTrue(TEXT("second view frames ran"), RunFrames(*UIThread, 4)))
	{
		return false;
	}
	FlushRenderingCommands();
	int32 SecondCaptures = 0;
	for (const auto& Buffer : SecondSink->Buffers)
	{
		SecondCaptures += Buffer->NewLayerTextures.Num();
	}
	TestEqual(TEXT("identical shadows are isolated by render manager"), SecondCaptures, 3);

	if (GUsingNullRHI)
	{
		AddInfo(TEXT("NullRHI checked capture and reuse. Pixel probes require an RHI."));
		return true;
	}

	for (int32 Samples : {1, 4})
	{
		const TArray<FColor> Pixels = Draw(*Sink, Samples);
		if (!TestEqual(TEXT("GPU readback"), Pixels.Num(), GViewSize.X * GViewSize.Y))
		{
			return false;
		}
		const auto Probe = [this, &Pixels, Samples](int32 X, int32 Y, FColor Expected, int32 Tolerance = 3)
		{
			const FColor Actual = Pixels[Y * GViewSize.X + X];
			TestTrue(FString::Printf(TEXT("%dx probe (%d,%d) expected %s +/- %d, saw %s"),
				Samples, X, Y, *Expected.ToString(), Tolerance, *Actual.ToString()),
				FMath::Abs(int32(Actual.R) - Expected.R) <= Tolerance &&
				FMath::Abs(int32(Actual.G) - Expected.G) <= Tolerance &&
				FMath::Abs(int32(Actual.B) - Expected.B) <= Tolerance &&
				FMath::Abs(int32(Actual.A) - Expected.A) <= Tolerance);
		};
		Probe(36, 32, FColor::Blue);
		Probe(62, 32, FColor::Magenta);
		Probe(73, 32, FColor::Transparent);
		Probe(116, 32, FColor::Blue);
		Probe(147, 32, FColor(140, 0, 0, 140), 30);
		Probe(153, 32, FColor(22, 0, 0, 22), 16);
		Probe(189, 32, FColor::Green);
		Probe(210, 32, FColor::Blue);
		// The decorator interpolates stops with smoothstep (VaCuusGradient.usf:81-90).
		for (int32 X : {26, 66, 106})
		{
			const float T = (X + 0.5f - 16.0f) / 100.0f;
			const uint8 Alpha = uint8(FMath::RoundToInt(255.0f * (1.0f - T * T * (3.0f - 2.0f * T))));
			Probe(X, 90, FColor(0, 0, Alpha, Alpha), 2);
		}
		Probe(148, 90, FColor(0, 0, 64, 64));
		Probe(200, 86, FColor::Yellow);
		// At sigma 4 the edge is softened on both sides. A following
		// 50% alpha mask halves the inside and removes the outside.
		Probe(55, 128, FColor(0, 0, 138, 138), 8);
		Probe(56, 128, FColor(0, 0, 113, 113), 8);
		Probe(127, 128, FColor(0, 0, 69, 69), 5);
		Probe(128, 128, FColor::Transparent);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
