// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.

using UnrealBuildTool;

public class VaCuusGAS : ModuleRules
{
	public VaCuusGAS(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new[] {
			"Core", "CoreUObject", "Engine", "VaCuus", "GameplayAbilities", "GameplayTags", "GameplayTasks"
		});

		// The editor automation fixture uses the public Slate document host.
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.Add("VaCuusRender");
		}
	}
}
