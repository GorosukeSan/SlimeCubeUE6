// The level editor panel: what the view and the buttons do
#include "SSlimeCubeLevelEditor.h"

#include "SlimeCubePanelPython.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetThumbnail.h"
#include "Editor.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Dom/JsonObject.h"
#include "SSlimeCubeMapViewport.h"
#include "SSlimeCubePixelGrid.h"
#include "SSlimeCubeDPad.h"
#include "SSlimeCubeKindPreview.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSegmentedControl.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/STileView.h"

#define LOCTEXT_NAMESPACE "SlimeCubeEditor"

namespace
{
	const TCHAR* KindFolder = TEXT("/SlimeCube/LevelKinds");
}

void SSlimeCubeLevelEditor::HookView()
{
	TSharedPtr<FSlimeCubeMapViewportClient> C = View ? View->GetClient() : nullptr;
	if (!C) { return; }
	C->OnPickBlock = [this](const FString& Name, bool bAdd)
	{
		if (Name.IsEmpty()) { if (!bAdd) { Selected.Reset(); } return; }
		if (bAdd) { if (Selected.Contains(Name)) { Selected.Remove(Name); } else { Selected.Add(Name); } }
		else { Selected = { Name }; }
	};
	C->OnBlockMenu = [this](const FString& Name) { ShowBlockMenu(Name); };
	C->OnPlace = [this](const TArray<TPair<FIntVector, FIntVector>>& Items)
	{
		TSharedRef<FJsonObject> A = MakeShared<FJsonObject>();
		A->SetStringField(TEXT("kind"), SelectedKind);
		A->SetNumberField(TEXT("rot"), Rot);
		TArray<TSharedPtr<FJsonValue>> L;
		for (const TPair<FIntVector, FIntVector>& It : Items)
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			SetVec(O, TEXT("cell"), It.Key);
			SetVec(O, TEXT("size"), It.Value);
			L.Add(MakeShared<FJsonValueObject>(O));
		}
		A->SetArrayField(TEXT("items"), L);
		A->SetStringField(TEXT("overlap"), bReplace ? TEXT("replace") : TEXT("skip"));
		TSharedPtr<FJsonObject> R = Run(TEXT("place_many"), A);
		// stacking against faces moves the working layer to where the block went
		if (!R->HasField(TEXT("error")) && PlaceMode == ESlimeCubePlaceMode::Adjacent && Items.Num()) { SetLayer(Items[0].Key.Z); }
	};
}

void SSlimeCubeLevelEditor::ShowBlockMenu(const FString& Name)
{
	const FSlimeCubeBlock* B = FindBlock(Name);
	if (!B) { return; }
	const FString Path = FString::Printf(TEXT("%s/PF_Kind_%s.PF_Kind_%s"), KindFolder, *B->Kind, *B->Kind);
	FMenuBuilder Menu(true, nullptr);
	Menu.BeginSection(NAME_None, FText::Format(LOCTEXT("BlockMenu", "{0} block"), FText::FromString(B->Kind)));
	Menu.AddMenuEntry(LOCTEXT("OpenPrefab", "Go to prefab"),
		LOCTEXT("OpenPrefabTip", "Open the prefab of this kind (changes there reach every block of the kind)"),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Edit"),
		FUIAction(FExecuteAction::CreateLambda([Path]
		{
			if (UObject* Asset = LoadObject<UObject>(nullptr, *Path))
			{
				GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(Asset);
			}
		})));
	Menu.AddMenuEntry(LOCTEXT("BrowsePrefab", "Show in Content Browser"),
		LOCTEXT("BrowsePrefabTip", "Select the prefab of this kind in the Content Browser"),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Search"),
		FUIAction(FExecuteAction::CreateLambda([Path]
		{
			if (UObject* Asset = LoadObject<UObject>(nullptr, *Path))
			{
				TArray<UObject*> Objects{ Asset };
				GEditor->SyncBrowserToObjects(Objects);
			}
		})));
	Menu.AddMenuEntry(LOCTEXT("SelectIt", "Select"), FText(), FSlateIcon(),
		FUIAction(FExecuteAction::CreateLambda([this, Name] { Tool = ESlimeCubeTool::Select; Selected = { Name }; })));
	Menu.EndSection();
	FSlateApplication::Get().PushMenu(AsShared(), FWidgetPath(), Menu.MakeWidget(),
		FSlateApplication::Get().GetCursorPos(), FPopupTransitionEffect(FPopupTransitionEffect::ContextMenu));
}

