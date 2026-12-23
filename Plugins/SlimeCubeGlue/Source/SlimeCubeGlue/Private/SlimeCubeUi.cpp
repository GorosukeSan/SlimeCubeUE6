#include "SlimeCubeUi.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/SlateTypes.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Dom/JsonObject.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

static TAutoConsoleVariable<int32> CVarSlimeCubeUiDump(TEXT("SlimeCube.UiDump"), 0,
	TEXT("1: write each UI root tree Verse sends to Saved/UiDump/root_<id>.json"));

namespace SlimeCubeUiPrivate
{
	// Verse sends sRGB 0..1
	FLinearColor Color(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, double Opacity = 1.0)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!O->TryGetArrayField(Key, A) || A->Num() < 3) { return FLinearColor(1, 1, 1, Opacity); }
		const FColor C(FMath::Clamp(int32((*A)[0]->AsNumber() * 255.0 + 0.5), 0, 255),
		               FMath::Clamp(int32((*A)[1]->AsNumber() * 255.0 + 0.5), 0, 255),
		               FMath::Clamp(int32((*A)[2]->AsNumber() * 255.0 + 0.5), 0, 255));
		FLinearColor L = FLinearColor::FromSRGBColor(C);
		L.A = float(Opacity);
		return L;
	}

	FVector2D Vec2(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, FVector2D Default = FVector2D::ZeroVector)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!O->TryGetArrayField(Key, A) || A->Num() < 2) { return Default; }
		return FVector2D((*A)[0]->AsNumber(), (*A)[1]->AsNumber());
	}

	FMargin Margin(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!O->TryGetArrayField(Key, A) || A->Num() < 4) { return FMargin(0); }
		return FMargin((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber(), (*A)[3]->AsNumber());
	}

	double Num(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, double Default)
	{
		double V = Default;
		return O->TryGetNumberField(Key, V) && FMath::IsFinite(V) ? V : Default;
	}

	EHorizontalAlignment HAlign(const FString& S)
	{
		return S == TEXT("center") ? HAlign_Center : S == TEXT("right") ? HAlign_Right : S == TEXT("fill") ? HAlign_Fill : HAlign_Left;
	}

	EVerticalAlignment VAlign(const FString& S)
	{
		return S == TEXT("center") ? VAlign_Center : S == TEXT("bottom") ? VAlign_Bottom : S == TEXT("fill") ? VAlign_Fill : VAlign_Top;
	}

	// UMG font sizes are points at 96 dpi; the tree uses 1080p pixels
	float FontPoints(double Px) { return float(Px * 0.75); }

	// The look of the UEFN buttons. button: no look of its own (its content draws it; a faint lift while pressed).
	// button_loud / button_regular / button_quiet: a rounded plate (yellow / pale blue / lilac) that brightens on hover
	FButtonStyle ButtonStyle(const FString& Kind)
	{
		FButtonStyle S;
		const FSlateNoResource None;
		if (Kind == TEXT("button"))
		{
			S.SetNormal(None).SetHovered(None).SetPressed(FSlateColorBrush(FLinearColor(1.f, 1.f, 1.f, 0.06f))).SetDisabled(None);
			S.SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));
			return S;
		}
		const FColor Base = Kind == TEXT("button_loud") ? FColor(255, 214, 64) : Kind == TEXT("button_quiet") ? FColor(150, 92, 178) : FColor(222, 234, 255);
		const FLinearColor L = FLinearColor::FromSRGBColor(Base);
		const FLinearColor Hi = FLinearColor::FromSRGBColor(FColor(FMath::Min(255, Base.R + 30), FMath::Min(255, Base.G + 30), FMath::Min(255, Base.B + 30)));
		const float R = 22.f;
		S.SetNormal(FSlateRoundedBoxBrush(L, R)).SetHovered(FSlateRoundedBoxBrush(Hi, R)).SetPressed(FSlateRoundedBoxBrush(L * 0.85f, R))
			.SetDisabled(FSlateRoundedBoxBrush(FLinearColor(L.R, L.G, L.B, 0.4f), R));
		S.SetNormalPadding(FMargin(28, 10, 28, 10)).SetPressedPadding(FMargin(28, 12, 28, 8));
		return S;
	}
}
using namespace SlimeCubeUiPrivate;

