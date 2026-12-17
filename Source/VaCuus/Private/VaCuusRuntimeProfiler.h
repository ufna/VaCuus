// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
#include "Containers/TripleBuffer.h"
#include "VaCuusProfileCallbacks.h"

class IVaCuusDocumentHost;
class IVaCuusScriptHost;
struct FVaCuusViewStatus;
enum class EVaCuusCommandKind : uint8;

namespace VaCuusProfile
{
enum ESignal : uint32
{
	Load = 1 << 0, Resize = 1 << 1, Visibility = 1 << 2, Input = 1 << 3, Model = 1 << 4, Script = 1 << 5,
	Tree = 1 << 6, Geometry = 1 << 7, Scroll = 1 << 8, Paint = 1 << 9, Focus = 1 << 10,
};

struct FElement
{
	FString Label;
	FVector2f Position, Size, ScrollOffset;
	FColor Foreground, Background;
	float Opacity = 0;
	int32 Children = 0, Boxes = 0, Attributes = 0;
	bool bVisible = false, bFocused = false;
	uint32 Changes = 0;
	int32 ChangedFrames = 0;

	uint32 Compare(const FElement& Previous) const;
};

struct FWindow
{
	FCallbacks Callbacks;
	double TotalMs = 0, PeakMs = 0;
	int32 Samples = 0, Published = 0, Withheld = 0, Sleeping = 0, Deferred = 0;
	int32 Draws = 0, Commands = 0, Boxes = 0;
	uint32 Signals = 0, Pending = 0;
	bool bTruncated = false;
	TArray<FElement> Elements;

	void Inspect(IVaCuusDocumentHost& Host);
	void Record(IVaCuusDocumentHost& Host, const FVaCuusViewStatus& Status, bool bInspect);
	FString Summary(uint32 ViewId) const;
	TArray<FString> Details() const;
	void ResetCounters();
};

/** Only copied display text crosses to the game thread. All view bookkeeping stays on the UI thread. */
class FProfiler
{
public:
	void Track(uint32 View, const TSharedPtr<FVaCuusViewStatus>& Status);
	void Retire(uint32 View);
	void BeginFrame();
	void Pump(IVaCuusScriptHost& Scripts, double Now);
	void Command(uint32 View, EVaCuusCommandKind Kind);
	void Signal(uint32 View, ESignal Reason);
	void Record(uint32 View, IVaCuusDocumentHost& Host);
	void EndFrame();
	void DisplayOnGameThread();

private:
	friend FCallbacks* CurrentCallbacks(uint32 View);
	bool Includes(uint32 View) const { return Mode > 0 && (Filter == 0 || Filter == View); }
	TMap<uint32, TSharedPtr<FVaCuusViewStatus>> Statuses;
	TMap<uint32, FWindow> Windows;
	int32 Mode = 0;
	uint32 Filter = 0;
	double NextReport = 0;
	bool bReport = false;

	struct FLine
	{
		uint32 View;
		FString Message;
	};
	TTripleBuffer<TArray<FLine>> Screen;
};
}
#endif
