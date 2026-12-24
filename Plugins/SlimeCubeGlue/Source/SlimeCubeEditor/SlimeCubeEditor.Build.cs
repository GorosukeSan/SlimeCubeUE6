using UnrealBuildTool;

public class SlimeCubeEditor : ModuleRules
{
	public SlimeCubeEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new[]
		{
			"Slate", "SlateCore", "InputCore", "UnrealEd", "ToolMenus", "WorkspaceMenuStructure", "PythonScriptPlugin",
			"AssetRegistry", "Json", "Entity", "EntityLevel", "EntityPrefabEditor", "TypedElementFramework", "AdvancedPreviewScene", "RenderCore", "RenderAssets", "RenderCooker", "RenderScene", "EditorViewport", "VerseWorkflowServer"
		});
	}
}
