using System.IO;
using UnrealBuildTool;

public class FlapSmashTarget : TargetRules
{
	public FlapSmashTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.Add("FlapSmash");
		if (Target.Platform == UnrealTargetPlatform.Android)
		{
			// Plugins the game never uses. Leaving them out makes the phone app 39 MB smaller.
			DisablePlugins.AddRange(File.ReadAllLines(Path.Combine(Target.ProjectFile!.Directory.FullName, "Config", "Android", "PluginsLeftOut.txt")));
		}
	}
}
