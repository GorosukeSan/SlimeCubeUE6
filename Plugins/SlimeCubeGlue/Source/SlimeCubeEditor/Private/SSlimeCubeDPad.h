#pragma once

// Game-pad style movement controls: a round direction pad (forward / back / left / right) and a lift (up / down).

#include "CoreMinimal.h"
#include "Styling/AppStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

class SSlimeCubeDPad : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnMove, FIntVector);
	DECLARE_DELEGATE_OneParam(FOnHoverMove, TOptional<FIntVector>);

	SLATE_BEGIN_ARGS(SSlimeCubeDPad) {}
		SLATE_EVENT(FOnMove, OnMove)
		/** The move a hovered button would make, or unset when no button is hovered (to preview it). */
		SLATE_EVENT(FOnHoverMove, OnHoverMove)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		OnMove = InArgs._OnMove;
		OnHoverMove = InArgs._OnHoverMove;
		ChildSlot
		[
			SNew(SHorizontalBox)
			// direction pad
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(132).HeightOverride(132)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()
					[
						SNew(SImage).Image(FAppStyle::GetBrush("Icons.FilledCircle")).ColorAndOpacity(FLinearColor(0.08f, 0.08f, 0.1f))
					]
					+ SOverlay::Slot().Padding(4)
					[
						SNew(SUniformGridPanel)
						+ SUniformGridPanel::Slot(1, 0)[Arrow("Icons.ChevronUp", FIntVector(1, 0, 0), NSLOCTEXT("SlimeCube", "Fwd", "Forward (+x)"))]
						+ SUniformGridPanel::Slot(0, 1)[Arrow("Icons.ChevronLeft", FIntVector(0, -1, 0), NSLOCTEXT("SlimeCube", "Left", "Left (-y)"))]
						+ SUniformGridPanel::Slot(1, 1).HAlign(HAlign_Center).VAlign(VAlign_Center)
						[
							SNew(SImage).Image(FAppStyle::GetBrush("Icons.Circle")).DesiredSizeOverride(FVector2D(14, 14)).ColorAndOpacity(FLinearColor(0.4f, 0.4f, 0.45f))
						]
						+ SUniformGridPanel::Slot(2, 1)[Arrow("Icons.ChevronRight", FIntVector(0, 1, 0), NSLOCTEXT("SlimeCube", "Right", "Right (+y)"))]
						+ SUniformGridPanel::Slot(1, 2)[Arrow("Icons.ChevronDown", FIntVector(-1, 0, 0), NSLOCTEXT("SlimeCube", "Back", "Back (-x)"))]
					]
				]
			]
			// lift
			+ SHorizontalBox::Slot().AutoWidth().Padding(14, 0, 0, 0)
			[
				SNew(SBorder).Padding(4).BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
				[
					SNew(SBox).WidthOverride(48)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[Arrow("Icons.ChevronUp", FIntVector(0, 0, 1), NSLOCTEXT("SlimeCube", "Up", "Up one layer (+z)"))]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 2)
						[
							SNew(STextBlock).Text(NSLOCTEXT("SlimeCube", "Lift", "Lift")).ColorAndOpacity(FSlateColor::UseSubduedForeground())
						]
						+ SVerticalBox::Slot().AutoHeight()[Arrow("Icons.ChevronDown", FIntVector(0, 0, -1), NSLOCTEXT("SlimeCube", "Down", "Down one layer (-z)"))]
					]
				]
			]
		];
	}

private:
	FOnMove OnMove;
	FOnHoverMove OnHoverMove;

	TSharedRef<SWidget> Arrow(const ANSICHAR* Icon, FIntVector Delta, const FText& Tip)
	{
		return SNew(SButton)
			.ButtonStyle(FAppStyle::Get(), "SimpleButton")
			.ToolTipText(Tip)
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			.ContentPadding(6)
			.OnClicked_Lambda([this, Delta] { OnMove.ExecuteIfBound(Delta); return FReply::Handled(); })
			.OnHovered_Lambda([this, Delta] { OnHoverMove.ExecuteIfBound(Delta); })
			.OnUnhovered_Lambda([this] { OnHoverMove.ExecuteIfBound(TOptional<FIntVector>()); })
			[
				SNew(SImage).Image(FAppStyle::GetBrush(Icon)).DesiredSizeOverride(FVector2D(26, 26))
				.ColorAndOpacity(FSlateColor::UseForeground())
			];
	}
};
