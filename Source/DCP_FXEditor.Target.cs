// Copyright DCP. All Rights Reserved.

using UnrealBuildTool;
using System.Collections.Generic;

public class DCP_FXEditorTarget : TargetRules
{
    public DCP_FXEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V4;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_3;
        ExtraModuleNames.Add("DCP_FX");
    }
}
