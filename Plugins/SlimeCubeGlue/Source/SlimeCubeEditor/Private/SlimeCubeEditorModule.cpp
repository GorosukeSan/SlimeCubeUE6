// The Slime Cube level editor panel (Window > Tools > Slime Cube Level Editor).
// The panel is Slate; every action calls slime_cube_tools.level_editor_panel in the editor's Python, which edits the
// map prefab through the editor's Scene Graph tools and hands a JSON result back (USlimeCubeEditorLibrary::SetPanelResult).
//
// How it is used: open a map, pick the height (layer), then
//   3D / Place:  pick a block in the palette, set its size and turn, click a cell of the layer in the view
//   3D / Select: click blocks in the view (shift adds), then move / turn / copy / delete them
//   2D:          paint the layer like pixel art (left paints, right erases)

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetThumbnail.h"
#include "Editor.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Dom/JsonObject.h"
#include "Framework/Docking/TabManager.h"
#include "IPythonScriptPlugin.h"
#include "Modules/ModuleManager.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "SlimeCubeEditorLibrary.h"
#include "SSlimeCubeMapViewport.h"
#include "SSlimeCubePixelGrid.h"
#include "SSlimeCubeDPad.h"
#include "SSlimeCubeVerseFlow.h"
#include "SSlimeCubeKindPreview.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/AppStyle.h"
#include "Widgets/Docking/SDockTab.h"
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
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"

#define LOCTEXT_NAMESPACE "SlimeCubeEditor"

namespace
{
	const FName TabName(TEXT("SlimeCubeLevelEditor"));
	const FName FlowTabName(TEXT("SlimeCubeVerseFlow"));
	const TCHAR* KindFolder = TEXT("/SlimeCube/LevelKinds");

	FString PyString(const FString& S)
	{
		FString E = S.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("'"), TEXT("\\'")).Replace(TEXT("\r"), TEXT("\\r")).Replace(TEXT("\n"), TEXT("\\n"));
		return TEXT("'") + E + TEXT("'");
	}

	/** Runs one panel action in Python and returns its JSON result (with an "error" field when it failed). */
	TSharedPtr<FJsonObject> CallPython(const FString& Op, const TSharedRef<FJsonObject>& Args, const TCHAR* Module = TEXT("level_editor_panel"))
	{
		FString ArgsJson;
		// one line: the JSON goes into a Python string literal
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&ArgsJson);
		FJsonSerializer::Serialize(Args, Writer);
		IPythonScriptPlugin* Py = IPythonScriptPlugin::Get();
		TSharedPtr<FJsonObject> Out = MakeShared<FJsonObject>();
		if (!Py || !Py->IsPythonAvailable())
		{
			Out->SetStringField(TEXT("error"), TEXT("Python is not available"));
			return Out;
		}
		FPythonCommandEx Cmd;
		Cmd.ExecutionMode = EPythonCommandExecutionMode::ExecuteFile;
		Cmd.Command = FString::Printf(TEXT("import slime_cube_tools.%s as _sc_panel\n_sc_panel.call(%s, %s)\n"),
		                              Module, *PyString(Op), *PyString(ArgsJson));
		Py->ExecPythonCommandEx(Cmd);
		const FString Result = USlimeCubeEditorLibrary::TakePanelResult();
		TSharedPtr<FJsonObject> Parsed;
		if (!Result.IsEmpty() && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Result), Parsed) && Parsed.IsValid())
		{
			return Parsed;
		}
		Out->SetStringField(TEXT("error"), Result.IsEmpty() ? FString(TEXT("no result (see the Output Log)")) : Result);
		return Out;
	}

	TSharedRef<SWidget> Heading(const FText& Text)
	{
		return SNew(STextBlock).Text(Text).Font(FAppStyle::GetFontStyle("DetailsView.CategoryFontStyle"));
	}
}

