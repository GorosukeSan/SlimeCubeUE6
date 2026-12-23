#pragma once

// One layer of a map seen from above, drawn and edited like pixel art.
// Screen right = map x (forward), screen down = map y (right). Left drag paints the brush kind, right drag erases,
// middle drag pans, the wheel zooms. A stroke is handed to OnStroke when the button is released.

#include "CoreMinimal.h"
#include "Rendering/DrawElements.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"

class SSlimeCubePixelGrid : public SLeafWidget
{
public:
	using FCellKinds = TMap<FIntPoint, FString>;
	DECLARE_DELEGATE_TwoParams(FOnStroke, const FCellKinds& /*Painted*/, const TSet<FIntPoint>& /*Erased*/);

	SLATE_BEGIN_ARGS(SSlimeCubePixelGrid) {}
		SLATE_ATTRIBUTE(FString, BrushKind)
		SLATE_EVENT(FOnStroke, OnStroke)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		BrushKind = InArgs._BrushKind;
		OnStroke = InArgs._OnStroke;
		// cells outside the widget must not draw over the rest of the panel
		SetClipping(EWidgetClipping::ClipToBounds);
	}

	void SetCells(const TMap<FIntPoint, FString>& InCells)
	{
		Cells = InCells;
		Invalidate(EInvalidateWidgetReason::Paint);
	}

	/** A stable, easy-to-tell colour per block kind. */
	static FLinearColor KindColor(const FString& Kind)
	{
		static const TMap<FString, FLinearColor> Fixed = {
			{TEXT("solid"), FLinearColor(0.78f, 0.78f, 0.8f)}, {TEXT("start"), FLinearColor(1.f, 0.78f, 0.15f)},
			{TEXT("crystal"), FLinearColor(0.3f, 0.95f, 1.f)}, {TEXT("checkpoint"), FLinearColor(0.35f, 0.85f, 0.4f)},
			{TEXT("bounce"), FLinearColor(1.f, 0.45f, 0.75f)}, {TEXT("hazard"), FLinearColor(0.9f, 0.15f, 0.15f)},
			{TEXT("crumble"), FLinearColor(0.6f, 0.42f, 0.25f)}, {TEXT("switch"), FLinearColor(0.95f, 0.6f, 0.1f)},
			{TEXT("hidden"), FLinearColor(0.55f, 0.55f, 0.95f)}, {TEXT("orb"), FLinearColor(0.7f, 0.3f, 0.95f)},
			{TEXT("ghost"), FLinearColor(0.85f, 0.85f, 1.f)}, {TEXT("key"), FLinearColor(1.f, 0.95f, 0.3f)},
			{TEXT("lock"), FLinearColor(0.45f, 0.35f, 0.2f)}, {TEXT("slime"), FLinearColor(0.4f, 1.f, 0.55f)},
			{TEXT("mover"), FLinearColor(0.3f, 0.6f, 1.f)}, {TEXT("gravity"), FLinearColor(0.2f, 0.3f, 0.7f)},
			{TEXT("wind"), FLinearColor(0.75f, 0.95f, 0.95f)}, {TEXT("light"), FLinearColor(1.f, 1.f, 0.7f)},
		};
		if (const FLinearColor* C = Fixed.Find(Kind)) { return *C; }
		const uint32 H = GetTypeHash(Kind);
		return FLinearColor::MakeFromHSV8(uint8(H & 0xff), 160, 230);
	}

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(480, 360); }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Clip, FSlateWindowElementList& Out,
	                      int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
	{
		const FSlateBrush* White = FAppStyle::GetBrush("WhiteBrush");
		const FVector2D Size = G.GetLocalSize();
		FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(), White, ESlateDrawEffect::None, FLinearColor(0.07f, 0.07f, 0.09f));
		const int32 X0 = FMath::FloorToInt(-Pan.X / CellPx) - 1, Y0 = FMath::FloorToInt(-Pan.Y / CellPx) - 1;
		const int32 X1 = X0 + int32(Size.X / CellPx) + 3, Y1 = Y0 + int32(Size.Y / CellPx) + 3;
		// cells
		auto DrawCell = [&](const FIntPoint& C, const FLinearColor& Col, int32 L)
		{
			const FVector2D P = Pan + FVector2D(C.X, C.Y) * CellPx;
			FSlateDrawElement::MakeBox(Out, L, G.ToPaintGeometry(FVector2f(CellPx - 1, CellPx - 1), FSlateLayoutTransform(FVector2f(P + FVector2D(0.5, 0.5)))),
			                           White, ESlateDrawEffect::None, Col);
		};
		for (const auto& Pair : Cells)
		{
			if (!Erased.Contains(Pair.Key) && !Painted.Contains(Pair.Key)) { DrawCell(Pair.Key, KindColor(Pair.Value), Layer + 1); }
		}
		for (const auto& Pair : Painted) { DrawCell(Pair.Key, KindColor(Pair.Value), Layer + 1); }
		for (const FIntPoint& C : Erased) { DrawCell(C, FLinearColor(0.25f, 0.05f, 0.05f), Layer + 1); }
		// grid lines (every cell, stronger every 5, axes in colour)
		for (int32 X = X0; X <= X1; ++X)
		{
			const float SX = float(Pan.X + X * CellPx);
			const FLinearColor C = X == 0 ? FLinearColor(0.8f, 0.2f, 0.2f) : (X % 5 == 0 ? FLinearColor(0.3f, 0.3f, 0.35f) : FLinearColor(0.16f, 0.16f, 0.2f));
			FSlateDrawElement::MakeLines(Out, Layer + 2, G.ToPaintGeometry(), {FVector2f(SX, 0), FVector2f(SX, Size.Y)}, ESlateDrawEffect::None, C);
		}
		for (int32 Y = Y0; Y <= Y1; ++Y)
		{
			const float SY = float(Pan.Y + Y * CellPx);
			const FLinearColor C = Y == 0 ? FLinearColor(0.2f, 0.8f, 0.2f) : (Y % 5 == 0 ? FLinearColor(0.3f, 0.3f, 0.35f) : FLinearColor(0.16f, 0.16f, 0.2f));
			FSlateDrawElement::MakeLines(Out, Layer + 2, G.ToPaintGeometry(), {FVector2f(0, SY), FVector2f(Size.X, SY)}, ESlateDrawEffect::None, C);
		}
		// hovered cell
		if (Hover.IsSet())
		{
			const FVector2D P = Pan + FVector2D(Hover->X, Hover->Y) * CellPx;
			FSlateDrawElement::MakeBox(Out, Layer + 3, G.ToPaintGeometry(FVector2f(CellPx, CellPx), FSlateLayoutTransform(FVector2f(P))),
			                           FAppStyle::GetBrush("Border"), ESlateDrawEffect::None, KindColor(BrushKind.Get()));
			const FString Label = FString::Printf(TEXT("x %d  y %d"), Hover->X, Hover->Y);
			FSlateDrawElement::MakeText(Out, Layer + 3, G.ToPaintGeometry(FVector2f(200, 20), FSlateLayoutTransform(FVector2f(6, 4))),
			                            Label, FCoreStyle::GetDefaultFontStyle("Mono", 10), ESlateDrawEffect::None, FLinearColor::White);
		}
		return Layer + 3;
	}

	virtual FReply OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E) override
	{
		const FKey B = E.GetEffectingButton();
		if (B == EKeys::MiddleMouseButton) { bPanning = true; return FReply::Handled().CaptureMouse(SharedThis(this)); }
		if (B == EKeys::LeftMouseButton || B == EKeys::RightMouseButton)
		{
			bErasing = B == EKeys::RightMouseButton;
			bStroking = true;
			Touch(CellAt(G, E));
			return FReply::Handled().CaptureMouse(SharedThis(this));
		}
		return FReply::Unhandled();
	}

	virtual FReply OnMouseMove(const FGeometry& G, const FPointerEvent& E) override
	{
		Hover = CellAt(G, E);
		if (bPanning) { Pan += E.GetCursorDelta() / G.Scale; }
		else if (bStroking) { Touch(*Hover); }
		Invalidate(EInvalidateWidgetReason::Paint);
		return FReply::Handled();
	}

	virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent& E) override
	{
		if (bPanning && E.GetEffectingButton() == EKeys::MiddleMouseButton) { bPanning = false; return FReply::Handled().ReleaseMouseCapture(); }
		if (bStroking)
		{
			bStroking = false;
			if (Painted.Num() || Erased.Num()) { OnStroke.ExecuteIfBound(Painted, Erased); }
			// the grid keeps showing the stroke until the new layer arrives through SetCells
			for (const auto& P : Painted) { Cells.Add(P.Key, P.Value); }
			for (const FIntPoint& C : Erased) { Cells.Remove(C); }
			Painted.Reset();
			Erased.Reset();
			Invalidate(EInvalidateWidgetReason::Paint);
			return FReply::Handled().ReleaseMouseCapture();
		}
		return FReply::Unhandled();
	}

	virtual FReply OnMouseWheel(const FGeometry& G, const FPointerEvent& E) override
	{
		const FVector2D Local = G.AbsoluteToLocal(E.GetScreenSpacePosition());
		const float Old = CellPx;
		CellPx = FMath::Clamp(CellPx * (E.GetWheelDelta() > 0 ? 1.2f : 1.f / 1.2f), 6.f, 64.f);
		Pan = Local - (Local - Pan) * (CellPx / Old);
		Invalidate(EInvalidateWidgetReason::Paint);
		return FReply::Handled();
	}

	virtual void OnMouseLeave(const FPointerEvent&) override { Hover.Reset(); Invalidate(EInvalidateWidgetReason::Paint); }
	virtual bool SupportsKeyboardFocus() const override { return true; }

private:
	TAttribute<FString> BrushKind;
	FOnStroke OnStroke;
	TMap<FIntPoint, FString> Cells, Painted;
	TSet<FIntPoint> Erased;
	TOptional<FIntPoint> Hover;
	FVector2D Pan = FVector2D(40, 40);
	float CellPx = 18.f;
	bool bStroking = false, bErasing = false, bPanning = false;

	FIntPoint CellAt(const FGeometry& G, const FPointerEvent& E) const
	{
		const FVector2D L = (G.AbsoluteToLocal(E.GetScreenSpacePosition()) - Pan) / CellPx;
		return FIntPoint(FMath::FloorToInt(L.X), FMath::FloorToInt(L.Y));
	}

	void Touch(const FIntPoint& C)
	{
		if (bErasing)
		{
			Painted.Remove(C);
			if (Cells.Contains(C)) { Erased.Add(C); }
		}
		else
		{
			Erased.Remove(C);
			Painted.Add(C, BrushKind.Get());
		}
		Invalidate(EInvalidateWidgetReason::Paint);
	}
};
