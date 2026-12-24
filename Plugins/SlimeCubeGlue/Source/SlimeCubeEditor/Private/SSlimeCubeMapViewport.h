#pragma once

// The level editor's own 3D view: a preview world holding one instance of the open map's prefab.
// Picking does not rely on the renderer: blocks are boxes in cells (known from the map), so the mouse is a ray
// against those boxes and against the plane of the current layer.
//   Place tool, Draw:  press and drag to lay blocks along the way (each one where the outline shows); all of them are
//                      placed together when the button is released.
//   Place tool, Box:   press, drag a rectangle on the layer and release: one block of that size.
//   Select tool:       the hovered block is outlined; a click selects it (shift adds / removes). While a move button
//                      is hovered, arrows show where the selected blocks would go.

#include "AdvancedPreviewScene.h"
#include "EditorViewportClient.h"
#include "Entity.h"
#include "LevelEntity.h"
#include "SceneGraphUtil.h"
#include "SceneManagement.h"
#include "SceneView.h"
#include "SEditorViewport.h"
#include "ShowFlags/EditorShowFlags.h"
#include "UnrealClient.h"
#include "Framework/Application/SlateApplication.h"

struct FSlimeCubeBlock
{
	FString Name;
	FString Kind;
	FIntVector Pos = FIntVector::ZeroValue;
	FIntVector Size = FIntVector(1, 1, 1);
	int32 Rot = 0;

	static constexpr double Cell = 100.0;

	static FIntVector Footprint(const FIntVector& Size, int32 Rot)
	{
		return Rot % 2 ? FIntVector(Size.Y, Size.X, Size.Z) : Size;
	}

	static FBox CellBox(const FIntVector& Pos, const FIntVector& Size, int32 Rot)
	{
		const FIntVector F = Footprint(Size, Rot);
		const FVector Min(Pos.X * Cell, Pos.Y * Cell, Pos.Z * Cell);
		return FBox(Min, Min + FVector(F.X * Cell, F.Y * Cell, F.Z * Cell));
	}

	FBox Bounds() const { return CellBox(Pos, Size, Rot); }
};

enum class ESlimeCubeTool : uint8 { Place, Select };

/** Where the Place tool puts a block: on the current layer, or against the face of the block under the mouse. */
enum class ESlimeCubePlaceMode : uint8 { Layer, Adjacent };

/** How the Place tool draws: blocks along the drag, or one block over a dragged rectangle. */
enum class ESlimeCubeBrushShape : uint8 { Draw, Box };

class FSlimeCubeMapViewportClient : public FEditorViewportClient
{
public:
	TArray<FSlimeCubeBlock> Blocks;
	TSet<FString> Selection;
	int32 LayerZ = 0;
	bool bShowLayer = true;
	ESlimeCubeTool Tool = ESlimeCubeTool::Place;
	ESlimeCubePlaceMode PlaceMode = ESlimeCubePlaceMode::Layer;
	ESlimeCubeBrushShape BrushShape = ESlimeCubeBrushShape::Draw;
	FIntVector BrushSize = FIntVector(1, 1, 1);
	int32 BrushRot = 0;
	FLinearColor BrushColor = FLinearColor::White;
	TOptional<FIntVector> MovePreview;   // set while a move button is hovered
	TOptional<FIntVector> HoverCell;
	FString HoverBlock;
	TFunction<void(const FString& /*Name*/, bool /*bAdd*/)> OnPickBlock;
	/** Right click on a block (without dragging the view). */
	TFunction<void(const FString& /*Name*/)> OnBlockMenu;
	/** Blocks to place: each is a min-corner cell and a size (the brush rotation applies to all). */
	TFunction<void(const TArray<TPair<FIntVector, FIntVector>>& /*CellAndSize*/)> OnPlace;

