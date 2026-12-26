// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

using UnrealBuildTool;

public class VaCuusEditor : ModuleRules
{
	public VaCuusEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"VaCuus"
		});

		PrivateDependencyModuleNames.AddRange(new string[] {
			// UEdGraphSchema_K2::PC_Struct, the pin-category constant the recompile-refusal
			// test's AddVariable needs (VaCuusModelRecompileTest.cpp). The alternative -- a
			// literal FName("struct") -- would hardcode a schema constant as a magic string.
			"BlueprintGraph",

			"CoreUObject",

			// The DevUI file watcher (controller decision D20). Unconditional, which is
			// what an "Editor" module may do -- UnrealEd itself depends on it directly.
			// A Runtime module would need the bBuildEditor guard AND would never receive
			// an event: nothing in a packaged game or a -game process pumps the watcher
			// (in the editor that is UEditorEngine::Tick, EditorEngine.cpp:1948).
			"DirectoryWatcher",

			"Engine",

			// IPluginManager, to locate this plugin's own directory when checking whether a
			// SECOND checkout of it exists (see WarnAboutSecondWorkingTree). UnrealEd below
			// happens to re-export it, but the dependency is ours, so it is declared rather
			// than inherited -- the same rule Source/VaCuus/VaCuus.Build.cs states for
			// ApplicationCore and InputCore.
			"Projects",

			"Slate",
			"SlateCore",
			"Json",
			"KismetCompiler", // K2Node_MakeArray.h uses the compiler types in K2Node_MakeContainer.h.
			"UMG",
			"UMGEditor",
			"UnrealEd"
		});
	}
}
