using UnrealBuildTool;

public class FlapSmash : ModuleRules
{
	public FlapSmash(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		bUseUnity = false; // Files keep their own small helpers, which may share a name.
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore" });
		PrivateDependencyModuleNames.AddRange(new string[] { "ApplicationCore", "Json", "JsonUtilities", "Slate", "SlateCore" });
	}
}