	FSlimeCubeMapViewportClient(FPreviewScene* Scene, const TWeakPtr<SEditorViewport>& Widget)
		: FEditorViewportClient(nullptr, Scene, Widget)
	{
		SetRealtime(true);
		SetViewLocation(FVector(-900, -1100, 1300));
		SetViewRotation(FRotator(-40, 40, 0));
		EngineShowFlags.AsMutable<FEditorShowFlags>().SetGrid(false);
	}

	virtual void Draw(const FSceneView* View, FPrimitiveDrawInterface* PDI) override
	{
		FEditorViewportClient::Draw(View, PDI);
		FBox All(ForceInit);
		for (const FSlimeCubeBlock& B : Blocks) { All += B.Bounds(); }
		if (bShowLayer)
		{
			const double Z = LayerZ * FSlimeCubeBlock::Cell + 0.5;
			const FBox Area = All.IsValid ? All.ExpandBy(FVector(600, 600, 0)) : FBox(FVector(-1000), FVector(1000));
			const int32 X0 = FMath::FloorToInt(Area.Min.X / 100), X1 = FMath::CeilToInt(Area.Max.X / 100);
			const int32 Y0 = FMath::FloorToInt(Area.Min.Y / 100), Y1 = FMath::CeilToInt(Area.Max.Y / 100);
			const FLinearColor Line(0.25f, 0.55f, 0.9f);
			for (int32 X = X0; X <= X1; ++X) { PDI->DrawLine(FVector(X * 100.0, Y0 * 100.0, Z), FVector(X * 100.0, Y1 * 100.0, Z), Line, SDPG_World); }
			for (int32 Y = Y0; Y <= Y1; ++Y) { PDI->DrawLine(FVector(X0 * 100.0, Y * 100.0, Z), FVector(X1 * 100.0, Y * 100.0, Z), Line, SDPG_World); }
		}
		if (Tool == ESlimeCubeTool::Place)
		{
			// what the stroke so far will place, then the block under the mouse
			for (const TPair<FIntVector, FIntVector>& P : Pending())
			{
				DrawGhost(PDI, FSlimeCubeBlock::CellBox(P.Key, P.Value, BrushRot), 3.f);
			}
			if (!bStroking && HoverCell.IsSet())
			{
				DrawGhost(PDI, FSlimeCubeBlock::CellBox(*HoverCell, BrushSize, BrushRot), 4.f);
			}
		}
		for (const FSlimeCubeBlock& B : Blocks)
		{
			if (Selection.Contains(B.Name))
			{
				DrawWireBox(PDI, B.Bounds().ExpandBy(2.0), FLinearColor(1.f, 0.8f, 0.1f), SDPG_Foreground, 3.f);
				if (MovePreview.IsSet())
				{
					const FVector Delta = FVector(*MovePreview) * FSlimeCubeBlock::Cell;
					const FBox To = B.Bounds().ShiftBy(Delta);
					DrawWireBox(PDI, To, FLinearColor(0.3f, 0.9f, 1.f), SDPG_Foreground, 2.f);
					DrawArrow(PDI, B.Bounds().GetCenter(), To.GetCenter(), FLinearColor(0.3f, 0.9f, 1.f));
				}
			}
			else if (Tool == ESlimeCubeTool::Select && B.Name == HoverBlock)
			{
				DrawWireBox(PDI, B.Bounds().ExpandBy(2.0), FLinearColor(1.f, 1.f, 1.f, 0.7f), SDPG_Foreground, 2.f);
			}
		}
	}

	// The Place tool's strokes come from the widget (SSlimeCubeMapViewport), which sees the mouse before the
	// editor's own viewport input does: in UE6 a left press in an editor viewport does not reach InputKey.
	bool WantsStroke() const { return Tool == ESlimeCubeTool::Place; }

	void BeginStroke(int32 X, int32 Y)
	{
		if (!Viewport) { return; }
		UpdateHover(Viewport, X, Y);
		bStroking = true;
		StrokeCells.Reset();
		BoxStart = HoverCell;
		BoxEnd = HoverCell;
		AddStrokeCell();
	}