class SSlimeCubeLevelEditor : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SSlimeCubeLevelEditor) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&)
	{
		ThumbnailPool = MakeShared<FAssetThumbnailPool>(64);
		ChildSlot
		[
			SNew(SSplitter)
			+ SSplitter::Slot().Value(0.36f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot().Padding(8)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[BuildMapRow()]
					+ Section(LOCTEXT("ModeH", "Mode"), BuildMode())
					+ Section(LOCTEXT("LayerH", "Height (layer)"), BuildLayer(), [this] { return HasMap(); })
					+ Section(LOCTEXT("ToolH", "Tool"), BuildTool(), [this] { return HasMap() && Mode == 0; })
					+ Section(LOCTEXT("BlockH", "Block"), BuildPalette(), [this] { return HasMap() && (Mode == 1 || Tool == ESlimeCubeTool::Place); })
					+ Section(LOCTEXT("PlaceOnH", "Place on"), BuildPlaceMode(), [this] { return HasMap() && Mode == 0 && Tool == ESlimeCubeTool::Place; })
					+ Section(LOCTEXT("ShapeH", "Size and facing"), BuildShape(), [this] { return HasMap() && Mode == 0 && Tool == ESlimeCubeTool::Place; })
					+ Section(LOCTEXT("SelH", "Selected"), BuildSelection(), [this] { return HasMap() && Mode == 0 && Tool == ESlimeCubeTool::Select; })
					+ Section(LOCTEXT("PaintH", "Paint the layer"), BuildPaint(), [this] { return HasMap() && Mode == 1; })
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)
					[
						SNew(SBorder).Padding(6).BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
						[SNew(STextBlock).AutoWrapText(true).Text_Lambda([this] { return FText::FromString(Status); })]
					]
				]
			]
			+ SSplitter::Slot().Value(0.64f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(6, 4)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
					[
						SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(FSlateColor::UseSubduedForeground())
						.Text_Lambda([this] { return ViewHint(); })
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)
					[
						SNew(SCheckBox)
						.ToolTipText(LOCTEXT("AutoFocusTip", "When the selection changes, move the camera until the selected blocks fill the view"))
						.IsChecked_Lambda([this] { return bAutoFocus ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
						.OnCheckStateChanged_Lambda([this](ECheckBoxState S) { bAutoFocus = S == ECheckBoxState::Checked; })
						[SNew(STextBlock).Text(LOCTEXT("AutoFocus", "Focus on selection"))]
					]
				]
				+ SVerticalBox::Slot().FillHeight(1)[SAssignNew(View, SSlimeCubeMapViewport)]
			]
		];
		HookView();
		RefreshLists();
	}

	virtual bool SupportsKeyboardFocus() const override { return true; }

	/** Shortcuts, taken before the children (the view included) see the key; not while text is being typed. */
	virtual FReply OnPreviewKeyDown(const FGeometry& G, const FKeyEvent& E) override
	{
		if (TSharedPtr<SWidget> Focus = FSlateApplication::Get().GetKeyboardFocusedWidget())
		{
			const FName Type = Focus->GetType();
			if (Type == TEXT("SEditableText") || Type == TEXT("SMultiLineEditableText")) { return FReply::Unhandled(); }
		}
		if (!HasMap()) { return FReply::Unhandled(); }
		const FKey K = E.GetKey();
		const bool bCtrl = E.IsControlDown(), bShift = E.IsShiftDown(), bAlt = E.IsAltDown();
		const bool bSel = Mode == 0 && Tool == ESlimeCubeTool::Select && Selected.Num() > 0;
		auto Done = [] { return FReply::Handled(); };
		if (bCtrl && K == EKeys::S) { Run(TEXT("save"), Obj({})); return Done(); }
		if (bCtrl && K == EKeys::D) { if (bSel) { Run(TEXT("duplicate"), Obj({})); } return Done(); }
		if (bCtrl || E.IsCommandDown()) { return FReply::Unhandled(); }
		if (bAlt)
		{
			const TArray<FKey> Digits = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine};
			const int32 I = Digits.IndexOfByKey(K);
			if (I != INDEX_NONE && Kinds.IsValidIndex(I)) { SelectedKind = *Kinds[I]; if (Palette) { Palette->SetSelection(Kinds[I]); } return Done(); }
			return FReply::Unhandled();
		}
		if (K == EKeys::One) { Mode = 0; return Done(); }
		if (K == EKeys::Two) { Mode = 1; LoadLayer(); return Done(); }
		if (K == EKeys::P) { Mode = 0; Tool = ESlimeCubeTool::Place; return Done(); }
		if (K == EKeys::V) { Mode = 0; Tool = ESlimeCubeTool::Select; return Done(); }
		if (K == EKeys::G) { PlaceMode = PlaceMode == ESlimeCubePlaceMode::Layer ? ESlimeCubePlaceMode::Adjacent : ESlimeCubePlaceMode::Layer; return Done(); }
		if (K == EKeys::B) { BrushShape = BrushShape == ESlimeCubeBrushShape::Draw ? ESlimeCubeBrushShape::Box : ESlimeCubeBrushShape::Draw; return Done(); }
		if (K == EKeys::R)
		{
			if (bSel) { Run(TEXT("rotate"), Obj({})); }
			else { Rot = (Rot + (bShift ? 3 : 1)) % 4; }
			return Done();
		}
		if (K == EKeys::LeftBracket || K == EKeys::PageDown) { if (bSel) { Move(0, 0, -1); } else { SetLayer(LayerZ - 1); } return Done(); }
		if (K == EKeys::RightBracket || K == EKeys::PageUp) { if (bSel) { Move(0, 0, 1); } else { SetLayer(LayerZ + 1); } return Done(); }
		if (bSel && K == EKeys::Up) { Move(1, 0, 0); return Done(); }
		if (bSel && K == EKeys::Down) { Move(-1, 0, 0); return Done(); }
		if (bSel && K == EKeys::Left) { Move(0, -1, 0); return Done(); }
		if (bSel && K == EKeys::Right) { Move(0, 1, 0); return Done(); }
		if (bSel && (K == EKeys::Delete || K == EKeys::BackSpace)) { Run(TEXT("delete"), Obj({})); return Done(); }
		if (K == EKeys::Escape) { Selected.Reset(); return Done(); }
		if (K == EKeys::F5) { bRebuildView = true; Run(TEXT("lists"), Obj({})); return Done(); }
		if (K == EKeys::F)
		{
			if (TSharedPtr<FSlimeCubeMapViewportClient> C = View ? View->GetClient() : nullptr)
			{
				if (Selected.Num()) { C->FrameNames(Selected); } else { C->FrameBlocks(); }
			}
			return Done();
		}
		return FReply::Unhandled();
	}

	virtual void Tick(const FGeometry& G, const double Time, const float Delta) override
	{
		SCompoundWidget::Tick(G, Time, Delta);
		if (TSharedPtr<FSlimeCubeMapViewportClient> C = View ? View->GetClient() : nullptr)
		{
			C->Selection = Selected;
			C->LayerZ = LayerZ;
			C->bShowLayer = HasMap();
			C->Tool = Mode == 0 ? Tool : ESlimeCubeTool::Select;
			C->PlaceMode = PlaceMode;
			// the block preview follows kind, size and turn
			const FString Key = FString::Printf(TEXT("%s %d %d %d %d"), *SelectedKind, Size.X, Size.Y, Size.Z, Rot);
			if (Preview && Key != PreviewKey)
			{
				PreviewKey = Key;
				const FString Cls = FString::Printf(TEXT("%s/PF_Kind_%s.PF_Kind_%s_C"), KindFolder, *SelectedKind, *SelectedKind);
				Preview->Show(LoadObject<UClass>(nullptr, *Cls), Size, Rot, SSlimeCubePixelGrid::KindColor(SelectedKind));
			}
			C->BrushShape = BrushShape;
			C->MovePreview = Mode == 0 && Tool == ESlimeCubeTool::Select ? HoverMove : TOptional<FIntVector>();
			// a new selection: the layer follows it, and the camera too when asked
			if (!Selected.Difference(LastSelected).IsEmpty() || !LastSelected.Difference(Selected).IsEmpty())
			{
				LastSelected = Selected;
				int32 Lowest = TNumericLimits<int32>::Max();
				for (const FString& N : Selected) { if (const FSlimeCubeBlock* B = FindBlock(N)) { Lowest = FMath::Min(Lowest, B->Pos.Z); } }
				if (Lowest != TNumericLimits<int32>::Max()) { SetLayer(Lowest); }
				if (bAutoFocus && Selected.Num()) { C->FrameNames(Selected); }
			}
			// hovering a move button: the camera takes in where the blocks would go as well
			if (C->MovePreview != LastMovePreview)
			{
				LastMovePreview = C->MovePreview;
				if (bAutoFocus && Selected.Num() && LastMovePreview.IsSet()) { C->FrameNames(Selected, *LastMovePreview); }
			}
			C->BrushSize = Size;
			C->BrushRot = Rot;
			C->BrushColor = SSlimeCubePixelGrid::KindColor(SelectedKind);
		}
	}