const FSlimeCubeBlock* SSlimeCubeLevelEditor::FindBlock(const FString& Name) const
{
	TSharedPtr<FSlimeCubeMapViewportClient> C = View ? View->GetClient() : nullptr;
	return C ? C->Blocks.FindByPredicate([&](const FSlimeCubeBlock& B) { return B.Name == Name; }) : nullptr;
}

void SSlimeCubeLevelEditor::TakeView(const TSharedPtr<FJsonObject>& R)
{
	TSharedPtr<FSlimeCubeMapViewportClient> C = View ? View->GetClient() : nullptr;
	if (!C) { return; }
	const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
	if (R->TryGetArrayField(TEXT("blocks"), A))
	{
		C->Blocks.Reset();
		for (const auto& V : *A)
		{
			const TSharedPtr<FJsonObject>& O = V->AsObject();
			FSlimeCubeBlock B;
			B.Name = O->GetStringField(TEXT("name"));
			B.Kind = O->GetStringField(TEXT("kind"));
			const TArray<TSharedPtr<FJsonValue>>& P = O->GetArrayField(TEXT("pos"));
			const TArray<TSharedPtr<FJsonValue>>& S = O->GetArrayField(TEXT("size"));
			B.Pos = FIntVector(P[0]->AsNumber(), P[1]->AsNumber(), P[2]->AsNumber());
			B.Size = FIntVector(S[0]->AsNumber(), S[1]->AsNumber(), S[2]->AsNumber());
			B.Rot = int32(O->GetNumberField(TEXT("rot")));
			C->Blocks.Add(B);
		}
		for (auto It = Selected.CreateIterator(); It; ++It) { if (!FindBlock(*It)) { It.RemoveCurrent(); } }
	}
	if (R->TryGetArrayField(TEXT("select"), A) && Tool == ESlimeCubeTool::Select)
	{
		Selected.Reset();
		for (const auto& V : *A) { Selected.Add(V->AsString()); }
	}
	FString Class;
	if (R->TryGetStringField(TEXT("map_class"), Class))
	{
		// the shown instance follows the prefab by itself (apply_prefab_edits updates placed instances); it is only
		// made again for another map, or on F5
		if (Class != ShownClass || bRebuildView)
		{
			const bool bNewMap = Class != ShownClass;
			ShownClass = Class;
			bRebuildView = false;
			View->ShowMap(LoadObject<UClass>(nullptr, *Class));
			if (bNewMap) { C->FrameBlocks(); }
		}
	}
}

TSharedRef<FJsonObject> SSlimeCubeLevelEditor::Obj(std::initializer_list<TPair<FString, FString>> Fields)
{
	TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	for (const auto& F : Fields) { O->SetStringField(F.Key, F.Value); }
	return O;
}

void SSlimeCubeLevelEditor::SetVec(const TSharedRef<FJsonObject>& O, const FString& Key, const FIntVector& V)
{
	O->SetArrayField(Key, { MakeShared<FJsonValueNumber>(V.X), MakeShared<FJsonValueNumber>(V.Y), MakeShared<FJsonValueNumber>(V.Z) });
}

TSharedPtr<FJsonObject> SSlimeCubeLevelEditor::Run(const FString& Op, const TSharedRef<FJsonObject>& Args)
{
	TArray<TSharedPtr<FJsonValue>> N;
	for (const FString& S : Selected) { N.Add(MakeShared<FJsonValueString>(S)); }
	Args->SetArrayField(TEXT("names"), N);
	TSharedPtr<FJsonObject> R = SlimeCubePanel::CallPython(Op, Args);
	TakeView(R);
	FString Error, Message;
	if (R->TryGetStringField(TEXT("error"), Error)) { Status = TEXT("Error: ") + Error; }
	else if (R->TryGetStringField(TEXT("message"), Message)) { Status = Message; }
	return R;
}

