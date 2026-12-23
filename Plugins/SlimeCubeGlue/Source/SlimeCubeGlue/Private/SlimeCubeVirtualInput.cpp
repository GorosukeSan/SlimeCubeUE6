#include "SlimeCubeVirtualInput.h"
#include "SlimeCubeRig.h"
#include "EngineUtils.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Fonts/SlateFontInfo.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateUser.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "InputKeyEventArgs.h"
#include "Rendering/DrawElements.h"
#include "Slate/SceneViewport.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"

/** The MCP cursor: an arrow with a small "M" badge at its lower right. Paints over the whole game viewport, never hit. */
class SSlimeCubeMcpCursor : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSlimeCubeMcpCursor) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&) { SetVisibility(EVisibility::HitTestInvisible); }

	FVector2D Normalized = FVector2D(0.5, 0.5);
	bool bShown = false;
	bool bPressed = false;

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out,
		int32 Layer, const FWidgetStyle&, bool) const override
	{
		if (!bShown) { return Layer; }
		const FVector2f Tip = FVector2f(Normalized * Geo.GetLocalSize());
		const float S = 1.4f;   // slate units; the viewport's DPI scale is on top
		auto P = [&](float X, float Y) { return Tip + FVector2f(X, Y) * S; };

		// the arrow: a filled white shape (two triangles for the head, two for the tail) with a dark outline
		const FSlateBrush* White = FCoreStyle::Get().GetBrush("GenericWhiteBox");
		const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*White);
		const FColor Fill = bPressed ? FColor(255, 214, 64) : FColor::White;
		TArray<FSlateVertex> Verts;
		TArray<SlateIndex> Idx;
		auto Add = [&](const FVector2f& L)
		{
			const FVector2f A = FVector2f(Geo.LocalToAbsolute(FVector2D(L)));
			Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(FSlateRenderTransform(), A, FVector2f(0, 0), Fill));
			return SlateIndex(Verts.Num() - 1);
		};
		const SlateIndex A0 = Add(P(0, 0)), A1 = Add(P(0, 17)), A2 = Add(P(12, 12)), A3 = Add(P(4.5f, 12.8f));
		const SlateIndex T0 = Add(P(4.2f, 12.2f)), T1 = Add(P(7.2f, 11.8f)), T2 = Add(P(10.2f, 18.6f)), T3 = Add(P(7.6f, 19.8f));
		Idx.Append({A0, A1, A3, A0, A3, A2, T0, T1, T2, T0, T2, T3});
		FSlateDrawElement::MakeCustomVerts(Out, Layer, Handle, Verts, Idx, nullptr, 0, 0);

		const TArray<FVector2f> Outline = {P(0, 0), P(0, 17), P(4.5f, 12.8f), P(7.6f, 19.8f), P(10.2f, 18.6f), P(7.2f, 11.8f), P(12, 12), P(0, 0)};
		FSlateDrawElement::MakeLines(Out, Layer + 1, Geo.ToPaintGeometry(), Outline, ESlateDrawEffect::None, FLinearColor(0.05f, 0.05f, 0.08f), true, 1.5f);

		// the badge: a small orange rounded box with "M" at the lower right of the arrow
		const FVector2f BadgePos = P(11, 15);
		const FVector2f BadgeSize = FVector2f(13, 13) * S;
		FSlateDrawElement::MakeBox(Out, Layer + 2, Geo.ToPaintGeometry(FVector2D(BadgeSize), FSlateLayoutTransform(FVector2D(BadgePos))),
			FCoreStyle::Get().GetBrush("GenericWhiteBox"), ESlateDrawEffect::None, FLinearColor::FromSRGBColor(FColor(255, 120, 40)));
		FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", 9);
		FSlateDrawElement::MakeText(Out, Layer + 3,
			Geo.ToPaintGeometry(FVector2D(BadgeSize), FSlateLayoutTransform(FVector2D(BadgePos + FVector2f(2.4f, -0.5f) * S))),
			FString(TEXT("M")), Font, ESlateDrawEffect::None, FLinearColor::White);
		return Layer + 3;
	}
};

