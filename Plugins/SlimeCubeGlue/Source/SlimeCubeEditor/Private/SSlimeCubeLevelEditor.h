// The Slime Cube level editor panel (Window > Tools > Slime Cube Level Editor).
// The panel is Slate; every action calls slime_cube_tools.level_editor_panel in the editor's Python, which edits the
// map prefab through the editor's Scene Graph tools and hands a JSON result back (USlimeCubeEditorLibrary::SetPanelResult).
//
// How it is used: open a map, pick the height (layer), then
//   3D / Place:  pick a block in the palette, set its size and turn, click a cell of the layer in the view
//   3D / Select: click blocks in the view (shift adds), then move / turn / copy / delete them
//   2D:          paint the layer like pixel art (left paints, right erases)

#pragma once

#include "CoreMinimal.h"
#include "SSlimeCubeMapViewport.h"
#include "SSlimeCubePixelGrid.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"

class FAssetThumbnailPool;
class FJsonObject;
class SEditableTextBox;
class SSlimeCubeKindPreview;
template <typename ItemType> class SComboBox;
template <typename ItemType> class STileView;

class SSlimeCubeLevelEditor : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SSlimeCubeLevelEditor) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&);

	virtual bool SupportsKeyboardFocus() const override { return true; }

	/** Shortcuts, taken before the children (the view included) see the key; not while text is being typed. */
	virtual FReply OnPreviewKeyDown(const FGeometry& G, const FKeyEvent& E) override;

	virtual void Tick(const FGeometry& G, const double Time, const float Delta) override;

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
	SVerticalBox::FSlot::FSlotArguments Section(const FText& Title, TSharedRef<SWidget> Body, TFunction<bool()> Visible = nullptr);
	TSharedRef<SWidget> Button(const FText& Label, TFunction<void()> OnClick, const FText& Tip = FText());
	TSharedRef<SWidget> SpinRow(const FText& Label, int32& Value, int32 Min, int32 Max);

	// ---- sections
	TSharedRef<SWidget> BuildMapRow();
	TSharedRef<SWidget> BuildMode();
	TSharedRef<SWidget> BuildLayer();
	TSharedRef<SWidget> BuildTool();
	TSharedRef<SWidget> BuildPalette();
	TSharedRef<SWidget> KindThumbnail(const FString& Kind);
	TSharedRef<SWidget> BuildPlaceMode();
	TSharedRef<SWidget> BuildPlaceOn();
	TSharedRef<SWidget> IconButton(const ANSICHAR* Icon, const FText& Label, TFunction<void()> OnClick, const FText& Tip = FText());
	TSharedRef<SWidget> BuildShape();
	TSharedRef<SWidget> IconLabel(const ANSICHAR* Icon, const FText& Label);
	TSharedRef<SWidget> IconOnly(const ANSICHAR* Icon, TFunction<void()> OnClick, const FText& Tip);
	TSharedRef<SWidget> BuildSelection();
	TSharedRef<SWidget> BuildPaint();
	FText ViewHint() const;
	FText SelectionText() const;

	// ---- view
	void HookView();
	/** Right-click menu of a block: jump to the prefab of its kind. */
	void ShowBlockMenu(const FString& Name);

	const FSlimeCubeBlock* FindBlock(const FString& Name) const;

	/** Takes the blocks, the map class and the selection from a panel result into the view. */
	void TakeView(const TSharedPtr<FJsonObject>& R);

	// ---- actions
	static TSharedRef<FJsonObject> Obj(std::initializer_list<TPair<FString, FString>> Fields);
	static void SetVec(const TSharedRef<FJsonObject>& O, const FString& Key, const FIntVector& V);
	TSharedPtr<FJsonObject> Run(const FString& Op, const TSharedRef<FJsonObject>& Args);
	void Open();
	void SetLayer(int32 Z);
	void Move(int32 X, int32 Y, int32 Z);
	void LoadLayer();
	void Stroke(const SSlimeCubePixelGrid::FCellKinds& Painted, const TSet<FIntPoint>& Erased);
	void ShowLayer(const TSharedPtr<FJsonObject>& R);
	void RefreshLists();
};