private:
	// ---- state
	TArray<TSharedPtr<FString>> Maps, Kinds;
	FString SelectedMap, OpenMap, SelectedKind = TEXT("solid"), Status, ShownClass;
	int32 Mode = 0;                   // 0 = 3D, 1 = 2D
	ESlimeCubeTool Tool = ESlimeCubeTool::Place;
	ESlimeCubePlaceMode PlaceMode = ESlimeCubePlaceMode::Layer;
	ESlimeCubeBrushShape BrushShape = ESlimeCubeBrushShape::Draw;
	bool bReplace = false;
	bool bRebuildView = false;
	TOptional<FIntVector> LastMovePreview;   // placing over blocks: replace them, or skip the occupied places
	TOptional<FIntVector> HoverMove;
	TSet<FString> LastSelected;
	bool bAutoFocus = true;
	int32 LayerZ = 0;
	FIntVector Size = FIntVector(1, 1, 1);
	int32 Rot = 0;
	TSet<FString> Selected;
	TSharedPtr<SComboBox<TSharedPtr<FString>>> MapCombo;
	TSharedPtr<STileView<TSharedPtr<FString>>> Palette;
	TSharedPtr<SEditableTextBox> NewMapBox;
	TSharedPtr<SSlimeCubePixelGrid> Grid;
	TSharedPtr<SSlimeCubeMapViewport> View;
	TSharedPtr<FAssetThumbnailPool> ThumbnailPool;
	TSharedPtr<SSlimeCubeKindPreview> Preview;
	FString PreviewKey;

	bool HasMap() const { return !OpenMap.IsEmpty(); }

	// ---- layout helpers
	SVerticalBox::FSlot::FSlotArguments Section(const FText& Title, TSharedRef<SWidget> Body, TFunction<bool()> Visible = nullptr)
	{
		return MoveTemp(SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
		[
			SNew(SVerticalBox)
			.Visibility_Lambda([Visible] { return !Visible || Visible() ? EVisibility::Visible : EVisibility::Collapsed; })
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)[Heading(Title)]
			+ SVerticalBox::Slot().AutoHeight()[Body]
		]);
	}

	TSharedRef<SWidget> Button(const FText& Label, TFunction<void()> OnClick, const FText& Tip = FText())
	{
		return SNew(SButton).Text(Label).ToolTipText(Tip).HAlign(HAlign_Center)
			.OnClicked_Lambda([OnClick] { OnClick(); return FReply::Handled(); });
	}

	TSharedRef<SWidget> SpinRow(const FText& Label, int32& Value, int32 Min, int32 Max)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.4f).VAlign(VAlign_Center)[SNew(STextBlock).Text(Label)]
			+ SHorizontalBox::Slot().FillWidth(0.6f)
			[
				SNew(SSpinBox<int32>).MinValue(Min).MaxValue(Max).Delta(1)
				.Value_Lambda([&Value] { return Value; })
				.OnValueChanged_Lambda([&Value](int32 V) { Value = V; })
			];
	}

	// ---- sections
	TSharedRef<SWidget> BuildMapRow()
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1)
			[
				SAssignNew(MapCombo, SComboBox<TSharedPtr<FString>>)
				.OptionsSource(&Maps)
				.OnGenerateWidget_Lambda([](TSharedPtr<FString> S) { return SNew(STextBlock).Text(FText::FromString(*S)); })
				.OnSelectionChanged_Lambda([this](TSharedPtr<FString> S, ESelectInfo::Type) { if (S) { SelectedMap = *S; Open(); } })
				[SNew(STextBlock).Text_Lambda([this] { return OpenMap.IsEmpty() ? LOCTEXT("ChooseMap", "Choose a map...") : FText::FromString(OpenMap); })]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 0, 0)
			[
				SNew(SComboButton)
				.ToolTipText(LOCTEXT("NewTip", "Make a new, empty map"))
				.ButtonContent()[IconLabel("Icons.Plus", LOCTEXT("New", "New"))]
				.MenuContent()
				[
					SNew(SBox).Padding(8).MinDesiredWidth(220)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("NewId", "Map id (e.g. m14)"))]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)[SAssignNew(NewMapBox, SEditableTextBox)]
						+ SVerticalBox::Slot().AutoHeight()[Button(LOCTEXT("Create", "Create"), [this]
						{
							SelectedMap = NewMapBox->GetText().ToString();
							Run(TEXT("new"), Obj({{TEXT("map"), SelectedMap}}));
							RefreshLists();
							Open();
						})]
					]
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 0, 0)
			[
				SNew(SButton).ToolTipText(LOCTEXT("SaveTip", "Save the map prefab (Ctrl+S)"))
				.IsEnabled_Lambda([this] { return HasMap(); })
				.OnClicked_Lambda([this] { Run(TEXT("save"), Obj({})); return FReply::Handled(); })
				[IconLabel("Icons.Save", LOCTEXT("Save", "Save"))]
			];
	}

	TSharedRef<SWidget> BuildMode()
	{
		return SNew(SSegmentedControl<int32>)
			.Value_Lambda([this] { return Mode; })
			.OnValueChanged_Lambda([this](int32 V) { Mode = V; if (Mode == 1) { LoadLayer(); } })
			+ SSegmentedControl<int32>::Slot(0).Icon(FAppStyle::GetBrush("Icons.Level")).Text(LOCTEXT("Mode3D", "3D")).ToolTip(LOCTEXT("Mode3DTip", "Place and edit blocks in the view (1)"))
			+ SSegmentedControl<int32>::Slot(1).Icon(FAppStyle::GetBrush("Icons.Edit")).Text(LOCTEXT("Mode2D", "2D")).ToolTip(LOCTEXT("Mode2DTip", "Paint one layer like pixel art (2)"));
	}

	TSharedRef<SWidget> BuildLayer()
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[IconOnly("Icons.ChevronDown", [this] { SetLayer(LayerZ - 1); }, LOCTEXT("DownTip", "One layer down ([ or Page Down)"))]
			+ SHorizontalBox::Slot().FillWidth(1).Padding(4, 0)
			[
				SNew(SSpinBox<int32>).MinValue(-50).MaxValue(200).Delta(1)
				.Value_Lambda([this] { return LayerZ; })
				.OnValueChanged_Lambda([this](int32 V) { if (V != LayerZ) { SetLayer(V); } })
				.OnValueCommitted_Lambda([this](int32 V, ETextCommit::Type) { if (V != LayerZ) { SetLayer(V); } })
			]
			+ SHorizontalBox::Slot().AutoWidth()[IconOnly("Icons.ChevronUp", [this] { SetLayer(LayerZ + 1); }, LOCTEXT("UpTip", "One layer up (] or Page Up)"))];
	}

	TSharedRef<SWidget> BuildTool()
	{
		return SNew(SSegmentedControl<ESlimeCubeTool>)
			.Value_Lambda([this] { return Tool; })
			.OnValueChanged_Lambda([this](ESlimeCubeTool V) { Tool = V; })
			+ SSegmentedControl<ESlimeCubeTool>::Slot(ESlimeCubeTool::Place).Icon(FAppStyle::GetBrush("Icons.PlusCircle")).Text(LOCTEXT("Place", "Place")).ToolTip(LOCTEXT("PlaceTip", "Click a cell of the layer to place the block (P)"))
			+ SSegmentedControl<ESlimeCubeTool>::Slot(ESlimeCubeTool::Select).Icon(FAppStyle::GetBrush("Icons.SelectInViewport")).Text(LOCTEXT("Select", "Select")).ToolTip(LOCTEXT("SelectTip", "Click blocks to select them, shift adds (V)"));
	}

	TSharedRef<SWidget> BuildPalette()
	{
		return SNew(SBox).MaxDesiredHeight(260)
		[
			SAssignNew(Palette, STileView<TSharedPtr<FString>>)
			.ListItemsSource(&Kinds)
			.ItemWidth(84).ItemHeight(100)
			.SelectionMode(ESelectionMode::Single)
			.OnSelectionChanged_Lambda([this](TSharedPtr<FString> K, ESelectInfo::Type) { if (K) { SelectedKind = *K; } })
			.OnGenerateTile_Lambda([this](TSharedPtr<FString> K, const TSharedRef<STableViewBase>& Owner)
			{
				return SNew(STableRow<TSharedPtr<FString>>, Owner).Padding(3)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[KindThumbnail(*K)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
					[
						SNew(SBox).HeightOverride(4)[SNew(SBorder).BorderImage(FAppStyle::GetBrush("WhiteBrush")).BorderBackgroundColor(SSlimeCubePixelGrid::KindColor(*K))]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(STextBlock).Text(FText::FromString(*K))]
				];
			})
		];
	}

	TSharedRef<SWidget> KindThumbnail(const FString& Kind)
	{
		const FString Path = FString::Printf(TEXT("%s/PF_Kind_%s.PF_Kind_%s"), KindFolder, *Kind, *Kind);
		const FAssetData Data = FAssetRegistryModule::GetRegistry().GetAssetByObjectPath(FSoftObjectPath(Path));
		if (!Data.IsValid())
		{
			return SNew(SBox).WidthOverride(64).HeightOverride(64)[SNew(SBorder).BorderImage(FAppStyle::GetBrush("WhiteBrush")).BorderBackgroundColor(SSlimeCubePixelGrid::KindColor(Kind))];
		}
		TSharedRef<FAssetThumbnail> Thumb = MakeShared<FAssetThumbnail>(Data, 64, 64, ThumbnailPool);
		return SNew(SBox).WidthOverride(64).HeightOverride(64)[Thumb->MakeThumbnailWidget()];
	}

	TSharedRef<SWidget> BuildPlaceMode()
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[BuildPlaceOn()]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
			[
				SNew(SSegmentedControl<ESlimeCubeBrushShape>)
				.Value_Lambda([this] { return BrushShape; })
				.OnValueChanged_Lambda([this](ESlimeCubeBrushShape V) { BrushShape = V; })
				+ SSegmentedControl<ESlimeCubeBrushShape>::Slot(ESlimeCubeBrushShape::Draw).Icon(FAppStyle::GetBrush("Icons.Edit")).Text(LOCTEXT("Draw", "Draw"))
					.ToolTip(LOCTEXT("DrawTip", "Click to place one block, or press and drag to lay blocks along the way (B switches)"))
				+ SSegmentedControl<ESlimeCubeBrushShape>::Slot(ESlimeCubeBrushShape::Box).Icon(FAppStyle::GetBrush("Icons.box")).Text(LOCTEXT("Box", "Box"))
					.ToolTip(LOCTEXT("BoxTip", "Drag a rectangle on the layer: it becomes one block of that size (B switches)"))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
			[
				SNew(SSegmentedControl<bool>)
				.Value_Lambda([this] { return bReplace; })
				.OnValueChanged_Lambda([this](bool V) { bReplace = V; })
				+ SSegmentedControl<bool>::Slot(false).Icon(FAppStyle::GetBrush("Icons.Lock")).Text(LOCTEXT("Skip", "Keep existing"))
					.ToolTip(LOCTEXT("SkipTip", "Where a block is already in the way, nothing is placed"))
				+ SSegmentedControl<bool>::Slot(true).Icon(FAppStyle::GetBrush("Icons.Refresh")).Text(LOCTEXT("Replace", "Replace"))
					.ToolTip(LOCTEXT("ReplaceTip", "Blocks in the way are removed and the new one is placed"))
			];
	}

	TSharedRef<SWidget> BuildPlaceOn()
	{
		return SNew(SSegmentedControl<ESlimeCubePlaceMode>)
			.Value_Lambda([this] { return PlaceMode; })
			.OnValueChanged_Lambda([this](ESlimeCubePlaceMode V) { PlaceMode = V; })
			+ SSegmentedControl<ESlimeCubePlaceMode>::Slot(ESlimeCubePlaceMode::Layer).Icon(FAppStyle::GetBrush("Icons.Level")).Text(LOCTEXT("OnLayer", "Layer"))
				.ToolTip(LOCTEXT("OnLayerTip", "Place on the cell of the current layer under the mouse (G switches)"))
			+ SSegmentedControl<ESlimeCubePlaceMode>::Slot(ESlimeCubePlaceMode::Adjacent).Icon(FAppStyle::GetBrush("Icons.Snap")).Text(LOCTEXT("OnAdjacent", "Adjacent"))
				.ToolTip(LOCTEXT("OnAdjacentTip", "Snap against the face of the block under the mouse: on top, beside or below it. Over empty space, place on the current layer"));
	}

	TSharedRef<SWidget> IconButton(const ANSICHAR* Icon, const FText& Label, TFunction<void()> OnClick, const FText& Tip = FText())
	{
		return SNew(SButton).ToolTipText(Tip).HAlign(HAlign_Center)
			.OnClicked_Lambda([OnClick] { OnClick(); return FReply::Handled(); })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)[SNew(SImage).Image(FAppStyle::GetBrush(Icon))]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(STextBlock).Text(Label)]
			];
	}

	TSharedRef<SWidget> BuildShape()
	{
		// kind, size and turn seen together in one preview; the turn is set on the preview itself
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox).WidthOverride(170).HeightOverride(150)[SAssignNew(Preview, SSlimeCubeKindPreview)]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0).HAlign(HAlign_Center)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[IconOnly("Icons.Rotate90CounterClockwise", [this] { Rot = (Rot + 3) % 4; }, LOCTEXT("RotL", "Turn left (Shift+R)"))]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0)
					[
						SNew(SBox).MinDesiredWidth(40)
						[SNew(STextBlock).Justification(ETextJustify::Center).Text_Lambda([this] { return FText::FromString(FString::Printf(TEXT("%d°"), Rot * 90)); })]
					]
					+ SHorizontalBox::Slot().AutoWidth()[IconOnly("Icons.Rotate90Clockwise", [this] { Rot = (Rot + 1) % 4; }, LOCTEXT("RotR", "Turn right (R)"))]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1).Padding(10, 0, 0, 0).VAlign(VAlign_Top)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SpinRow(LOCTEXT("SizeX", "Length"), Size.X, 1, 64)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)[SpinRow(LOCTEXT("SizeY", "Width"), Size.Y, 1, 64)]
				+ SVerticalBox::Slot().AutoHeight()[SpinRow(LOCTEXT("SizeZ", "Height"), Size.Z, 1, 32)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
				[
					SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Text(LOCTEXT("ShapeHelp", "Length runs along the red arrow (the block's forward)."))
				]
			];
	}

	TSharedRef<SWidget> IconLabel(const ANSICHAR* Icon, const FText& Label)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)[SNew(SImage).Image(FAppStyle::GetBrush(Icon))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(STextBlock).Text(Label)];
	}

	TSharedRef<SWidget> IconOnly(const ANSICHAR* Icon, TFunction<void()> OnClick, const FText& Tip)
	{
		return SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ToolTipText(Tip).ContentPadding(4)
			.OnClicked_Lambda([OnClick] { OnClick(); return FReply::Handled(); })
			[SNew(SImage).Image(FAppStyle::GetBrush(Icon)).ColorAndOpacity(FSlateColor::UseForeground())];
	}
	TSharedRef<SWidget> BuildSelection()
	{
		auto HasSel = [this] { return Selected.Num() > 0 ? EVisibility::Visible : EVisibility::Collapsed; };
		auto NoSel = [this] { return Selected.Num() == 0 ? EVisibility::Visible : EVisibility::Collapsed; };
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Visibility_Lambda(NoSel).AutoWrapText(true).ColorAndOpacity(FSlateColor::UseSubduedForeground())
				.Text(LOCTEXT("NoSel", "Nothing selected. Click blocks in the view (shift-click adds or removes)."))
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SVerticalBox).Visibility_Lambda(HasSel)
				+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).AutoWrapText(true).Text_Lambda([this] { return SelectionText(); })]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
				[
					SNew(SSlimeCubeDPad).OnMove_Lambda([this](FIntVector D) { Move(D.X, D.Y, D.Z); })
					.OnHoverMove_Lambda([this](TOptional<FIntVector> D) { HoverMove = D; })
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[IconButton("Icons.Rotate90Clockwise", LOCTEXT("Rotate", "Turn"), [this] { Run(TEXT("rotate"), Obj({})); }, LOCTEXT("RotateTip", "Turn 90 degrees"))]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[IconButton("Icons.Duplicate", LOCTEXT("Dup", "Copy"), [this] { Run(TEXT("duplicate"), Obj({})); }, LOCTEXT("DupTip", "Copy in front of the original"))]
					+ SHorizontalBox::Slot().AutoWidth()[IconButton("Icons.Delete", LOCTEXT("Delete", "Delete"), [this] { Run(TEXT("delete"), Obj({})); })]
				]
			];
	}
	TSharedRef<SWidget> BuildPaint()
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(FSlateColor::UseSubduedForeground()).Text(LOCTEXT("PaintHelp",
					"Left drag paints the block chosen above, right drag erases, middle drag pans, wheel zooms. "
					"Each stroke is applied when you let go (painted cells become as few blocks as possible)."))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)
			[
				SNew(SBox).HeightOverride(380)
				[
					SAssignNew(Grid, SSlimeCubePixelGrid)
					.BrushKind_Lambda([this] { return SelectedKind; })
					.OnStroke_Lambda([this](const SSlimeCubePixelGrid::FCellKinds& Painted, const TSet<FIntPoint>& Erased) { Stroke(Painted, Erased); })
				]
			];
	}

	FText ViewHint() const
	{
		if (!HasMap()) { return LOCTEXT("HintNoMap", "Choose a map above."); }
		if (Mode == 1) { return FText::Format(LOCTEXT("Hint2D", "Layer {0} is outlined. Paint it in the panel on the left."), LayerZ); }
		if (Tool == ESlimeCubeTool::Place)
		{
			if (PlaceMode == ESlimeCubePlaceMode::Adjacent)
			{
				return FText::Format(LOCTEXT("HintAdj", "Point at a face of a block to place \"{0}\" against it (empty space: layer {1}). The outline shows where. Right drag looks around, WASD moves, F frames."),
				                     FText::FromString(SelectedKind), LayerZ);
			}
			return FText::Format(LOCTEXT("HintPlace", "Click a cell of layer {0} to place \"{1}\" (the outline shows where). Right drag looks around, WASD moves, F frames."),
			                     LayerZ, FText::FromString(SelectedKind));
		}
		return LOCTEXT("HintSelect", "Click a block to select it, shift-click to add or remove. Right drag looks around, WASD moves, F frames.");
	}

	FText SelectionText() const
	{
		if (Selected.Num() == 1)
		{
			if (const FSlimeCubeBlock* B = FindBlock(*Selected.CreateConstIterator()))
			{
				return FText::FromString(FString::Printf(TEXT("%s   cell (%d, %d, %d)   size %d x %d x %d   %d°"), *B->Kind,
					B->Pos.X, B->Pos.Y, B->Pos.Z, B->Size.X, B->Size.Y, B->Size.Z, B->Rot * 90));
			}
		}
		return FText::Format(LOCTEXT("NSel", "{0} blocks selected"), Selected.Num());
	}

	// ---- view
	void HookView()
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
	/** Right-click menu of a block: jump to the prefab of its kind. */
	void ShowBlockMenu(const FString& Name)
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

	const FSlimeCubeBlock* FindBlock(const FString& Name) const
	{
		TSharedPtr<FSlimeCubeMapViewportClient> C = View ? View->GetClient() : nullptr;
		return C ? C->Blocks.FindByPredicate([&](const FSlimeCubeBlock& B) { return B.Name == Name; }) : nullptr;
	}

	/** Takes the blocks, the map class and the selection from a panel result into the view. */
	void TakeView(const TSharedPtr<FJsonObject>& R)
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

	// ---- actions
	static TSharedRef<FJsonObject> Obj(std::initializer_list<TPair<FString, FString>> Fields)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		for (const auto& F : Fields) { O->SetStringField(F.Key, F.Value); }
		return O;
	}

	static void SetVec(const TSharedRef<FJsonObject>& O, const FString& Key, const FIntVector& V)
	{
		O->SetArrayField(Key, { MakeShared<FJsonValueNumber>(V.X), MakeShared<FJsonValueNumber>(V.Y), MakeShared<FJsonValueNumber>(V.Z) });
	}

	TSharedPtr<FJsonObject> Run(const FString& Op, const TSharedRef<FJsonObject>& Args)
	{
		TArray<TSharedPtr<FJsonValue>> N;
		for (const FString& S : Selected) { N.Add(MakeShared<FJsonValueString>(S)); }
		Args->SetArrayField(TEXT("names"), N);
		TSharedPtr<FJsonObject> R = CallPython(Op, Args);
		TakeView(R);
		FString Error, Message;
		if (R->TryGetStringField(TEXT("error"), Error)) { Status = TEXT("Error: ") + Error; }
		else if (R->TryGetStringField(TEXT("message"), Message)) { Status = Message; }
		return R;
	}

	void Open()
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

	void SetLayer(int32 Z)
	{
		LayerZ = Z;
		if (Mode == 1) { LoadLayer(); }
	}

	void Move(int32 X, int32 Y, int32 Z)
	{
		TSharedRef<FJsonObject> A = MakeShared<FJsonObject>();
		SetVec(A, TEXT("delta"), FIntVector(X, Y, Z));
		TSharedPtr<FJsonObject> R = Run(TEXT("move"), A);
		if (!R->HasField(TEXT("error")) && Z != 0) { SetLayer(LayerZ + Z); }
	}

	void LoadLayer()
	{
		if (!HasMap()) { return; }
		TSharedRef<FJsonObject> A = MakeShared<FJsonObject>();
		A->SetNumberField(TEXT("z"), LayerZ);
		ShowLayer(Run(TEXT("layer"), A));
	}

	void Stroke(const SSlimeCubePixelGrid::FCellKinds& Painted, const TSet<FIntPoint>& Erased)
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

	void ShowLayer(const TSharedPtr<FJsonObject>& R)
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

	void RefreshLists()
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
};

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
					return CallPython(Op, Args, TEXT("verse_flow_panel"));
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