/** The "operated by MCP" sign at the top right of the game, like a recording sign: a blinking red dot and the words on a dark plate. */
class SSlimeCubeMcpIndicator : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSlimeCubeMcpIndicator) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&) { SetVisibility(EVisibility::HitTestInvisible); }

	bool bShown = false;
	bool bBlocking = false;

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out,
		int32 Layer, const FWidgetStyle&, bool) const override
	{
		if (!bShown) { return Layer; }
		const FVector2f Size(bBlocking ? 250.f : 190.f, bBlocking ? 58.f : 40.f);
		const FVector2f Pos(float(Geo.GetLocalSize().X) - Size.X - 24.f, 24.f);
		const FSlateBrush* White = FCoreStyle::Get().GetBrush("GenericWhiteBox");
		FSlateDrawElement::MakeBox(Out, Layer, Geo.ToPaintGeometry(FVector2D(Size), FSlateLayoutTransform(FVector2D(Pos))),
			White, ESlateDrawEffect::None, FLinearColor(0.02f, 0.02f, 0.03f, 0.72f));
		// the dot blinks once a second
		const double T = FPlatformTime::Seconds();
		const float Blink = FMath::Fmod(T, 1.0) < 0.6 ? 1.f : 0.25f;
		const FVector2f Dot(12.f, 12.f);
		const FVector2f DotPos = Pos + FVector2f(14.f, 14.f);
		static const FSlateRoundedBoxBrush Round(FLinearColor::White, 6.f);
		FSlateDrawElement::MakeBox(Out, Layer + 1, Geo.ToPaintGeometry(FVector2D(Dot), FSlateLayoutTransform(FVector2D(DotPos))),
			&Round, ESlateDrawEffect::None, FLinearColor(1.f, 0.12f, 0.1f, Blink));
		const FSlateFontInfo Big = FCoreStyle::GetDefaultFontStyle("Bold", 13);
		FSlateDrawElement::MakeText(Out, Layer + 1, Geo.ToPaintGeometry(FVector2D(Size), FSlateLayoutTransform(FVector2D(Pos + FVector2f(34.f, 8.f)))),
			FString(TEXT("MCP\u64cd\u4f5c\u4e2d")), Big, ESlateDrawEffect::None, FLinearColor::White);
		if (bBlocking)
		{
			const FSlateFontInfo Small = FCoreStyle::GetDefaultFontStyle("Regular", 9);
			FSlateDrawElement::MakeText(Out, Layer + 1, Geo.ToPaintGeometry(FVector2D(Size), FSlateLayoutTransform(FVector2D(Pos + FVector2f(34.f, 33.f)))),
				FString(TEXT("\u30e6\u30fc\u30b6\u30fc\u306e\u5165\u529b\u306f\u7121\u52b9")), Small, ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, 0.75f));
		}
		return Layer + 1;
	}
};

/**
 * While MCP is operating (and the project setting asks for it), eats the person's own input to the game window:
 * mouse events over the game window, keys while the game window is the active one, and every gamepad event.
 * The virtual mouse is not affected (it is routed straight to the window, past this), nor are the keys and gamepad
 * input MCP feeds to the player controller. Key and button releases always pass, so nothing stays stuck.
 */
class FSlimeCubeInputBlocker : public IInputProcessor
{
public:
	TWeakObjectPtr<USlimeCubeVirtualInput> Owner;

	virtual void Tick(const float, FSlateApplication&, TSharedRef<ICursor>) override {}
	virtual const TCHAR* GetDebugName() const override { return TEXT("SlimeCubeMcpInputBlocker"); }

	virtual bool HandleKeyDownEvent(FSlateApplication& S, const FKeyEvent& E) override { return E.GetKey().IsGamepadKey() ? Live() : GameActive(S); }
	virtual bool HandleAnalogInputEvent(FSlateApplication& S, const FAnalogInputEvent& E) override { return Live(); }
	virtual bool HandleMouseMoveEvent(FSlateApplication& S, const FPointerEvent& E) override { return OverGame(S, E); }
	virtual bool HandleMouseButtonDownEvent(FSlateApplication& S, const FPointerEvent& E) override { return OverGame(S, E); }
	virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& S, const FPointerEvent& E) override { return OverGame(S, E); }
	virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication& S, const FPointerEvent& E, const FPointerEvent*) override { return OverGame(S, E); }

