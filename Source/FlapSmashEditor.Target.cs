using UnrealBuildTool;

public class FlapSmashEditorTarget : TargetRules
{
	public FlapSmashEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.Add("FlapSmash");
	}
}