void USlimeCubeUiButtonRelay::OnClicked()
{
	if (USlimeCubeUiSubsystem* S = USlimeCubeUiSubsystem::Find(Player.Get())) { S->PushEvent(Player.Get(), 1, WidgetId); }
}

void USlimeCubeUiButtonRelay::OnHovered()
{
	if (USlimeCubeUiSubsystem* S = USlimeCubeUiSubsystem::Find(Player.Get())) { S->PushEvent(Player.Get(), 2, WidgetId); }
}

void USlimeCubeUiButtonRelay::OnUnhovered()
{
	if (USlimeCubeUiSubsystem* S = USlimeCubeUiSubsystem::Find(Player.Get())) { S->PushEvent(Player.Get(), 3, WidgetId); }
}

USlimeCubeUiSubsystem* USlimeCubeUiSubsystem::Find(APlayerController* PC)
{
	UWorld* W = PC ? PC->GetWorld() : nullptr;
	return W ? W->GetSubsystem<USlimeCubeUiSubsystem>() : nullptr;
}

USlimeCubeUiSubsystem::FPlayerUi& USlimeCubeUiSubsystem::UiOf(APlayerController* PC)
{
	return Players.FindOrAdd(PC);
}

void USlimeCubeUiSubsystem::Deinitialize()
{
	for (auto& P : Players)
	{
		APlayerController* PC = P.Key.Get();
		UGameViewportClient* VC = PC && PC->GetWorld() ? PC->GetWorld()->GetGameViewport() : nullptr;
		for (auto& R : P.Value.Roots)
		{
			if (VC && R.Value.Slate.IsValid()) { VC->RemoveViewportWidgetContent(R.Value.Slate.ToSharedRef()); }
		}
	}
	Players.Empty();
	KeepAlive.Empty();
	Super::Deinitialize();
}

void USlimeCubeUiSubsystem::PushEvent(APlayerController* PC, int32 Kind, int32 WidgetId)
{
	FPlayerUi& Ui = UiOf(PC);
	Ui.Events.Add(Kind);
	Ui.Events.Add(WidgetId);
}

namespace SlimeCubeUiPrivate
{
	void CollectTexts(UWidget* W, TArray<FString>& Out)
	{
		if (!W || !W->IsVisible()) { return; }
		if (UTextBlock* T = Cast<UTextBlock>(W)) { Out.Add(T->GetText().ToString()); }
		if (UPanelWidget* P = Cast<UPanelWidget>(W))
		{
			for (int32 i = 0; i < P->GetChildrenCount(); ++i) { CollectTexts(P->GetChildAt(i), Out); }
		}
	}

	bool OnScreen(UWidget* W)
	{
		for (UWidget* It = W; It; It = It->GetParent())
		{
			if (!It->IsVisible()) { return false; }
		}
		return true;
	}
}

TArray<FString> USlimeCubeUiSubsystem::ListButtonLabels() const
{
	TArray<FString> Out;
	for (const auto& P : Players)
	{
		for (const auto& W : P.Value.Widgets)
		{
			UButton* B = Cast<UButton>(W.Value.Get());
			if (!B || !OnScreen(B)) { continue; }
			TArray<FString> Texts;
			CollectTexts(B->GetContent(), Texts);
			Out.Add(FString::Printf(TEXT("#%d %s"), W.Key, *FString::Join(Texts, TEXT(" | "))));
		}
	}
	return Out;
}

bool USlimeCubeUiSubsystem::ClickButtonWithText(const FString& Text, int32 Occurrence)
{
	for (auto& P : Players)
	{
		TArray<int32> Ids;
		P.Value.Widgets.GetKeys(Ids);
		Ids.Sort();
		for (int32 Id : Ids)
		{
			UButton* B = Cast<UButton>(P.Value.Widgets[Id].Get());
			if (!B || !OnScreen(B) || !B->GetIsEnabled()) { continue; }
			TArray<FString> Texts;
			CollectTexts(B->GetContent(), Texts);
			if (!FString::Join(Texts, TEXT(" ")).Contains(Text)) { continue; }
			if (Occurrence-- > 0) { continue; }
			PushEvent(P.Key.Get(), 1, Id);
			return true;
		}
	}
	return false;
}

