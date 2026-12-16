// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
using UnrealBuildTool;

public class ReaderProbe : ModuleRules
{
    public ReaderProbe(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "Slate", "SlateCore", "ApplicationCore", "VaCuus", "VaCuusRender", "ScreenReader", "TextToSpeech" });
    }
}
