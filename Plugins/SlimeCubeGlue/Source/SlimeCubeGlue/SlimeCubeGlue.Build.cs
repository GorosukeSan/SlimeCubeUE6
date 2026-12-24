using UnrealBuildTool;

public class SlimeCubeGlue : ModuleRules
{
	public SlimeCubeGlue(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// InternalUser: a PublicUser package cannot declare <native> functions
		SetupVerse("/SlimeCubeUE6.com/SlimeCubeGlue", VerseScope.InternalUser);
		bRequiresImplementModule = true;

		PublicDependencyModuleNames.AddRange(new[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "UMG", "ModelViewViewModel", "FieldNotification", "DeveloperSettings", "DaySequence", "MovieScene"
		});
		PrivateDependencyModuleNames.AddRange(new[]
		{
			"Solaris", "Entity", "EntitySimulation", "Verse", "VerseNative", "VersePrint", "VerseColors", "VerseSpatialMath", "VerseAssets", "Json", "Slate", "SlateCore", "ApplicationCore", "VerseSimulation"
		});
	}
}