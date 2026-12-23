#include "SlimeCubeEditorLibrary.h"
#include "IVerseWorkflowServerModule.h"

#include "EntityPrefabEditor.h"
#include "EntityPrefabToolkit.h"
#include "Entity.h"
#include "UObject/UObjectIterator.h"
#include "Framework/Docking/TabManager.h"

namespace
{
	FString PanelResult;

	FEntityPrefabToolkit* FindToolkit(UObject* Prefab)
	{
		if (!Prefab) { return nullptr; }
		for (TObjectIterator<UEntityPrefabEditor> It; It; ++It)
		{
			FEntityPrefabToolkit* T = It->GetEntityPrefabToolkit();
			const TArray<UObject*>* Edited = T ? T->GetObjectsCurrentlyBeingEdited() : nullptr;
			if (Edited && Edited->Contains(Prefab))
			{
				return T;
			}
		}
		return nullptr;
	}

	// Names in the prefab editor carry the same base as the prefab's own entities
	bool SameEntityName(const FString& A, const FString& B)
	{
		return A == B || A.StartsWith(B + TEXT("_")) || B.StartsWith(A + TEXT("_"));
	}
}

TArray<FString> USlimeCubeEditorLibrary::GetSelectedPrefabEntityNames(UObject* Prefab)
{
	TArray<FString> Out;
	if (FEntityPrefabToolkit* T = FindToolkit(Prefab))
	{
		for (const TWeakObjectPtr<verse::entity>& E : T->QuerySelectedEntities())
		{
			if (const verse::entity* Ent = E.Get())
			{
				Out.Add(Ent->GetName());
			}
		}
	}
	return Out;
}

int32 USlimeCubeEditorLibrary::SelectPrefabEntities(UObject* Prefab, const TArray<FString>& Names)
{
	FEntityPrefabToolkit* T = FindToolkit(Prefab);
	UWorld* W = T ? T->GetWorld() : nullptr;
	if (!W) { return 0; }
	int32 Count = 0;
	bool bFirst = true;
	for (TObjectIterator<verse::entity> It; It; ++It)
	{
		const verse::entity* E = *It;
		// the prefab editor edits the prefab's own (archetype) entities, which live in its preview world
		if (E->GetWorld() != W || E->HasAnyFlags(RF_ClassDefaultObject)) { continue; }
		// only the current prefab's entities (older compiles of the prefab leave transient copies behind)
		if (!E->GetPathName().StartsWith(Prefab->GetOutermost()->GetName())) { continue; }
		const FString Name = E->GetName();
		if (!Names.ContainsByPredicate([&](const FString& N) { return SameEntityName(Name, N); })) { continue; }
		T->SelectEntity(E, bFirst ? FEntityPrefabToolkit::ESelectionType::Replace : FEntityPrefabToolkit::ESelectionType::Append);
		bFirst = false;
		++Count;
	}
	return Count;
}

TArray<FString> USlimeCubeEditorLibrary::DescribePrefabEditorEntities(UObject* Prefab)
{
	TArray<FString> Out;
	FEntityPrefabToolkit* T = FindToolkit(Prefab);
	UWorld* W = T ? T->GetWorld() : nullptr;
	Out.Add(FString::Printf(TEXT("toolkit=%d world=%s"), T != nullptr, W ? *W->GetPathName() : TEXT("none")));
	for (TObjectIterator<verse::entity> It; It; ++It)
	{
		const verse::entity* E = *It;
		if (E->HasAnyFlags(RF_ClassDefaultObject)) { continue; }
		const FString Path = E->GetPathName();
		if (!Path.Contains(Prefab->GetName())) { continue; }
		const UWorld* EW = E->GetWorld();
		Out.Add(FString::Printf(TEXT("%s | world=%s | flags=%x"), *Path, EW ? *EW->GetName() : TEXT("none"), uint32(E->GetFlags())));
	}
	return Out;
}

void USlimeCubeEditorLibrary::OpenLevelEditorPanel()
{
	FGlobalTabmanager::Get()->TryInvokeTab(FTabId(TEXT("SlimeCubeLevelEditor")));
}

void USlimeCubeEditorLibrary::OpenVerseFlowPanel()
{
	FGlobalTabmanager::Get()->TryInvokeTab(FTabId(TEXT("SlimeCubeVerseFlow")));
}

void USlimeCubeEditorLibrary::RefreshPrefabEditor(UObject* Prefab)
{
	if (FEntityPrefabToolkit* T = FindToolkit(Prefab))
	{
		T->OnComponentsEdited();
	}
}

void USlimeCubeEditorLibrary::SetPanelResult(const FString& Json)
{
	PanelResult = Json;
}

FString USlimeCubeEditorLibrary::TakePanelResult()
{
	FString Out = MoveTemp(PanelResult);
	PanelResult.Reset();
	return Out;
}

bool USlimeCubeEditorLibrary::StartVerseBuild()
{
	if (!IVerseWorkflowServerModule::IsLoaded()) { return false; }
	IVerseWorkflowServerModule& Server = IVerseWorkflowServerModule::Get();
	if (Server.CanBuildScripts().IsBound() && !Server.CanBuildScripts().Execute()) { return false; }
	return Server.OnBuildScripts().IsBound() && Server.OnBuildScripts().Execute();
}
