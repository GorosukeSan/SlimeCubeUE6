using UnrealBuildTool;

public class SlimeCubeUE6 : ModuleRules
{
	public SlimeCubeUE6(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
	}
}