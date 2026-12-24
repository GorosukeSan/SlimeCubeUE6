// The editor tabs of Slime Cube (Window > Tools): the level editor and the Verse flow view.
#include "Dom/JsonObject.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "Modules/ModuleManager.h"
#include "SSlimeCubeLevelEditor.h"
#include "SSlimeCubeVerseFlow.h"
#include "SlimeCubePanelPython.h"
#include "Widgets/Docking/SDockTab.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"

#define LOCTEXT_NAMESPACE "SlimeCubeEditor"

namespace
{
	const FName TabName(TEXT("SlimeCubeLevelEditor"));
	const FName FlowTabName(TEXT("SlimeCubeVerseFlow"));
}

class FSlimeCubeEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(TabName, FOnSpawnTab::CreateLambda([](const FSpawnTabArgs&)
		{
			return SNew(SDockTab).TabRole(ETabRole::NomadTab)[SNew(SSlimeCubeLevelEditor)];
		}))
		.SetDisplayName(LOCTEXT("TabTitle", "Slime Cube Level Editor"))
		.SetTooltipText(LOCTEXT("TabTip", "Edit the Slime Cube maps: place blocks on a layer in 3D, or paint a layer in 2D."))
		.SetGroup(WorkspaceMenu::GetMenuStructure().GetToolsCategory());

		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(FlowTabName, FOnSpawnTab::CreateLambda([](const FSpawnTabArgs&)
		{
			return SNew(SDockTab).TabRole(ETabRole::NomadTab)
			[
				SNew(SSlimeCubeVerseFlow).Call_Lambda([](const FString& Op, const TSharedRef<FJsonObject>& Args)
				{
					return SlimeCubePanel::CallPython(Op, Args, TEXT("verse_flow_panel"));
				})
			];
		}))
		.SetDisplayName(LOCTEXT("FlowTitle", "Slime Cube Verse Flow"))
		.SetTooltipText(LOCTEXT("FlowTip", "Read-only view of a component function's flow: branches, loops, concurrency, waits and calls."))
		.SetGroup(WorkspaceMenu::GetMenuStructure().GetToolsCategory());
	}

	virtual void ShutdownModule() override
	{
		if (FSlateApplication::IsInitialized())
		{
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(TabName);
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(FlowTabName);
		}
	}
};

IMPLEMENT_MODULE(FSlimeCubeEditorModule, SlimeCubeEditor)

#undef LOCTEXT_NAMESPACE