void SSlimeCubeLevelEditor::Open()
{
	if (SelectedMap.IsEmpty()) { return; }
	TSharedPtr<FJsonObject> R = Run(TEXT("open"), Obj({{TEXT("map"), SelectedMap}}));
	if (!R->HasField(TEXT("error")))
	{
		OpenMap = SelectedMap;
		Selected.Reset();
		if (Mode == 1) { LoadLayer(); }
	}
}

void SSlimeCubeLevelEditor::SetLayer(int32 Z)
{
	LayerZ = Z;
	if (Mode == 1) { LoadLayer(); }
}

void SSlimeCubeLevelEditor::Move(int32 X, int32 Y, int32 Z)
{
	TSharedRef<FJsonObject> A = MakeShared<FJsonObject>();
	SetVec(A, TEXT("delta"), FIntVector(X, Y, Z));
	TSharedPtr<FJsonObject> R = Run(TEXT("move"), A);
	if (!R->HasField(TEXT("error")) && Z != 0) { SetLayer(LayerZ + Z); }
}

void SSlimeCubeLevelEditor::LoadLayer()
{
	if (!HasMap()) { return; }
	TSharedRef<FJsonObject> A = MakeShared<FJsonObject>();
	A->SetNumberField(TEXT("z"), LayerZ);
	ShowLayer(Run(TEXT("layer"), A));
}

void SSlimeCubeLevelEditor::Stroke(const SSlimeCubePixelGrid::FCellKinds& Painted, const TSet<FIntPoint>& Erased)
{
	TSharedRef<FJsonObject> A = MakeShared<FJsonObject>();
	A->SetNumberField(TEXT("z"), LayerZ);
	TArray<TSharedPtr<FJsonValue>> P, E;
	for (const auto& Pair : Painted)
	{
		P.Add(MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{
			MakeShared<FJsonValueNumber>(Pair.Key.X), MakeShared<FJsonValueNumber>(Pair.Key.Y), MakeShared<FJsonValueString>(Pair.Value)}));
	}
	for (const FIntPoint& C : Erased)
	{
		E.Add(MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{MakeShared<FJsonValueNumber>(C.X), MakeShared<FJsonValueNumber>(C.Y)}));
	}
	A->SetArrayField(TEXT("paint"), P);
	A->SetArrayField(TEXT("erase"), E);
	ShowLayer(Run(TEXT("paint"), A));
}

void SSlimeCubeLevelEditor::ShowLayer(const TSharedPtr<FJsonObject>& R)
{
	const TArray<TSharedPtr<FJsonValue>>* Cells = nullptr;
	if (!Grid || !R->TryGetArrayField(TEXT("cells"), Cells)) { return; }
	TMap<FIntPoint, FString> Map;
	for (const auto& V : *Cells)
	{
		const TArray<TSharedPtr<FJsonValue>>& C = V->AsArray();
		if (C.Num() >= 3) { Map.Add(FIntPoint(int32(C[0]->AsNumber()), int32(C[1]->AsNumber())), C[2]->AsString()); }
	}
	Grid->SetCells(Map);
}

void SSlimeCubeLevelEditor::RefreshLists()
{
	TSharedPtr<FJsonObject> R = Run(TEXT("lists"), Obj({}));
	Maps.Reset();
	Kinds.Reset();
	const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
	if (R->TryGetArrayField(TEXT("maps"), A)) { for (const auto& V : *A) { Maps.Add(MakeShared<FString>(V->AsString())); } }
	if (R->TryGetArrayField(TEXT("kinds"), A)) { for (const auto& V : *A) { Kinds.Add(MakeShared<FString>(V->AsString())); } }
	if (MapCombo) { MapCombo->RefreshOptions(); }
	if (Palette)
	{
		Palette->RequestListRefresh();
		for (const TSharedPtr<FString>& K : Kinds) { if (*K == SelectedKind) { Palette->SetSelection(K); } }
	}
}

#undef LOCTEXT_NAMESPACE
