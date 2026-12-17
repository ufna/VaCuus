// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusRuntimeProfiler.h"

#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
#include "VaCuusDefines.h"
#include "VaCuusDocumentHost.h"
#include "VaCuusStats.h"
#include "VaCuusUIThread.h"
#include "VaCuusUIQueues.h"
#include "VaCuusViewStatus.h"

#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ComputedValues.h>

namespace VaCuusProfile
{
static TAutoConsoleVariable<int32> ProfileMode(TEXT("vacuus.Profile"), 0,
	TEXT("0 off, 1 per-view on-screen and log summary, 2 also compare element geometry and paint on publishes."));
static TAutoConsoleVariable<int32> ProfileView(TEXT("vacuus.Profile.View"), 0,
	TEXT("Profile just this view id. 0 includes every view."));
static TAutoConsoleVariable<int32> ProfileRow(TEXT("vacuus.Profile.Row"), -1,
	TEXT("Detailed profiler first row by DOM index. -1 ranks the eight most changed elements."));
static constexpr int32 MaxNodes = 4096;
static constexpr int32 MaxRows = 8;

static FString DescribeSignals(uint32 Signals)
{
	static const struct { uint32 Flag; const TCHAR* Name; } Names[] = {
		{Load, TEXT("document")}, {Resize, TEXT("resize")}, {Visibility, TEXT("visibility")},
		{Input, TEXT("input")}, {Model, TEXT("model")}, {Script, TEXT("script")},
		{Tree, TEXT("tree")}, {Geometry, TEXT("geometry")}, {Scroll, TEXT("scroll")},
		{Paint, TEXT("paint")}, {Focus, TEXT("focus")}
	};
	FString Result;
	for (const auto& Name : Names)
	{
		if ((Signals & Name.Flag) != 0)
		{
			if (!Result.IsEmpty())
			{
				Result += TEXT("+");
			}
			Result += Name.Name;
		}
	}
	return Result.IsEmpty() ? TEXT("-") : Result;
}

uint32 FElement::Compare(const FElement& Previous) const
{
	if (!Label.Equals(Previous.Label, ESearchCase::CaseSensitive))
	{
		return Tree;
	}
	uint32 Flags = 0;
	if (Children != Previous.Children || Attributes != Previous.Attributes) Flags |= Tree;
	if (Position != Previous.Position || Size != Previous.Size || Boxes != Previous.Boxes) Flags |= Geometry;
	if (ScrollOffset != Previous.ScrollOffset) Flags |= Scroll;
	if (Foreground != Previous.Foreground || Background != Previous.Background || Opacity != Previous.Opacity) Flags |= Paint;
	if (bVisible != Previous.bVisible) Flags |= Visibility;
	if (bFocused != Previous.bFocused) Flags |= Focus;
	return Flags;
}

static FColor Color(Rml::Colourb Value)
{
	return FColor(Value.red, Value.green, Value.blue, Value.alpha);
}

void FWindow::Inspect(IVaCuusDocumentHost& Host)
{
	check(FVaCuusUIThread::IsInUIThread());
	Rml::Context* Context = Host.GetContext();
	if (!Context)
	{
		return;
	}

	// Bound both the walk and the retained rows. No DOM pointer or form content survives it.
	TArray<Rml::Element*, TInlineAllocator<64>> Stack;
	for (int I = FMath::Min(MaxNodes, Context->GetNumDocuments()) - 1; I >= 0; --I)
	{
		if (auto* Document = Context->GetDocument(I))
		{
			Stack.Add(Document);
		}
	}

	const bool bHasBaseline = !Elements.IsEmpty();
	Boxes = 0;
	bTruncated = Context->GetNumDocuments() > MaxNodes;
	int32 Count = 0;
	while (!Stack.IsEmpty() && Count < MaxNodes)
	{
		auto* Node = Stack.Pop(EAllowShrinking::No);
		FElement Row;
		Row.Label = UTF8_TO_TCHAR(Node->GetTagName().c_str());
		if (!Node->GetId().empty())
		{
			Row.Label += TEXT("#");
			Row.Label += UTF8_TO_TCHAR(Node->GetId().c_str());
		}
		Row.Label.LeftInline(96);
		Row.Label.ReplaceCharInline(TEXT('\n'), TEXT(' '));
		Row.Label.ReplaceCharInline(TEXT('\r'), TEXT(' '));
		const auto Position = Node->GetAbsoluteOffset(Rml::BoxArea::Border);
		const auto Size = Node->GetBox().GetSize(Rml::BoxArea::Border);
		Row.Position = FVector2f(Position.x, Position.y);
		Row.Size = FVector2f(Size.x, Size.y);
		Row.ScrollOffset = FVector2f(Node->GetScrollLeft(), Node->GetScrollTop());
		Row.Foreground = Color(Node->GetComputedValues().color());
		Row.Background = Color(Node->GetComputedValues().background_color());
		Row.Opacity = Node->GetComputedValues().opacity();
		Row.bVisible = Node->IsVisible(true);
		Row.bFocused = Context->GetFocusElement() == Node;
		Row.Boxes = Node->GetNumBoxes();
		Row.Children = Node->GetNumChildren();
		Row.Attributes = Node->GetNumAttributes();
		Boxes += Row.Boxes;
		const int32 Visit = FMath::Min(Row.Children, MaxNodes - Count - 1 - Stack.Num());
		bTruncated |= Visit != Row.Children;
		for (int I = Visit - 1; I >= 0; --I)
		{
			Stack.Add(Node->GetChild(I));
		}

		if (Elements.IsValidIndex(Count))
		{
			const auto& Previous = Elements[Count];
			const uint32 Diff = Row.Compare(Previous);
			Signals |= Diff;
			const bool bSame = Row.Label.Equals(Previous.Label, ESearchCase::CaseSensitive);
			Row.Changes = Diff | (bSame ? Previous.Changes : 0);
			Row.ChangedFrames = (Diff != 0 ? 1 : 0) + (bSame ? Previous.ChangedFrames : 0);
			Elements[Count] = MoveTemp(Row);
		}
		else
		{
			if (bHasBaseline) Signals |= Tree;
			Elements.Add(MoveTemp(Row));
		}
		++Count;
	}
	if (Count < Elements.Num())
	{
		Signals |= Tree;
		Elements.SetNum(Count, EAllowShrinking::No);
	}
}

void FWindow::Record(IVaCuusDocumentHost& Host, const FVaCuusViewStatus& Status, bool bInspect)
{
	check(FVaCuusUIThread::IsInUIThread());
	const uint64 RecordedBefore = Status.FramesRecorded.load(std::memory_order_relaxed);
	const uint64 PublishedBefore = Status.FramesPublished.load(std::memory_order_relaxed);
	const uint64 SleptBefore = Status.FramesSlept.load(std::memory_order_relaxed);
	const double Start = FPlatformTime::Seconds();
	Host.RecordAndPublishFrame();
	const double Cost = (FPlatformTime::Seconds() - Start) * 1000;
	TotalMs += Cost;
	PeakMs = FMath::Max(PeakMs, Cost);
	++Samples;

	const bool bPublished = PublishedBefore != Status.FramesPublished.load(std::memory_order_relaxed);
	if (bPublished)
	{
		++Published;
		Signals |= Pending;
	}
	else if (RecordedBefore != Status.FramesRecorded.load(std::memory_order_relaxed))
	{
		++Withheld;
	}
	else if (SleptBefore != Status.FramesSlept.load(std::memory_order_relaxed))
	{
		++Sleeping;
	}
	else
	{
		++Deferred;
	}
	Pending = 0;
	Draws = Status.LastPublishedDrawCalls.load(std::memory_order_relaxed);
	Commands = Status.LastPublishedCommands.load(std::memory_order_relaxed);
	if (bInspect && (bPublished || (Samples == 1 && Elements.IsEmpty())))
	{
		Inspect(Host);
	}
}

FString FWindow::Summary(uint32 ViewId) const
{
	return FString::Printf(
		TEXT("VaCuus %u | host %.3f ms avg %.3f peak | published %d withheld %d sleep %d deferred %d | ")
		TEXT("last draws %d commands %d | observed %s | JS callbacks %.3f ms avg (%llu timers %llu rAF)"),
		ViewId, TotalMs / FMath::Max(1, Samples), PeakMs, Published, Withheld, Sleeping, Deferred,
		Draws, Commands, *DescribeSignals(Signals), Callbacks.TotalMs / FMath::Max(1, Callbacks.Samples),
		Callbacks.Timers, Callbacks.AnimationFrames);
}

TArray<FString> FWindow::Details() const
{
	TArray<int32> Order;
	const int32 FirstRow = ProfileRow.GetValueOnAnyThread();
	for (int32 I = FMath::Max(0, FirstRow); I < Elements.Num(); ++I)
	{
		Order.Add(I);
	}
	Order.Sort([this, FirstRow](int32 A, int32 B)
	{
		if (FirstRow >= 0) return A < B;
		const auto& L = Elements[A];
		const auto& R = Elements[B];
		if (L.ChangedFrames != R.ChangedFrames) return L.ChangedFrames > R.ChangedFrames;
		if (L.bFocused != R.bFocused) return L.bFocused;
		if (L.Children != R.Children) return L.Children > R.Children;
		return A < B;
	});

	TArray<FString> Lines;
	Lines.Add(FString::Printf(TEXT("DOM nodes %d%s boxes %d base objects >= %llu B"),
		Elements.Num(), bTruncated ? TEXT(" (truncated)") : TEXT(""), Boxes,
		uint64(Elements.Num()) * uint64(sizeof(Rml::Element))));
	for (int32 I = 0; I < FMath::Min(MaxRows, Order.Num()); ++I)
	{
		const auto& Row = Elements[Order[I]];
		Lines.Add(FString::Printf(
			TEXT("[%d] %s (%.1f,%.1f) %.1fx%.1f boxes %d children %d attrs %d scroll %.0f,%.0f ")
			TEXT("opacity %.2f%s%s changed %d %s"),
			Order[I], *Row.Label, Row.Position.X, Row.Position.Y, Row.Size.X, Row.Size.Y, Row.Boxes,
			Row.Children, Row.Attributes, Row.ScrollOffset.X, Row.ScrollOffset.Y, Row.Opacity,
			Row.bVisible ? TEXT("") : TEXT(" hidden"), Row.bFocused ? TEXT(" focused") : TEXT(""),
			Row.ChangedFrames, *DescribeSignals(Row.Changes)));
	}
	return Lines;
}

void FWindow::ResetCounters()
{
	Callbacks = {};
	TotalMs = PeakMs = 0;
	Samples = Published = Withheld = Sleeping = Deferred = 0;
	Signals = Pending = 0;
	for (FElement& Row : Elements)
	{
		Row.ChangedFrames = Row.Changes = 0;
	}
}

void FProfiler::Track(uint32 View, const TSharedPtr<FVaCuusViewStatus>& Status)
{
	check(FVaCuusUIThread::IsInUIThread());
	Statuses.Add(View, Status);
}

void FProfiler::Retire(uint32 View)
{
	check(FVaCuusUIThread::IsInUIThread());
	Statuses.Remove(View);
	Windows.Remove(View);
}

void FProfiler::BeginFrame()
{
	check(FVaCuusUIThread::IsInUIThread());
	const int32 NewMode = ProfileMode.GetValueOnAnyThread();
	const uint32 NewFilter = uint32(FMath::Max(0, ProfileView.GetValueOnAnyThread()));
	if (NewMode != Mode || NewFilter != Filter)
	{
		Windows.Empty();
		Mode = NewMode;
		Filter = NewFilter;
		NextReport = 0;
	}
	bReport = Mode > 0 && FPlatformTime::Seconds() >= NextReport;
}

// A library test may pump QuickJS on its own thread. The scoped pointer belongs
// exclusively to the worker that entered Pump and disappears before recording.
static thread_local FProfiler* ActivePump = nullptr;

void FProfiler::Pump(IVaCuusScriptHost& Scripts, double Now)
{
	check(FVaCuusUIThread::IsInUIThread());
	TGuardValue<FProfiler*> Scope(ActivePump, Mode > 0 ? this : nullptr);
	Scripts.PumpFrame(Now);
}

FCallbacks* CurrentCallbacks(uint32 View)
{
	if (!ActivePump) return nullptr;
	check(FVaCuusUIThread::IsInUIThread());
	if (!ActivePump->Includes(View) || !ActivePump->Statuses.Contains(View)) return nullptr;
	return &ActivePump->Windows.FindOrAdd(View).Callbacks;
}

void FProfiler::Command(uint32 View, EVaCuusCommandKind Kind)
{
	check(FVaCuusUIThread::IsInUIThread());
	if (!Includes(View)) return;
	switch (Kind)
	{
	case EVaCuusCommandKind::LoadDocumentFile:
	case EVaCuusCommandKind::LoadDocumentMemory:
	case EVaCuusCommandKind::CloseDocument: Signal(View, Load); break;
	case EVaCuusCommandKind::Resize: Signal(View, Resize); break;
	case EVaCuusCommandKind::SetVisible: Signal(View, Visibility); break;
	case EVaCuusCommandKind::ExecuteScript:
	case EVaCuusCommandKind::CallScriptFunction: Signal(View, Script); break;
	default: break;
	}
}

void FProfiler::Signal(uint32 View, ESignal Reason)
{
	check(FVaCuusUIThread::IsInUIThread());
	if (Includes(View) && Statuses.Contains(View))
	{
		Windows.FindOrAdd(View).Pending |= Reason;
	}
}

void FProfiler::Record(uint32 View, IVaCuusDocumentHost& Host)
{
	check(FVaCuusUIThread::IsInUIThread());
	if (Includes(View))
	{
		Windows.FindOrAdd(View).Record(Host, *Statuses.FindChecked(View), Mode >= 2);
	}
	else
	{
		Host.RecordAndPublishFrame();
	}
}

void FProfiler::EndFrame()
{
	check(FVaCuusUIThread::IsInUIThread());
	if (!bReport) return;
	NextReport = FPlatformTime::Seconds() + 1.0;
	auto& Lines = Screen.GetWriteBuffer();
	Lines.Reset();
	for (auto& Pair : Windows)
	{
		FWindow& Window = Pair.Value;
		if (Window.Samples > 0)
		{
			FString Message = Window.Summary(Pair.Key);
			UE_LOG(LogVaCuus, Display, TEXT("%s"), *Message);
			if (Mode >= 2)
			{
				const auto Details = Window.Details();
				for (const FString& Row : Details)
				{
					UE_LOG(LogVaCuus, Display, TEXT("VaCuus %u | %s"), Pair.Key, *Row);
				}
				Message += TEXT("\n") + Details[0];
				if (Details.Num() > 1)
				{
					Message += TEXT("\n") + Details[1];
				}
			}
			Lines.Add({Pair.Key, MoveTemp(Message)});
		}
		Window.ResetCounters();
	}
	if (!Lines.IsEmpty())
	{
		UE_LOG(LogVaCuus, Display, TEXT("VaCuus process | resident textures %d logical %llu B allocated %llu B"),
			FVaCuusPerfLog::GetResidentTextureCount(), FVaCuusPerfLog::GetResidentTextureBytes(),
			FVaCuusPerfLog::GetResidentTextureAllocatedBytes());
		Screen.SwapWriteBuffers();
	}
}

void FProfiler::DisplayOnGameThread()
{
	check(IsInGameThread());
	if (!Screen.IsDirty()) return;
	const auto& Lines = Screen.SwapAndRead();
	if (GEngine && ProfileMode.GetValueOnGameThread() > 0)
	{
		for (const auto& Line : Lines)
		{
			GEngine->AddOnScreenDebugMessage(0x5641435500000000ull | uint64(Line.View), 1.5f, FColor::Cyan, Line.Message);
		}
	}
}
}
#endif
