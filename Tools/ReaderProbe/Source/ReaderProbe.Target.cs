// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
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