	virtual void Tick(float DeltaSeconds) override
	{
		FEditorViewportClient::Tick(DeltaSeconds);
		// the release is read from the button state: the up event does not always come back to the view widget
		if (bStroking && !FSlateApplication::Get().GetPressedMouseButtons().Contains(EKeys::LeftMouseButton))
		{
			EndStroke();
		}
	}

	void UpdateStroke(int32 X, int32 Y)
	{
		if (Viewport) { UpdateHover(Viewport, X, Y); }
	}

	void EndStroke()
	{
		if (!bStroking) { return; }
		TArray<TPair<FIntVector, FIntVector>> Out = Pending();   // before the flag drops: Pending() is empty when not stroking
		bStroking = false;
		StrokeCells.Reset();
		BoxStart.Reset();
		if (Out.Num() && OnPlace) { OnPlace(Out); }
		Invalidate();
	}
	virtual void MouseMove(FViewport* InViewport, int32 X, int32 Y) override
	{
		FEditorViewportClient::MouseMove(InViewport, X, Y);
		UpdateHover(InViewport, X, Y);
	}

	virtual void CapturedMouseMove(FViewport* InViewport, int32 X, int32 Y) override
	{
		FEditorViewportClient::CapturedMouseMove(InViewport, X, Y);
		UpdateHover(InViewport, X, Y);
	}

	virtual void MouseLeave(FViewport* InViewport) override
	{
		FEditorViewportClient::MouseLeave(InViewport);
		HoverCell.Reset();
		HoverBlock.Reset();
		Invalidate();
	}

	virtual void ProcessClick(FSceneView& View, HHitProxy* HitProxy, FKey Key, EInputEvent Event, uint32 HitX, uint32 HitY) override
	{
		if (Key == EKeys::RightMouseButton)
		{
			FVector O, D;
			View.DeprojectFVector2D(FVector2D(HitX, HitY), O, D);
			const FString Name = PickBlock(O, D);
			if (!Name.IsEmpty() && OnBlockMenu) { OnBlockMenu(Name); return; }
		}
		if (Key != EKeys::LeftMouseButton || Tool != ESlimeCubeTool::Select)
		{
			FEditorViewportClient::ProcessClick(View, HitProxy, Key, Event, HitX, HitY);
			return;
		}
		FVector Origin, Dir;
		View.DeprojectFVector2D(FVector2D(HitX, HitY), Origin, Dir);
		if (OnPickBlock) { OnPickBlock(PickBlock(Origin, Dir), IsShiftPressed()); }
	}

	/** Moves the camera until these blocks fill the view (with Shift: also where they would move to). */
	void FrameNames(const TSet<FString>& Names, const FIntVector& Shift = FIntVector::ZeroValue)
	{
		FBox Box(ForceInit);
		for (const FSlimeCubeBlock& B : Blocks)
		{
			if (Names.Contains(B.Name))
			{
				Box += B.Bounds();
				Box += B.Bounds().ShiftBy(FVector(Shift) * FSlimeCubeBlock::Cell);
			}
		}
		if (Box.IsValid) { FocusViewportOnBox(Box.ExpandBy(20.0), false); }
	}

	void FrameBlocks()
	{
		FBox All(ForceInit);
		for (const FSlimeCubeBlock& B : Blocks) { All += B.Bounds(); }
		if (All.IsValid) { FocusViewportOnBox(All, true); }
	}

private:
	bool bStroking = false;
	TArray<FIntVector> StrokeCells;
	TOptional<FIntVector> BoxStart, BoxEnd;

	void DrawGhost(FPrimitiveDrawInterface* PDI, const FBox& Box, float Thickness) const
	{
		DrawWireBox(PDI, Box, BrushColor, SDPG_Foreground, Thickness);
		DrawWireBox(PDI, Box.ExpandBy(-6.0), BrushColor.CopyWithNewOpacity(0.5f), SDPG_Foreground, 1.f);
	}

