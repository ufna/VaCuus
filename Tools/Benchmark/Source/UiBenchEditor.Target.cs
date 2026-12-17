// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
using UnrealBuildTool;

public class UiBenchEditorTarget : TargetRules
{
    public UiBenchEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("UiBench");
    }
}
