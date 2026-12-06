#pragma once

#ifdef RMLUI_TRACY_PROFILING

	#include <tracy/Tracy.hpp>

	#define RMLUI_ZoneNamed(varname, active) ZoneNamed(varname, active)
	#define RMLUI_ZoneNamedN(varname, name, active) ZoneNamedN(varname, name, active)
	#define RMLUI_ZoneNamedC(varname, color, active) ZoneNamedC(varname, color, active)
	#define RMLUI_ZoneNamedNC(varname, name, color, active) ZoneNamedNC(varname, name, color, active)

	#define RMLUI_ZoneScoped ZoneScoped
	#define RMLUI_ZoneScopedN(name) ZoneScopedN(name)
	#define RMLUI_ZoneScopedC(color) ZoneScopedC(color)
	#define RMLUI_ZoneScopedNC(name, color) ZoneScopedNC(name, color)

	#define RMLUI_ZoneText(txt, size) ZoneText(txt, size)
	#define RMLUI_ZoneName(txt, size) ZoneName(txt, size)

	#define RMLUI_TracyPlot(name, val) TracyPlot(name, val)

	#define RMLUI_FrameMark FrameMark
	#define RMLUI_FrameMarkNamed(name) FrameMarkNamed(name)
	#define RMLUI_FrameMarkStart(name) FrameMarkStart(name)
	#define RMLUI_FrameMarkEnd(name) FrameMarkEnd(name)

#elif defined(RMLUI_UE_INSIGHTS_PROFILING)

	// VaCuus patch #26: RmlUi's zones as Unreal Insights CPU scopes, on the cpu trace channel. Names are
	// static strings, as TRACE_CPUPROFILER_EVENT_SCOPE_STR requires (CpuProfilerTrace.h:425-428):
	// the function for a bare zone, the literal for a named one. Colours, plots, frame marks and
	// zone text have no Insights counterpart and compile to nothing.
	//
	// Pushed and popped: the engine header pulls in WindowsPlatformCompilerSetup.h, whose
	// `#pragma warning(error: 4800 ...)` (line 36) would otherwise hold for the rest of every RmlUi
	// source including this, turning RmlUi's own implicit bool conversions into errors.
	#if defined(_MSC_VER)
		#pragma warning(push)
	#endif
	#include "ProfilingDebugging/CpuProfilerTrace.h"
	#if defined(_MSC_VER)
		#pragma warning(pop)
	#endif

	#define RMLUI_ZoneNamed(varname, active)
	#define RMLUI_ZoneNamedN(varname, name, active) TRACE_CPUPROFILER_EVENT_SCOPE_STR(name)
	#define RMLUI_ZoneNamedC(varname, color, active)
	#define RMLUI_ZoneNamedNC(varname, name, color, active) TRACE_CPUPROFILER_EVENT_SCOPE_STR(name)

	#define RMLUI_ZoneScoped TRACE_CPUPROFILER_EVENT_SCOPE_STR(__FUNCTION__)
	#define RMLUI_ZoneScopedN(name) TRACE_CPUPROFILER_EVENT_SCOPE_STR(name)
	#define RMLUI_ZoneScopedC(color) TRACE_CPUPROFILER_EVENT_SCOPE_STR(__FUNCTION__)
	#define RMLUI_ZoneScopedNC(name, color) TRACE_CPUPROFILER_EVENT_SCOPE_STR(name)

	#define RMLUI_ZoneText(txt, size)
	#define RMLUI_ZoneName(txt, size)

	#define RMLUI_TracyPlot(name, val)

	#define RMLUI_FrameMark
	#define RMLUI_FrameMarkNamed(name)
	#define RMLUI_FrameMarkStart(name)
	#define RMLUI_FrameMarkEnd(name)

#else

	#define RMLUI_ZoneNamed(varname, active)
	#define RMLUI_ZoneNamedN(varname, name, active)
	#define RMLUI_ZoneNamedC(varname, color, active)
	#define RMLUI_ZoneNamedNC(varname, name, color, active)

	#define RMLUI_ZoneScoped
	#define RMLUI_ZoneScopedN(name)
	#define RMLUI_ZoneScopedC(color)
	#define RMLUI_ZoneScopedNC(name, color)

	#define RMLUI_ZoneText(txt, size)
	#define RMLUI_ZoneName(txt, size)

	#define RMLUI_TracyPlot(name, val)

	#define RMLUI_FrameMark
	#define RMLUI_FrameMarkNamed(name)
	#define RMLUI_FrameMarkStart(name)
	#define RMLUI_FrameMarkEnd(name)

#endif