	static void DrawArrow(FPrimitiveDrawInterface* PDI, const FVector& From, const FVector& To, const FLinearColor& Color)
	{
		PDI->DrawLine(From, To, Color, SDPG_Foreground, 4.f);
		const FVector Dir = (To - From).GetSafeNormal();
		if (Dir.IsNearlyZero()) { return; }
		const FVector Side = FVector::CrossProduct(Dir, FMath::Abs(Dir.Z) > 0.9 ? FVector::ForwardVector : FVector::UpVector).GetSafeNormal();
		const FVector Up = FVector::CrossProduct(Side, Dir);
		for (const FVector& W : {Side, -Side, Up, -Up})
		{
			PDI->DrawLine(To, To - Dir * 35.0 + W * 18.0, Color, SDPG_Foreground, 4.f);
		}
	}

	/** The blocks the current stroke will place (cell, size). */
	TArray<TPair<FIntVector, FIntVector>> Pending() const
	{
		TArray<TPair<FIntVector, FIntVector>> Out;
		if (!bStroking) { return Out; }
		if (BrushShape == ESlimeCubeBrushShape::Box)
		{
			if (BoxStart && BoxEnd)
			{
				const FIntVector Min(FMath::Min(BoxStart->X, BoxEnd->X), FMath::Min(BoxStart->Y, BoxEnd->Y), BoxStart->Z);
				const FIntVector Max(FMath::Max(BoxStart->X, BoxEnd->X), FMath::Max(BoxStart->Y, BoxEnd->Y), BoxStart->Z);
				// the rectangle is in footprint cells; the size handed on is before the brush rotation
				const FIntVector Foot(Max.X - Min.X + 1, Max.Y - Min.Y + 1, BrushSize.Z);
				Out.Add({Min, BrushRot % 2 ? FIntVector(Foot.Y, Foot.X, Foot.Z) : Foot});
			}
			return Out;
		}
		for (const FIntVector& C : StrokeCells) { Out.Add({C, BrushSize}); }
		return Out;
	}

	void AddStrokeCell()
	{
		if (!HoverCell.IsSet()) { return; }
		if (BrushShape == ESlimeCubeBrushShape::Box)
		{
			// the rectangle stays on the layer where it started
			BoxEnd = FIntVector(HoverCell->X, HoverCell->Y, BoxStart ? BoxStart->Z : HoverCell->Z);
			return;
		}
		// along a drag, a new block only where it does not overlap the ones already in the stroke
		const FBox New = FSlimeCubeBlock::CellBox(*HoverCell, BrushSize, BrushRot);
		for (const FIntVector& C : StrokeCells)
		{
			if (FSlimeCubeBlock::CellBox(C, BrushSize, BrushRot).ExpandBy(-1.0).Intersect(New.ExpandBy(-1.0))) { return; }
		}
		StrokeCells.Add(*HoverCell);
	}

	void UpdateHover(FViewport* InViewport, int32 X, int32 Y)
	{
		FSceneViewFamilyContext Family(FSceneViewFamily::ConstructionValues(InViewport, GetScene(), EngineShowFlags).SetRealtimeUpdate(IsRealtime()));
		FSceneView* View = CalcSceneView(&Family);
		if (!View) { return; }
		FVector Origin, Dir;
		View->DeprojectFVector2D(FVector2D(X, Y), Origin, Dir);
		HoverBlock = PickBlock(Origin, Dir);
		HoverCell = BrushShape == ESlimeCubeBrushShape::Box && bStroking ? PickCell(Origin, Dir, BoxStart ? BoxStart->Z : LayerZ) : PlaceCell(Origin, Dir);
		if (bStroking) { AddStrokeCell(); }
		Invalidate();
	}

