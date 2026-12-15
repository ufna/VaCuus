// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
using UnrealBuildTool;

public class UiBench : ModuleRules
{
    public UiBench(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "Slate", "SlateCore", "UMG" });
    }
}
