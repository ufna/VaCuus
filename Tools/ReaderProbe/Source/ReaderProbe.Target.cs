// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
using UnrealBuildTool;

public class ReaderProbeTarget : TargetRules
{
    public ReaderProbeTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("ReaderProbe");
    }
}