	FString PickBlock(const FVector& Origin, const FVector& Dir) const
	{
		const FVector End = Origin + Dir * 1000000.0;
		float Best = TNumericLimits<float>::Max();
		FString Hit;
		for (const FSlimeCubeBlock& B : Blocks)
		{
			FVector HitLocation, HitNormal;
			float Time = 0.f;
			if (FMath::LineExtentBoxIntersection(B.Bounds(), Origin, End, FVector::ZeroVector, HitLocation, HitNormal, Time) && Time < Best)
			{
				Best = Time;
				Hit = B.Name;
			}
		}
		return Hit;
	}

	/** Where a block of the brush size would go: Layer = the hovered cell of the current layer; Adjacent = against the
	 *  face of the block under the mouse (on top, beside, below), or the current layer when no block is under it. */
	TOptional<FIntVector> PlaceCell(const FVector& Origin, const FVector& Dir) const
	{
		if (PlaceMode == ESlimeCubePlaceMode::Adjacent)
		{
			const FVector End = Origin + Dir * 1000000.0;
			float Best = TNumericLimits<float>::Max();
			FVector BestPoint, BestNormal;
			bool bHit = false;
			for (const FSlimeCubeBlock& B : Blocks)
			{
				FVector HitLocation, HitNormal;
				float Time = 0.f;
				if (FMath::LineExtentBoxIntersection(B.Bounds(), Origin, End, FVector::ZeroVector, HitLocation, HitNormal, Time) && Time < Best)
				{
					Best = Time;
					BestPoint = HitLocation;
					BestNormal = HitNormal;
					bHit = true;
				}
			}
			if (bHit)
			{
				// snap the normal to the face's axis and step just outside that face
				const FVector N = FMath::Abs(BestNormal.X) >= FMath::Abs(BestNormal.Y) && FMath::Abs(BestNormal.X) >= FMath::Abs(BestNormal.Z)
					? FVector(FMath::Sign(BestNormal.X), 0, 0)
					: FMath::Abs(BestNormal.Y) >= FMath::Abs(BestNormal.Z) ? FVector(0, FMath::Sign(BestNormal.Y), 0) : FVector(0, 0, FMath::Sign(BestNormal.Z));
				const FVector P = BestPoint + N * 1.0;
				FIntVector Cell(FMath::FloorToInt(P.X / 100.0), FMath::FloorToInt(P.Y / 100.0), FMath::FloorToInt(P.Z / 100.0));
				const FIntVector F = FSlimeCubeBlock::Footprint(BrushSize, BrushRot);
				// a block placed on the far side of a face grows away from it, so its corner moves back
				if (N.X < 0) { Cell.X -= F.X - 1; }
				if (N.Y < 0) { Cell.Y -= F.Y - 1; }
				if (N.Z < 0) { Cell.Z -= F.Z - 1; }
				return Cell;
			}
		}
		return PickCell(Origin, Dir, LayerZ);
	}

	static TOptional<FIntVector> PickCell(const FVector& Origin, const FVector& Dir, int32 Layer)
	{
		const double Z = Layer * FSlimeCubeBlock::Cell;
		if (FMath::IsNearlyZero(Dir.Z)) { return {}; }
		const double T = (Z - Origin.Z) / Dir.Z;
		if (T <= 0) { return {}; }
		const FVector P = Origin + Dir * T;
		return FIntVector(FMath::FloorToInt(P.X / 100.0), FMath::FloorToInt(P.Y / 100.0), Layer);
	}
};