TArray<int64> USlimeCubeUiSubsystem::PollEvents(APlayerController* PC)
{
	FPlayerUi& Ui = UiOf(PC);
	// Hover changes, read from the buttons themselves: a button that is hovered now and was not -> 2, one that was
	// hovered and is not any more (or is gone, hidden or disabled) -> 3
	TSet<int32> Now;
	for (const auto& W : Ui.Widgets)
	{
		UButton* B = Cast<UButton>(W.Value.Get());
		if (B && B->IsHovered() && B->GetIsEnabled() && OnScreen(B)) { Now.Add(W.Key); }
	}
	for (int32 Id : Ui.Hovered)
	{
		if (!Now.Contains(Id)) { Ui.Events.Add(3); Ui.Events.Add(Id); }
	}
	for (int32 Id : Now)
	{
		if (!Ui.Hovered.Contains(Id)) { Ui.Events.Add(2); Ui.Events.Add(Id); }
	}
	Ui.Hovered = MoveTemp(Now);
	TArray<int64> Out = MoveTemp(Ui.Events);
	Ui.Events.Reset();
	return Out;
}

FString USlimeCubeUiSubsystem::KeyForMaterial(UMaterialInterface* Material)
{
	if (!Material) { return FString(); }
	if (Material->IsAsset()) { return Material->GetPathName(); }
	const FString Key = FString::Printf(TEXT("runtime:%p"), Material);
	RuntimeMaterials.Add(Key, Material);
	return Key;
}

void USlimeCubeUiSubsystem::ApplyCommon(UWidget* W, const TSharedPtr<FJsonObject>& Node, bool bHud)
{
	FString Vis;
	Node->TryGetStringField(TEXT("vis"), Vis);
	const bool bButton = W->IsA<UButton>();
	ESlateVisibility V = ESlateVisibility::Visible;
	if (Vis == TEXT("collapsed")) { V = ESlateVisibility::Collapsed; }
	else if (Vis == TEXT("hidden")) { V = ESlateVisibility::Hidden; }
	else if (bHud || !bButton) { V = bButton ? ESlateVisibility::Visible : ESlateVisibility::SelfHitTestInvisible; }
	if (bHud && V == ESlateVisibility::Visible) { V = ESlateVisibility::HitTestInvisible; }
	W->SetVisibility(V);
	bool bEnabled = true;
	Node->TryGetBoolField(TEXT("en"), bEnabled);
	W->SetIsEnabled(bEnabled);
}

void USlimeCubeUiSubsystem::ApplySlot(UWidget* Child, const TSharedPtr<FJsonObject>& S)
{
	if (!S.IsValid() || !Child->Slot) { return; }
	if (UCanvasPanelSlot* C = Cast<UCanvasPanelSlot>(Child->Slot))
	{
		const FVector2D Min = Vec2(S, TEXT("amin")), Max = Vec2(S, TEXT("amax"));
		C->SetAnchors(FAnchors(Min.X, Min.Y, Max.X, Max.Y));
		C->SetOffsets(Margin(S, TEXT("off")));
		bool bAuto = false;
		S->TryGetBoolField(TEXT("stc"), bAuto);
		C->SetAutoSize(bAuto);
		C->SetAlignment(Vec2(S, TEXT("al")));
		C->SetZOrder(int32(Num(S, TEXT("z"), 0)));
		return;
	}
	FString H, Vv;
	S->TryGetStringField(TEXT("h"), H);
	S->TryGetStringField(TEXT("v"), Vv);
	const FMargin Pad = Margin(S, TEXT("pad"));
	if (UOverlaySlot* O = Cast<UOverlaySlot>(Child->Slot))
	{
		O->SetHorizontalAlignment(HAlign(H)); O->SetVerticalAlignment(VAlign(Vv)); O->SetPadding(Pad);
	}
	else if (UButtonSlot* B = Cast<UButtonSlot>(Child->Slot))
	{
		B->SetHorizontalAlignment(HAlign(H)); B->SetVerticalAlignment(VAlign(Vv)); B->SetPadding(Pad);
	}
	else
	{
		FSlateChildSize Size(ESlateSizeRule::Automatic);
		double Dist = 0.0;
		if (S->TryGetNumberField(TEXT("dist"), Dist)) { Size = FSlateChildSize(ESlateSizeRule::Fill); Size.Value = float(Dist); }
		if (UHorizontalBoxSlot* HS = Cast<UHorizontalBoxSlot>(Child->Slot))
		{
			HS->SetHorizontalAlignment(HAlign(H)); HS->SetVerticalAlignment(VAlign(Vv)); HS->SetPadding(Pad); HS->SetSize(Size);
		}
		else if (UVerticalBoxSlot* VS = Cast<UVerticalBoxSlot>(Child->Slot))
		{
			VS->SetHorizontalAlignment(HAlign(H)); VS->SetVerticalAlignment(VAlign(Vv)); VS->SetPadding(Pad); VS->SetSize(Size);
		}
	}
}