private:
	bool Live() const { return Owner.IsValid() && Owner->IsOperating(); }

	bool GameActive(FSlateApplication& S) const
	{
		if (!Live()) { return false; }
		TSharedPtr<SWindow> Game = Owner->GameWindow();
		return Game.IsValid() && S.GetActiveTopLevelWindow() == Game;
	}

	bool OverGame(FSlateApplication& S, const FPointerEvent& E) const
	{
		if (!Live() || E.GetUserIndex() == USlimeCubeVirtualInput::VirtualSlateUser()) { return false; }
		TSharedPtr<SWindow> Game = Owner->GameWindow();
		if (!Game.IsValid()) { return false; }
		const FWidgetPath Path = S.LocateWindowUnderMouse(E.GetScreenSpacePosition(), S.GetInteractiveTopLevelWindows(), false, E.GetUserIndex());
		return Path.IsValid() && Path.GetWindow() == Game;
	}
};

namespace SlimeCubeVirtualInputPrivate
{
	// Slate user that carries the virtual mouse, so the real mouse moving over the window does not fight it
	constexpr int32 VirtualUser = 7;
	TSharedPtr<FSlateVirtualUserHandle> UserHandle;

	int32 SlateUserIndex()
	{
		if (!FSlateApplication::IsInitialized()) { return 0; }
		if (!UserHandle.IsValid()) { UserHandle = FSlateApplication::Get().FindOrCreateVirtualUser(VirtualUser); }
		return UserHandle->GetUserIndex();
	}

	FKey ButtonKey(const FString& Name)
	{
		if (Name.Equals(TEXT("Right"), ESearchCase::IgnoreCase)) { return EKeys::RightMouseButton; }
		if (Name.Equals(TEXT("Middle"), ESearchCase::IgnoreCase)) { return EKeys::MiddleMouseButton; }
		return EKeys::LeftMouseButton;
	}
}
using namespace SlimeCubeVirtualInputPrivate;

USlimeCubeVirtualInput* USlimeCubeVirtualInput::Get()
{
	if (!GEngine) { return nullptr; }
	for (const FWorldContext& C : GEngine->GetWorldContexts())
	{
		UWorld* W = C.World();
		if (W && (C.WorldType == EWorldType::PIE || C.WorldType == EWorldType::Game) && W->GetGameViewport())
		{
			return W->GetSubsystem<USlimeCubeVirtualInput>();
		}
	}
	return nullptr;
}

APlayerController* USlimeCubeVirtualInput::Player() const
{
	return GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
}

void USlimeCubeVirtualInput::EnsureCursor()
{
	UGameViewportClient* VC = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (!VC || CursorLayer.IsValid()) { return; }
	CursorWidget = SNew(SSlimeCubeMcpCursor);
	CursorLayer = CursorWidget;
	VC->AddViewportWidgetContent(CursorLayer.ToSharedRef(), 100000);
	Indicator = SNew(SSlimeCubeMcpIndicator);
	VC->AddViewportWidgetContent(Indicator.ToSharedRef(), 100001);
}

int32 USlimeCubeVirtualInput::VirtualSlateUser()
{
	return SlateUserIndex();
}

TSharedPtr<SWindow> USlimeCubeVirtualInput::GameWindow() const
{
	UGameViewportClient* VC = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	TSharedPtr<SViewport> ViewportWidget = VC ? VC->GetGameViewportWidget() : nullptr;
	return ViewportWidget.IsValid() && FSlateApplication::IsInitialized()
		? FSlateApplication::Get().FindWidgetWindow(ViewportWidget.ToSharedRef()) : nullptr;
}

