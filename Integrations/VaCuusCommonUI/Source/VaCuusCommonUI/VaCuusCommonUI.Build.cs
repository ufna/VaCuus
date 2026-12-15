// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.

using UnrealBuildTool;

public class VaCuusCommonUI : ModuleRules
{
	public VaCuusCommonUI(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new[] {
			"Core", "CoreUObject", "Engine", "InputCore", "SlateCore", "UMG",
			"CommonUI", "CommonInput", "VaCuus", "VaCuusRender"
		});
		PrivateDependencyModuleNames.Add("Slate");
	}
}