UWidget* USlimeCubeUiSubsystem::Build(APlayerController* PC, FPlayerUi& Ui, const TSharedPtr<FJsonObject>& Node, bool bHud)
{
	const int32 Id = int32(Num(Node, TEXT("id"), 0));
	FString K;
	Node->TryGetStringField(TEXT("k"), K);
	FString Orient;
	Node->TryGetStringField(TEXT("orient"), Orient);
	const FString Kind = K == TEXT("stack") ? K + Orient : K;

	UWidget* W = nullptr;
	if (TWeakObjectPtr<UWidget>* Old = Ui.Widgets.Find(Id); Old && Old->IsValid() && Ui.Kinds.FindRef(Id) == Kind)
	{
		W = Old->Get();
	}
	const bool bTextButton = K.StartsWith(TEXT("button_"));
	if (!W)
	{
		if (K == TEXT("canvas")) { W = NewObject<UCanvasPanel>(PC); }
		else if (K == TEXT("overlay")) { W = NewObject<UOverlay>(PC); }
		else if (K == TEXT("stack")) { W = Orient == TEXT("h") ? (UWidget*)NewObject<UHorizontalBox>(PC) : (UWidget*)NewObject<UVerticalBox>(PC); }
		else if (K == TEXT("button") || bTextButton)
		{
			UButton* B = NewObject<UButton>(PC);
			USlimeCubeUiButtonRelay* R = NewObject<USlimeCubeUiButtonRelay>(this);
			R->WidgetId = Id;
			R->Player = PC;
			KeepAlive.Add(R);
			B->OnClicked.AddDynamic(R, &USlimeCubeUiButtonRelay::OnClicked);
			if (bTextButton)
			{
				UTextBlock* T = NewObject<UTextBlock>(PC);
				B->AddChild(T);
			}
			W = B;
		}
		else if (K == TEXT("text")) { W = NewObject<UTextBlock>(PC); }
		else if (K == TEXT("color") || K == TEXT("texture") || K == TEXT("material")) { W = NewObject<UImage>(PC); }
		else { W = NewObject<UCanvasPanel>(PC); }   // unknown kind: an empty panel keeps the tree in shape
		Ui.Widgets.Add(Id, W);
		Ui.Kinds.Add(Id, Kind);
	}
	ApplyCommon(W, Node, bHud);

	if (UTextBlock* T = Cast<UTextBlock>(W))
	{
		FString Text;
		Node->TryGetStringField(TEXT("text"), Text);
		T->SetText(FText::FromString(Text));
		T->SetColorAndOpacity(FSlateColor(Color(Node, TEXT("color"), Num(Node, TEXT("op"), 1.0))));
		const double Size = Num(Node, TEXT("size"), 0.0);
		FSlateFontInfo Font = T->GetFont();
		Font.Size = Size > 0.0 ? FontPoints(Size) : 18.f;
		Font.TypefaceFontName = TEXT("Bold");
		T->SetFont(Font);
		FString Just;
		Node->TryGetStringField(TEXT("just"), Just);
		T->SetJustification(Just == TEXT("center") ? ETextJustify::Center : Just == TEXT("right") ? ETextJustify::Right : ETextJustify::Left);
		FString Ovf;
		Node->TryGetStringField(TEXT("ovf"), Ovf);
		T->SetTextOverflowPolicy(Ovf == TEXT("ellipsis") ? ETextOverflowPolicy::Ellipsis : ETextOverflowPolicy::Clip);
		bool bWrap = false;
		Node->TryGetBoolField(TEXT("wrap"), bWrap);
		T->SetAutoWrapText(bWrap);
		T->SetWrapTextAt(float(FMath::Max(0.0, Num(Node, TEXT("wrapw"), 0.0))));
		const TArray<TSharedPtr<FJsonValue>>* Sh = nullptr;
		if (Node->TryGetArrayField(TEXT("shoff"), Sh) && Sh->Num() >= 2)
		{
			T->SetShadowOffset(FVector2D((*Sh)[0]->AsNumber(), (*Sh)[1]->AsNumber()));
			T->SetShadowColorAndOpacity(Color(Node, TEXT("shcolor"), Num(Node, TEXT("shop"), 1.0)));
		}
		else
		{
			T->SetShadowColorAndOpacity(FLinearColor::Transparent);
		}
	}
	else if (UImage* I = Cast<UImage>(W))
	{
		const FVector2D Size = Vec2(Node, TEXT("size"), FVector2D(32, 32));
		if (K == TEXT("color"))
		{
			FSlateColorBrush ColorBrush(FLinearColor::White);
			ColorBrush.ImageSize = FVector2f(Size);
			I->SetBrush(ColorBrush);
			I->SetColorAndOpacity(Color(Node, TEXT("color"), Num(Node, TEXT("op"), 1.0)));
		}
		else
		{
			FString Key;
			Node->TryGetStringField(K == TEXT("texture") ? TEXT("img") : TEXT("mat"), Key);
			UObject* Res = nullptr;
			if (Key.StartsWith(TEXT("runtime:"))) { Res = RuntimeMaterials.FindRef(Key).Get(); }
			else if (!Key.IsEmpty()) { Res = LoadObject<UObject>(nullptr, *Key); }
			if (UTexture2D* Tex = Cast<UTexture2D>(Res)) { I->SetBrushFromTexture(Tex); }
			else if (UMaterialInterface* Mat = Cast<UMaterialInterface>(Res)) { I->SetBrushFromMaterial(Mat); }
			I->SetColorAndOpacity(Color(Node, TEXT("tint"), 1.0));
			bool bTileH = false, bTileV = false;
			Node->TryGetBoolField(TEXT("tileh"), bTileH);
			Node->TryGetBoolField(TEXT("tilev"), bTileV);
			FSlateBrush Brush = I->GetBrush();
			Brush.Tiling = bTileH && bTileV ? ESlateBrushTileType::Both : bTileH ? ESlateBrushTileType::Horizontal
				: bTileV ? ESlateBrushTileType::Vertical : ESlateBrushTileType::NoTile;
			Brush.ImageSize = FVector2f(Size);
			I->SetBrush(Brush);
		}
		// UE6: UImage::SetDesiredSizeOverride only reaches an SImage that already exists (it is not stored), so on the
		// first build the size has to live in the brush (ImageSize above); the override keeps later updates in step
		I->SetDesiredSizeOverride(Size);
	}
	else if (UButton* B = Cast<UButton>(W))
	{
		B->SetStyle(ButtonStyle(K));
		if (bTextButton)
		{
			FString Text;
			Node->TryGetStringField(TEXT("text"), Text);
			if (UTextBlock* Label = Cast<UTextBlock>(B->GetContent()))
			{
				// Fortnite's text buttons: bold capitals in dark ink on a rounded plate
				Label->SetText(FText::FromString(Text.ToUpper()));
				FSlateFontInfo Font = Label->GetFont();
				Font.TypefaceFontName = TEXT("Bold");
				Font.Size = FontPoints(K == TEXT("button_loud") ? 34.0 : 28.0);
				Label->SetFont(Font);
				Label->SetJustification(ETextJustify::Center);
				Label->SetColorAndOpacity(FSlateColor(FLinearColor::FromSRGBColor(FColor(20, 14, 40))));
			}
		}
	}

	// children: rebuilt in order every time (the widgets themselves are reused by id)
	const TArray<TSharedPtr<FJsonValue>>* Children = nullptr;
	if (Node->TryGetArrayField(TEXT("c"), Children))
	{
		if (UPanelWidget* P = Cast<UPanelWidget>(W))
		{
			if (!(Cast<UButton>(W) && bTextButton))
			{
				TArray<TPair<UWidget*, TSharedPtr<FJsonObject>>> Built;
				for (const TSharedPtr<FJsonValue>& V : *Children)
				{
					const TSharedPtr<FJsonObject>* CO = nullptr;
					if (!V->TryGetObject(CO)) { continue; }
					if (UWidget* Child = Build(PC, Ui, *CO, bHud)) { Built.Emplace(Child, *CO); }
				}
				// Re-adding the same children would throw away Slate's hover and pressed state (a hovered card would
				// never be told it is no longer hovered), so the panel is rebuilt only when its children changed
				bool bSame = P->GetChildrenCount() == Built.Num();
				for (int32 i = 0; bSame && i < Built.Num(); ++i) { bSame = P->GetChildAt(i) == Built[i].Key; }
				if (!bSame)
				{
					P->ClearChildren();
					for (const auto& It : Built)
					{
						It.Key->RemoveFromParent();
						P->AddChild(It.Key);
					}
				}
				for (const auto& It : Built)
				{
					const TSharedPtr<FJsonObject>* SO = nullptr;
					if (It.Value->TryGetObjectField(TEXT("s"), SO)) { ApplySlot(It.Key, *SO); }
				}
			}
		}
	}
	return W;
}

