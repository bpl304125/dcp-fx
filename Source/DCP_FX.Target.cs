// Copyright DCP. All Rights Reserved.

using UnrealBuildTool;
using System.Collections.Generic;

public class DCP_FXTarget : TargetRules
{
    public DCP_FXTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.V4;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_3;
        ExtraModuleNames.Add("DCP_FX");
    }
}
