// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

using UnrealBuildTool;
using EpicGames.Core;
using System.IO;

public class VaCuusRml : ModuleRules
{
	public VaCuusRml(ReadOnlyTargetRules Target) : base(Target)
	{
		// THE PLATFORM REFUSAL, MADE AUDIBLE IN THE ONE CASE WE CAN STILL SPEAK IN.
		//
		// VaCuus.uplugin declares SupportedTargetPlatforms. For the ordinary case -- a
		// project that just enables the plugin -- UBT honours that by DROPPING the plugin
		// before a line of this file runs: AddPlugin returns null after a
		// Logger.LogTrace (UEBuildTarget.cs:5842-5846), and LogTrace is below UBT's
		// default output level, so nothing is printed at all. (GlobalOptions.cs:28 sets
		// LogOutputLevel = LogEventType.Log, which is LogLevel.Debug --
		// EpicGames.Core/Logging/Log.cs:52; the filter is `logLevel >= OutputLevel`
		// at Log.cs:1244, and LogTrace is LogLevel.Trace, below Debug.)
		// Measured on this tree, not assumed: a LinuxArm64 game target for this plugin's
		// own host project -- a
		// platform outside the declared list, standing in for Android -- exits 0, builds
		// a target with zero VaCuus modules, and mentions the plugin nowhere in the UBT
		// log unless -VeryVerbose is passed. Nothing this file can do reaches that case.
		//
		// The case it CAN reach is the nastier one. When a project module names a VaCuus
		// module in its dependencies, UBT resolves and compiles that module even though
		// it just dropped the plugin -- same LinuxArm64 target, a module depending on
		// "VaCuus", and VaCuus + VaCuusRml land in the target while VaCuusRender and
		// VaCuusJs stay out. That is a half-plugin with no renderer, no staged .uplugin
		// and no message. Refuse it here, by name, so the buyer reads a sentence instead
		// of debugging an absent UI.
		//
		// Why this module carries the guard: every other module in the plugin depends on
		// VaCuusRml (VaCuus.Build.cs:41, VaCuusRender.Build.cs:118, VaCuusJs.Build.cs:99),
		// so this constructor is on every path a dependent module can take and one guard
		// covers all of them.
		//
		// Why the descriptor is re-read rather than a platform list copied into this file:
		// a copy is a second source of truth that nothing keeps in sync. This asks the
		// SAME method the engine asks (PluginDescriptor.SupportsTargetPlatform,
		// PluginDescriptor.cs:753-763) of the SAME file, so the guard cannot disagree with
		// the descriptor even in principle -- editing one edits both.
		FileReference DescriptorFile =
			FileReference.Combine(new DirectoryReference(PluginDirectory), "VaCuus.uplugin");
		PluginDescriptor Descriptor = PluginDescriptor.FromFile(DescriptorFile);
		if (!Descriptor.SupportsTargetPlatform(Target.Platform))
		{
			string Declared = string.Join(", ", Descriptor.GetSupportedTargetPlatformNames() ?? new string[0]);
			throw new BuildException(
				$"VaCuus does not support {Target.Platform}. VaCuus.uplugin declares SupportedTargetPlatforms " +
				$"= [{Declared}], and the plugin has never been built or run anywhere else. You are seeing this " +
				$"message -- rather than the plugin quietly vanishing, which is what happens without a module " +
				$"dependency -- because one of your modules depends on a VaCuus module, which makes UBT compile " +
				$"part of the plugin even after dropping it for {Target.Platform}. Drop the dependency for this " +
				$"platform, or ask for the platform.");
		}

		PCHUsage = PCHUsageMode.NoPCHs;
		bUseUnity = false;
		CppCompileWarningSettings.UndefinedIdentifierWarningLevel = WarningLevel.Off;
		CppCompileWarningSettings.ShadowVariableWarningLevel = WarningLevel.Off;
		bWarningsAsErrors = false;
		bEnableExceptions = false;
		CppStandard = CppStandardVersion.Cpp20;

		string RmlRoot = Path.Combine(ModuleDirectory, "../ThirdParty/RmlUi");

		// SYSTEM, not plain, and the first Win64 build is what proved it has to be. The
		// vendored headers are compiled by OUR modules' TUs, not just this one, and those
		// modules cannot relax warnings: UEBuildModuleCPP.cs:2669 is
		// `Result.bWarningsAsErrors |= Rules.bWarningsAsErrors`, an OR, so a module can only
		// ever turn warnings-as-errors ON. (Which also means the `bWarningsAsErrors = false`
		// above never did anything -- kept only because it still documents the intent for
		// this module's own vendored .cpp TUs.) MSVC then runs /W4 /WX over RmlUi's headers
		// and stops the build on C4800 at DataVariable.h:25 and DataModelHandle.h:22 --
		// `explicit operator bool() const { return definition; }`, a pointer-to-bool
		// conversion that is idiomatic C++ and that clang does not warn about at all, which
		// is exactly why Linux and macOS never saw this.
		//
		// A system include path is the engine's own answer: VCToolChain.cs:281-289 turns it
		// into `/external:I` plus `/external:W0` on MSVC (warning level 0 INSIDE those
		// headers, so nothing is emitted for /WX to promote), and on clang the flag is
		// `-isystem`: ClangToolChain.cs:649 maps every SystemIncludePath through
		// GetSystemIncludePathArgument, and that method is where the literal `-isystem`
		// is written (:636-638). Cite both -- opening :649 alone shows a dispatch and not
		// the flag, which is how this citation read as evidence it did not carry. This
		// covers every clang target, not just the two we ship: AndroidToolChain
		// (AndroidToolChain.cs:17) and IOSToolChain via AppleToolChain
		// (IOSToolChain.cs:15, AppleToolChain.cs:20) both derive from ClangToolChain.
		// Warnings in our OWN code are untouched on every platform; only the vendored
		// headers go quiet.
		PublicSystemIncludePaths.Add(Path.Combine(RmlRoot, "Include"));
		// RmlUi 6.3 always supplies custom RTTI; identify this vendored release in diagnostics.
		PrivateDefinitions.Add("RMLUI_VERSION=\"6.3\"");

		// RMLUI_DEBUG: DELIBERATELY NOT DEFINED HERE, IN ANY CONFIGURATION -- this comment is
		// the decision record (bead VaCuus-akj.11). The vendored default chain is
		// Include/RmlUi/Core/Platform.h:20-21 (`#if !defined NDEBUG && !defined RMLUI_DEBUG`
		// -> define it), and UBT compiles every configuration this plugin ships with NDEBUG
		// set, so RMLUI_DEBUG is off everywhere and RMLUI_ASSERT / RMLUI_ASSERTMSG /
		// RMLUI_ERROR(MSG) expand to nothing (Debug.h:45-52).
		//
		// Why that is acceptable -- the M2-corrected premise, decided rather than drifted
		// into: what the asserts guard is NOT RmlUi's only diagnostic. Rml::Log::Message is an
		// ordinary unconditional function and every LT_ERROR/LT_WARNING in the library reaches
		// LogVaCuus through FVaCuusSystemInterface::LogMessage (VaCuusSystemInterface.cpp
		// carries the whole argument, :68-90). Only the ASSERT family is gone, so the standing
		// rule is: an RmlUi API whose sole failure signal is an assert is silent here, and
		// VaCuus checks that precondition itself at the call site.
		//
		// Local-debug recipe, when chasing a bug inside the vendored library: add
		//     PublicDefinitions.Add("RMLUI_DEBUG=1");
		// beside this comment (Public, because the assert macros appear in RmlUi HEADERS that
		// every dependent module compiles -- a Private define would build this module's TUs
		// with asserts and everyone else's without). Rml::Assert then logs LT_ASSERT through
		// the system interface and RMLUI_BREAK traps. Do not ship it: the assert bodies cost
		// real work on hot paths, which is why the shipped answer stays OFF.

		// itlib (vendored inside RmlUi) throws in a few container paths; monolithic/non-editor
		// targets compile with exceptions disabled and UBT only lets a module turn exceptions ON
		// (bEnableExceptions |= ...), so the library's no-throw mode is the only option.
		// Public because Config.h pulls flat_map.hpp into every consumer of the RmlUi headers.
		PublicDefinitions.Add("ITLIB_FLAT_MAP_NO_THROW=1");

		if (Target.LinkType == TargetLinkType.Monolithic)
		{
			PublicDefinitions.Add("RMLUI_STATIC_LIB=1");
		}
		else
		{
			// Shared-library decorations (see Include/RmlUi/Core/Header.h): without
			// RMLUI_STATIC_LIB, RMLUICORE_API is visibility("default") on non-Windows,
			// and on Win32 RMLUI_CORE_EXPORTS flips dllexport (compiling this module)
			// vs dllimport (consumers), so Rml symbols cross the module boundary.
			PrivateDefinitions.Add("RMLUI_CORE_EXPORTS=1");
		}

		// Compile-time switch in Core.cpp that installs FontEngineInterfaceDefault
		// (FreeType) as the default font engine; only read by .cpp files, so Private.
		PrivateDefinitions.Add("RMLUI_FONT_ENGINE_FREETYPE=1");
		PrivateDefinitions.AddRange(new[] {
			"RMLUI_SVG_PLUGIN=1", "RMLUI_LOTTIE_PLUGIN=1",
			"LUNASVG_BUILD_STATIC=1", "PLUTOVG_BUILD_STATIC=1", "RLOTTIE_BUILD_STATIC=1",
			"LUNASVG_DISABLE_LOAD_SYSTEM_FONTS=1", "PLUTOVG_DISABLE_FONT_FACE_CACHE_LOAD=1",
			"RLOTTIE_NO_NEON_ASM=1"
		});
		PrivateDependencyModuleNames.Add("VaCuusVectorDependencies");

		// VaCuus patch #26 (VENDORED_TAG.txt): RmlUi's zones as Unreal Insights CPU scopes
		// (Include/RmlUi/Core/Profiling.h). Off by default: every zone is a scope on the layout and
		// style hot paths. Set true locally to profile. Private, so only this module's own sources
		// compile them; Core, already a dependency, carries CpuProfilerTrace.
		bool bRmlInsightsZones = false;
		if (bRmlInsightsZones)
		{
			PrivateDefinitions.Add("RMLUI_UE_INSIGHTS_PROFILING=1");
		}

		PrivateDependencyModuleNames.AddRange(new[] { "Core" });

		// FreeType2 plus the two libraries IT needs, named here rather than inherited.
		//
		// FreeType2.Build.cs:66-68 already asks for zlib and UElibPNG on its own behalf
		// ("FreeType needs these to deal with bitmap fonts") -- but that request is made
		// through AddEngineThirdPartyPrivateStaticDependencies, and that helper is a
		// NO-OP for an engine module in an Installed engine:
		// ModuleRules.cs:1601-1607 gates the whole body on
		// `if (!bUsePrecompiled || target.LinkType == TargetLinkType.Monolithic)`.
		// A Launcher/Installed engine sets bUsePrecompiled on every engine module, so in a
		// modular (editor) target FreeType2's own two lines vanish and libfreetype.a arrives
		// with its libpng references unresolved. On a SOURCE engine bUsePrecompiled is false,
		// the lines run, and this module inherits them -- which is why the Linux dev box never
		// saw it. First observed as ~23 `Undefined symbols for architecture arm64: _png_*,
		// referenced from _Load_SBit_Png in libfreetype.a[35](sfnt.c.o)` linking
		// libUnrealEditor-VaCuusRml.dylib against the 5.8.1 Launcher engine on macOS.
		//
		// The references are real and present in the shipped binaries on both platforms
		// (`nm -u` finds png_* in the Mac and the Linux libfreetype.a alike), even though the
		// shipped ftoption.h:276 leaves `FT_CONFIG_OPTION_USE_PNG` commented out -- the header
		// does not describe how Epic's prebuilt archives were configured, so the archive is the
		// authority. macOS's linker rejects an unresolved symbol in a dylib outright; ld.lld
		// does not, which is the second half of why this is a Mac-first failure.
		//
		// The calls below are OUR module's, where bUsePrecompiled is false, so they always run.
		// Share the engine's FreeType, ICU and HarfBuzz versions. Dedicated servers may
		// omit shaping. Some installed SDKs also omit the single-file MSDF generator.
		if (Target.bCompileFreeType && Target.bCompileICU)
		{
			AddEngineThirdPartyPrivateStaticDependencies(Target, "HarfBuzz", "ICU");
			PrivateDefinitions.Add("VACUUS_TEXT_SHAPING=WITH_HARFBUZZ");
			string MsdfRoot = Path.Combine(Target.UEThirdPartySourceDirectory, "msdfgen");
			if (File.Exists(Path.Combine(MsdfRoot, "msdfgen.cpp")) && File.Exists(Path.Combine(MsdfRoot, "msdfgen.h")))
			{
				PrivateDefinitions.Add("VACUUS_TEXT_MSDF=WITH_HARFBUZZ");
			}
		}
		AddEngineThirdPartyPrivateStaticDependencies(Target, "FreeType2");
		AddEngineThirdPartyPrivateStaticDependencies(Target, "zlib");
		AddEngineThirdPartyPrivateStaticDependencies(Target, "UElibPNG");

		foreach (string Dir in new[] { "Source/Core", "Source/Core/Elements", "Source/Core/Layout", "Source/Core/FontEngineDefault" })
		{
			string Abs = Path.Combine(RmlRoot, Dir);
			PrivateIncludePaths.Add(Abs);
		}
	}
}