class SSlimeCubeMapViewport : public SEditorViewport
{
public:
	SLATE_BEGIN_ARGS(SSlimeCubeMapViewport) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&)
	{
		FPreviewScene::ConstructionValues Values;
		Scene = MakeShared<FAdvancedPreviewScene>(Values);
		Scene->SetFloorVisibility(false);
		SEditorViewport::Construct(SEditorViewport::FArguments());
	}

	virtual ~SSlimeCubeMapViewport() override
	{
		Clear();
	}

	TSharedPtr<FSlimeCubeMapViewportClient> GetClient() const { return Client; }

	virtual FReply OnPreviewMouseButtonDown(const FGeometry& G, const FPointerEvent& E) override
	{
		if (Client && Client->WantsStroke() && E.GetEffectingButton() == EKeys::LeftMouseButton && !E.IsAltDown())
		{
			const FIntPoint P = ToViewport(G, E);
			Client->BeginStroke(P.X, P.Y);
			bStroke = true;
			return FReply::Handled().CaptureMouse(SharedThis(this));
		}
		return SEditorViewport::OnPreviewMouseButtonDown(G, E);
	}

	virtual FReply OnMouseMove(const FGeometry& G, const FPointerEvent& E) override
	{
		if (bStroke && Client)
		{
			const FIntPoint P = ToViewport(G, E);
			Client->UpdateStroke(P.X, P.Y);
			return FReply::Handled();
		}
		return SEditorViewport::OnMouseMove(G, E);
	}

	virtual FReply OnMouseButtonUp(const FGeometry& G, const FPointerEvent& E) override
	{
		if (bStroke && E.GetEffectingButton() == EKeys::LeftMouseButton)
		{
			bStroke = false;
			if (Client) { Client->EndStroke(); }
			return FReply::Handled().ReleaseMouseCapture();
		}
		return SEditorViewport::OnMouseButtonUp(G, E);
	}

	/** Shows a fresh instance of the map prefab (call again after the prefab changed). */
	void ShowMap(UClass* PrefabClass)
	{
		Clear();
		UWorld* World = Scene ? Scene->GetWorld() : nullptr;
		if (!World || !PrefabClass) { return; }
		ALevelEntity::GetOrCreateLevelEntityActor(World->PersistentLevel);
		UE::SceneGraphUtil::FCreateEntityParams Params(World->PersistentLevel, PrefabClass);
		Params.SetInitialTransform(FTransform::Identity);
		verse::entity* Made = UE::SceneGraphUtil::CreateEntity(Params);
		Instance = Made;
		// the preview world is temporary: never saved, never in the undo history
		ForEachObjectWithOuter(World, [](UObject* O)
		{
			O->SetFlags(RF_Transient);
			if (!O->IsA<AActor>()) { O->ClearFlags(RF_Transactional); }
		});
		if (Client) { Client->Invalidate(); }
	}

protected:
	virtual TSharedRef<FEditorViewportClient> MakeEditorViewportClient() override
	{
		Client = MakeShared<FSlimeCubeMapViewportClient>(Scene.Get(), SharedThis(this));
		return Client.ToSharedRef();
	}

private:
	bool bStroke = false;

	/** Mouse position in the viewport's pixels (the widget may be scaled by DPI). */
	FIntPoint ToViewport(const FGeometry& G, const FPointerEvent& E) const
	{
		const FVector2f Local = G.AbsoluteToLocal(E.GetScreenSpacePosition());
		const FVector2f Size = G.GetLocalSize();
		const FIntPoint VP = Client && Client->Viewport ? Client->Viewport->GetSizeXY() : FIntPoint(int32(Size.X), int32(Size.Y));
		return FIntPoint(int32(Local.X * VP.X / FMath::Max(1.f, Size.X)), int32(Local.Y * VP.Y / FMath::Max(1.f, Size.Y)));
	}

	TSharedPtr<FAdvancedPreviewScene> Scene;
	TSharedPtr<FSlimeCubeMapViewportClient> Client;
	TWeakObjectPtr<verse::entity> Instance;

	void Clear()
	{
		verse::entity* E = Instance.Get();
		UWorld* World = Scene ? Scene->GetWorld() : nullptr;
		if (E && World)
		{
			if (ALevelEntity* L = ALevelEntity::GetLevelEntityActor(World->PersistentLevel))
			{
				L->DestroyEntity(E);
			}
		}
		Instance.Reset();
	}
};
