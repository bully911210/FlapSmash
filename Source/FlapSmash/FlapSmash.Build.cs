using UnrealBuildTool;

public class FlapSmash : ModuleRules
{
	public FlapSmash(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore" });
		PrivateDependencyModuleNames.AddRange(new string[] { "ApplicationCore", "Json", "JsonUtilities", "Slate", "SlateCore" });
	}
}