bool USlimeCubeUiSubsystem::SetRoot(APlayerController* PC, int32 RootId, int32 ZOrder, int32 InputMode, const FString& TreeJson)
{
	if (!PC) { return false; }
	TSharedPtr<FJsonObject> Tree;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(TreeJson);
	if (!FJsonSerializer::Deserialize(Reader, Tree) || !Tree.IsValid()) { return false; }
	if (CVarSlimeCubeUiDump.GetValueOnGameThread())
	{
		// debugging aid: the last tree of each root, as Verse sent it
		FFileHelper::SaveStringToFile(TreeJson, *FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("UiDump"), FString::Printf(TEXT("root_%d.json"), RootId)));
	}
	FPlayerUi& Ui = UiOf(PC);
	UWidget* Root = Build(PC, Ui, Tree, InputMode == 0);
	if (!Root) { return false; }
	UGameViewportClient* VC = PC->GetWorld() ? PC->GetWorld()->GetGameViewport() : nullptr;
	ULocalPlayer* LP = PC->GetLocalPlayer();
	FRoot& R = Ui.Roots.FindOrAdd(RootId);
	if (R.Widget.Get() != Root || !R.Slate.IsValid())
	{
		if (VC && R.Slate.IsValid()) { VC->RemoveViewportWidgetForPlayer(LP, R.Slate.ToSharedRef()); }
		if (UObject* OldRoot = R.Widget.Get()) { KeepAlive.Remove(OldRoot); }
		R.Widget = Root;
		KeepAlive.AddUnique(Root);
		R.Slate = Root->TakeWidget();
		if (VC && LP) { VC->AddViewportWidgetForPlayer(LP, R.Slate.ToSharedRef(), ZOrder); }
	}
	R.InputMode = InputMode;
	UpdateInputMode(PC, Ui);
	return true;
}

