using UnrealBuildTool;

public class SlimeCubeUE6Target : TargetRules
{
	public SlimeCubeUE6Target(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("SlimeCubeUE6");
	}
}