void USlimeCubeVirtualInput::MarkActive()
{
	LastActivity = FPlatformTime::Seconds();
	EnsureCursor();
}

bool USlimeCubeVirtualInput::IsOperating() const
{
	const float Idle = GetDefault<USlimeCubeVirtualInputSettings>()->IdleSeconds;
	return Holds.Num() > 0 || Glide.IsSet() || LookRemaining > 0.f || MouseDown.Num() > 0
		|| FPlatformTime::Seconds() - LastActivity < Idle;
}

void USlimeCubeVirtualInput::SetBlocking(bool bOn)
{
	if (!FSlateApplication::IsInitialized()) { return; }
	if (bOn && !Blocker.IsValid())
	{
		Blocker = MakeShared<FSlimeCubeInputBlocker>();
		Blocker->Owner = this;
		FSlateApplication::Get().RegisterInputPreProcessor(Blocker, 0);
	}
	else if (!bOn && Blocker.IsValid())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(Blocker);
		Blocker.Reset();
	}
}

void USlimeCubeVirtualInput::Deinitialize()
{
	if (UGameViewportClient* VC = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
	{
		if (CursorLayer.IsValid()) { VC->RemoveViewportWidgetContent(CursorLayer.ToSharedRef()); }
		if (Indicator.IsValid()) { VC->RemoveViewportWidgetContent(Indicator.ToSharedRef()); }
	}
	SetBlocking(false);
	Indicator.Reset();
	CursorLayer.Reset();
	CursorWidget.Reset();
	Super::Deinitialize();
}

bool USlimeCubeVirtualInput::MoveTo(const FVector2D& Normalized)
{
	UGameViewportClient* VC = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	TSharedPtr<SViewport> ViewportWidget = VC ? VC->GetGameViewportWidget() : nullptr;
	if (!ViewportWidget.IsValid() || !FSlateApplication::IsInitialized()) { return false; }
	EnsureCursor();
	const FVector2D Clamped(FMath::Clamp(Normalized.X, 0.0, 1.0), FMath::Clamp(Normalized.Y, 0.0, 1.0));
	const FGeometry& Geo = ViewportWidget->GetCachedGeometry();
	const FVector2D Last = Geo.LocalToAbsolute(Cursor * Geo.GetLocalSize());
	const FVector2D Now = Geo.LocalToAbsolute(Clamped * Geo.GetLocalSize());
	Cursor = Clamped;
	if (CursorWidget.IsValid()) { CursorWidget->Normalized = Cursor; CursorWidget->bShown = true; }

	FSlateApplication& S = FSlateApplication::Get();
	TSharedPtr<SWindow> Window = S.FindWidgetWindow(ViewportWidget.ToSharedRef());
	if (!Window.IsValid()) { return false; }
	const int32 User = SlateUserIndex();
	const FWidgetPath Path = S.LocateWindowUnderMouse(Now, {Window.ToSharedRef()}, false, User);
	const FPointerEvent Event(User, FSlateApplicationBase::CursorPointerIndex, Now, Last, MouseDown, EKeys::Invalid, 0.f, FModifierKeysState());
	S.RoutePointerMoveEvent(Path, Event, false);
	return true;
}

bool USlimeCubeVirtualInput::SendButton(const FKey& Button, bool bDown)
{
	// a press lands where the glide was going: the glide runs on game time, so in a slow frame it can still be on its
	// way when the press comes, and the press would miss the button (and go to the game as a click)
	if (Glide.IsSet())
	{
		const FVector2D To = Glide->To;
		Glide.Reset();
		MoveTo(To);
	}
	UGameViewportClient* VC = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	TSharedPtr<SViewport> ViewportWidget = VC ? VC->GetGameViewportWidget() : nullptr;
	if (!ViewportWidget.IsValid() || !FSlateApplication::IsInitialized()) { return false; }
	FSlateApplication& S = FSlateApplication::Get();
	TSharedPtr<SWindow> Window = S.FindWidgetWindow(ViewportWidget.ToSharedRef());
	if (!Window.IsValid()) { return false; }
	const FGeometry& Geo = ViewportWidget->GetCachedGeometry();
	const FVector2D At = Geo.LocalToAbsolute(Cursor * Geo.GetLocalSize());
	if (bDown) { MouseDown.Add(Button); } else { MouseDown.Remove(Button); }
	if (CursorWidget.IsValid()) { CursorWidget->bPressed = MouseDown.Num() > 0; CursorWidget->bShown = true; }
	const int32 User = SlateUserIndex();
	const FWidgetPath Path = S.LocateWindowUnderMouse(At, {Window.ToSharedRef()}, false, User);
	const FPointerEvent Event(User, FSlateApplicationBase::CursorPointerIndex, At, At, MouseDown, Button, 0.f, FModifierKeysState());
	if (bDown) { S.RoutePointerDownEvent(Path, Event); } else { S.RoutePointerUpEvent(Path, Event); }
	return true;
}

bool USlimeCubeVirtualInput::Feed(const FKey& Key, EInputEvent Event, float Amount)
{
	APlayerController* PC = Player();
	if (!PC || !Key.IsValid()) { return false; }
	// UE6 filters controller input by platform user (InputSettings bFilterInputByPlatformUser): an event without the
	// player's user and device (what CreateSimulated makes) is dropped, so the event carries player 1's
	const FPlatformUserId User = PC->GetPlatformUserId();
	const FInputDeviceId Device = IPlatformInputDeviceMapper::Get().GetPrimaryInputDeviceForUser(User);
	UGameViewportClient* VC = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	FInputKeyEventArgs Args(VC ? VC->Viewport : nullptr, Device, User, Key, Event, Amount, false, FPlatformTime::Cycles64());
	if (Event == IE_Axis)
	{
		Args.DeltaTime = GetWorld() ? GetWorld()->GetDeltaSeconds() : 1.f / 60.f;
		Args.NumSamples = 1;
	}
	PC->InputKey(Args);
	return true;
}

void USlimeCubeVirtualInput::Tick(float DeltaTime)
{
	const USlimeCubeVirtualInputSettings* Settings = GetDefault<USlimeCubeVirtualInputSettings>();
	const bool bOperating = IsOperating();
	if (Indicator.IsValid())
	{
		Indicator->bShown = bOperating && Settings->bShowIndicator;
		Indicator->bBlocking = Settings->bBlockUserInputWhileOperating;
	}
	SetBlocking(bOperating && Settings->bBlockUserInputWhileOperating);
	if (bWasOperating && !bOperating && CursorWidget.IsValid()) { CursorWidget->bShown = false; }
	bWasOperating = bOperating;

	// a click is held about as long as a person holds one (releasing on the very next frame raced the game's own
	// handling of the press: a tab click could end up as "pick the focused card")
	for (int32 i = PendingRelease.Num() - 1; i >= 0; --i)
	{
		PendingRelease[i].Value -= DeltaTime;
		if (PendingRelease[i].Value <= 0.f)
		{
			SendButton(PendingRelease[i].Key, false);
			PendingRelease.RemoveAt(i);
		}
	}

	if (Glide.IsSet())
	{
		FGlide& G = Glide.GetValue();
		G.Elapsed += DeltaTime;
		const float T = G.Duration > 0.f ? FMath::Clamp(G.Elapsed / G.Duration, 0.f, 1.f) : 1.f;
		MoveTo(FMath::Lerp(G.From, G.To, FMath::InterpEaseInOut(0.f, 1.f, T, 2.f)));
		if (T >= 1.f) { Glide.Reset(); }
	}

	if (LookRemaining > 0.f)
	{
		Feed(EKeys::MouseX, IE_Axis, float(Look.X * DeltaTime));
		Feed(EKeys::MouseY, IE_Axis, float(Look.Y * DeltaTime));
		LookRemaining -= DeltaTime;
	}

	for (int32 i = Holds.Num() - 1; i >= 0; --i)
	{
		FHold& H = Holds[i];
		if (H.bAxis)
		{
			Feed(H.Key, IE_Axis, H.Remaining > 0.f ? H.Value : 0.f);
		}
		else if (!H.bPressed)
		{
			Feed(H.Key, IE_Pressed, 1.f);
			H.bPressed = true;
		}
		if (H.Remaining <= 0.f)
		{
			if (!H.bAxis) { Feed(H.Key, IE_Released, 0.f); }
			Holds.RemoveAt(i);
			continue;
		}
		H.Remaining -= DeltaTime;
	}
}

// ---- static API ----

bool USlimeCubeVirtualInput::MouseMoveTo(float X, float Y)
{
	USlimeCubeVirtualInput* Self = Get();
	if (!Self) { return false; }
	Self->MarkActive();
	Self->Glide.Reset();
	return Self->MoveTo(FVector2D(X, Y));
}

bool USlimeCubeVirtualInput::MouseGlideTo(float X, float Y, float Seconds)
{
	USlimeCubeVirtualInput* Self = Get();
	if (!Self) { return false; }
	Self->MarkActive();
	Self->EnsureCursor();
	Self->Glide = FGlide{Self->Cursor, FVector2D(X, Y), FMath::Max(0.f, Seconds), 0.f};
	return true;
}

bool USlimeCubeVirtualInput::MouseButton(const FString& Button, bool bDown)
{
	USlimeCubeVirtualInput* Self = Get();
	if (!Self) { return false; }
	Self->MarkActive();
	return Self->SendButton(ButtonKey(Button), bDown);
}

bool USlimeCubeVirtualInput::MouseClick(const FString& Button)
{
	USlimeCubeVirtualInput* Self = Get();
	if (!Self) { return false; }
	Self->MarkActive();
	const FKey K = ButtonKey(Button);
	if (!Self->SendButton(K, true)) { return false; }
	Self->PendingRelease.Add(TPair<FKey, float>(K, 0.08f));
	return true;
}

bool USlimeCubeVirtualInput::MouseWheel(float Delta)
{
	USlimeCubeVirtualInput* Self = Get();
	UGameViewportClient* VC = Self && Self->GetWorld() ? Self->GetWorld()->GetGameViewport() : nullptr;
	TSharedPtr<SViewport> ViewportWidget = VC ? VC->GetGameViewportWidget() : nullptr;
	if (!ViewportWidget.IsValid() || !FSlateApplication::IsInitialized()) { return false; }
	Self->MarkActive();
	FSlateApplication& S = FSlateApplication::Get();
	TSharedPtr<SWindow> Window = S.FindWidgetWindow(ViewportWidget.ToSharedRef());
	if (!Window.IsValid()) { return false; }
	const FGeometry& Geo = ViewportWidget->GetCachedGeometry();
	const FVector2D At = Geo.LocalToAbsolute(Self->Cursor * Geo.GetLocalSize());
	const int32 User = SlateUserIndex();
	const FWidgetPath Path = S.LocateWindowUnderMouse(At, {Window.ToSharedRef()}, false, User);
	const FPointerEvent Event(User, FSlateApplicationBase::CursorPointerIndex, At, At, Self->MouseDown, EKeys::Invalid, Delta, FModifierKeysState());
	S.RouteMouseWheelOrGestureEvent(Path, Event, nullptr);
	Self->Feed(EKeys::MouseWheelAxis, IE_Axis, Delta);
	return true;
}

bool USlimeCubeVirtualInput::MouseLook(float DX, float DY, float Seconds)
{
	USlimeCubeVirtualInput* Self = Get();
	if (!Self) { return false; }
	Self->MarkActive();
	Self->Look = FVector2D(DX, DY);
	Self->LookRemaining = FMath::Max(0.f, Seconds);
	return true;
}

bool USlimeCubeVirtualInput::HideCursor()
{
	USlimeCubeVirtualInput* Self = Get();
	if (!Self) { return false; }
	if (Self->CursorWidget.IsValid()) { Self->CursorWidget->bShown = false; }
	return true;
}

bool USlimeCubeVirtualInput::PressKey(const FString& Key, float HoldSeconds)
{
	USlimeCubeVirtualInput* Self = Get();
	const FKey K(*Key);
	if (!Self || !K.IsValid()) { return false; }
	Self->MarkActive();
	Self->Holds.Add(FHold{K, 1.f, FMath::Max(0.f, HoldSeconds), false, false});
	return true;
}

bool USlimeCubeVirtualInput::SetAxis(const FString& Key, float Value, float Seconds)
{
	USlimeCubeVirtualInput* Self = Get();
	const FKey K(*Key);
	if (!Self || !K.IsValid()) { return false; }
	Self->MarkActive();
	Self->Holds.RemoveAll([&](const FHold& H) { return H.Key == K; });
	Self->Holds.Add(FHold{K, Value, FMath::Max(0.f, Seconds), true, false});
	return true;
}

bool USlimeCubeVirtualInput::SetStick(const FString& Stick, float X, float Y, float Seconds)
{
	const bool bRight = Stick.Equals(TEXT("Right"), ESearchCase::IgnoreCase);
	return SetAxis(bRight ? TEXT("Gamepad_RightX") : TEXT("Gamepad_LeftX"), X, Seconds)
		&& SetAxis(bRight ? TEXT("Gamepad_RightY") : TEXT("Gamepad_LeftY"), Y, Seconds);
}

bool USlimeCubeVirtualInput::ReleaseAll()
{
	USlimeCubeVirtualInput* Self = Get();
	if (!Self) { return false; }
	for (FHold& H : Self->Holds) { H.Remaining = 0.f; }
	for (const FKey& K : TArray<FKey>(Self->MouseDown.Array())) { Self->SendButton(K, false); }
	Self->LookRemaining = 0.f;
	return true;
}

FString USlimeCubeVirtualInput::GetState()
{
	USlimeCubeVirtualInput* Self = Get();
	if (!Self) { return TEXT("{\"running\":false}"); }
	TArray<FString> Held;
	for (const FHold& H : Self->Holds)
	{
		Held.Add(FString::Printf(TEXT("{\"key\":\"%s\",\"value\":%.3f,\"seconds\":%.2f}"), *H.Key.ToString(), H.Value, H.Remaining));
	}
	TArray<FString> Buttons;
	for (const FKey& K : Self->MouseDown) { Buttons.Add(FString::Printf(TEXT("\"%s\""), *K.ToString())); }
	return FString::Printf(TEXT("{\"running\":true,\"operating\":%s,\"cursor\":[%.4f,%.4f],\"cursorShown\":%s,\"mouseDown\":[%s],\"held\":[%s]}"),
		Self->IsOperating() ? TEXT("true") : TEXT("false"), Self->Cursor.X, Self->Cursor.Y, Self->CursorWidget.IsValid() && Self->CursorWidget->bShown ? TEXT("true") : TEXT("false"),
		*FString::Join(Buttons, TEXT(",")), *FString::Join(Held, TEXT(",")));
}

bool USlimeCubeVirtualInput::EndOperation()
{
	USlimeCubeVirtualInput* Self = Get();
	if (!Self) { return false; }
	ReleaseAll();
	Self->Glide.Reset();
	Self->LastActivity = -1000.0;
	return true;
}

namespace SlimeCubeVirtualInputPrivate
{
	TArray<FString> DebugCommands;
}

void USlimeCubeVirtualInput::SendDebugCommand(const FString& Command)
{
	DebugCommands.Add(Command);
}

FString USlimeCubeVirtualInput::TakeDebugCommand()
{
	if (DebugCommands.Num() == 0) { return FString(); }
	const FString First = DebugCommands[0];
	DebugCommands.RemoveAt(0);
	return First;
}

bool USlimeCubeVirtualInput::GetPlayerPosition(FVector& Position)
{
	USlimeCubeVirtualInput* Self = Get();
	UWorld* World = Self ? Self->GetWorld() : nullptr;
	if (!World) { return false; }
	for (TActorIterator<ASlimeCubeCameraPawn> It(World); It; ++It)
	{
		if (It->GetTarget(Position)) { return true; }
	}
	return false;
}