bool USlimeCubeUiSubsystem::RemoveRoot(APlayerController* PC, int32 RootId)
{
	if (!PC) { return false; }
	FPlayerUi& Ui = UiOf(PC);
	FRoot R;
	if (!Ui.Roots.RemoveAndCopyValue(RootId, R)) { return false; }
	UGameViewportClient* VC = PC->GetWorld() ? PC->GetWorld()->GetGameViewport() : nullptr;
	if (VC && R.Slate.IsValid()) { VC->RemoveViewportWidgetForPlayer(PC->GetLocalPlayer(), R.Slate.ToSharedRef()); }
	if (UObject* W = R.Widget.Get()) { KeepAlive.Remove(W); }
	UpdateInputMode(PC, Ui);
	return true;
}

bool USlimeCubeUiSubsystem::SetFocus(APlayerController* PC, int32 WidgetId)
{
	FPlayerUi& Ui = UiOf(PC);
	if (UWidget* W = Ui.Widgets.FindRef(WidgetId).Get())
	{
		W->SetKeyboardFocus();
		return true;
	}
	return false;
}

void USlimeCubeUiSubsystem::UpdateInputMode(APlayerController* PC, FPlayerUi& Ui)
{
	bool bMenu = false;
	for (const auto& R : Ui.Roots) { bMenu |= R.Value.InputMode != 0; }
	if (bMenu)
	{
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);
		PC->SetShowMouseCursor(true);
	}
	else
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(false);
	}
}
