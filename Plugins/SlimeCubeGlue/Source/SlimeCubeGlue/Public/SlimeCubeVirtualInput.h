#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Subsystems/WorldSubsystem.h"
#include "SlimeCubeVirtualInput.generated.h"

class APlayerController;
class FSlimeCubeInputBlocker;
class SSlimeCubeMcpCursor;
class SSlimeCubeMcpIndicator;
class SWidget;
class SWindow;

/** Project Settings > Plugins > Slime Cube MCP Input. */
UCLASS(config = Game, defaultconfig, meta = (DisplayName = "Slime Cube MCP Input"))
class SLIMECUBEGLUE_API USlimeCubeVirtualInputSettings : public UDeveloperSettings
{
	GENERATED_BODY()
public:
	/** While MCP is operating the game, the person's own mouse, keyboard and gamepad do nothing in the game window
	 *  (the editor still takes them). Off: both act at once. */
	UPROPERTY(config, EditAnywhere, Category = "MCP", meta = (DisplayName = "Block User Input While MCP Is Operating"))
	bool bBlockUserInputWhileOperating = true;

	/** Shows the "operated by MCP" sign (a blinking red dot, like a recording sign) at the top right of the game while MCP is operating. */
	UPROPERTY(config, EditAnywhere, Category = "MCP", meta = (DisplayName = "Show Operating Indicator"))
	bool bShowIndicator = true;

	/** MCP counts as operating while something is held or moving, and for this many seconds after its last input. */
	UPROPERTY(config, EditAnywhere, Category = "MCP", meta = (DisplayName = "Quiet Seconds Before Operation Ends", ClampMin = "0.2", ClampMax = "60"))
	float IdleSeconds = 2.0f;

	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }
};

/**
 * Virtual input for the running game (Play In Editor or a game build), so tools (MCP) can play like a person:
 *  - mouse: a virtual cursor drawn on the game viewport (an arrow with a small "M" badge at its lower right, so it is
 *    never mistaken for the real one). Moves, button presses and the wheel go to the game window only, as Slate pointer
 *    events: UMG hover, press and click work as with a real mouse, and the editor never receives them
 *  - keys and gamepad: fed to the first local player controller (APlayerController::InputKey, simulated events), so
 *    Enhanced Input sees them whatever window has focus. Holds and stick tilts last a given time (ticked here)
 *  - mouse look: mouse X / Y axis input for a given time
 * All functions find the game world themselves (the PIE world in the editor). Positions are 0..1 across the viewport.
 */
UCLASS()
class SLIMECUBEGLUE_API USlimeCubeVirtualInput : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	/** Moves the virtual cursor to (X, Y), 0..1 across the game viewport (shows it if hidden). */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|VirtualInput")
	static bool MouseMoveTo(float X, float Y);

	/** Moves the virtual cursor to (X, Y) over Seconds in small steps (hover effects along the way). */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|VirtualInput")
	static bool MouseGlideTo(float X, float Y, float Seconds);

	/** Presses (bDown) or releases a mouse button at the virtual cursor: Left, Right or Middle. */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|VirtualInput")
	static bool MouseButton(const FString& Button, bool bDown);

	/** A click: press now, release on a later frame. */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|VirtualInput")
	static bool MouseClick(const FString& Button);

	/** Turns the wheel at the virtual cursor (positive = away from the user). */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|VirtualInput")
	static bool MouseWheel(float Delta);

	/** Mouse-look input: DX, DY per second (mouse units) for Seconds, to the player controller. */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|VirtualInput")
	static bool MouseLook(float DX, float DY, float Seconds);

	/** Hides the virtual cursor (it shows again on the next move). */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|VirtualInput")
	static bool HideCursor();

	/** Presses a key or gamepad button (an FKey name: SpaceBar, W, Escape, Gamepad_FaceButton_Bottom ...) for HoldSeconds (0 = one frame). */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|VirtualInput")
	static bool PressKey(const FString& Key, float HoldSeconds);

	/** Holds an analog axis key (Gamepad_LeftX, Gamepad_RightTriggerAxis ...) at Value for Seconds. */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|VirtualInput")
	static bool SetAxis(const FString& Key, float Value, float Seconds);

	/** Tilts a gamepad stick (Left or Right) to (X, Y), -1..1 with Y up, for Seconds. */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|VirtualInput")
	static bool SetStick(const FString& Stick, float X, float Y, float Seconds);

	/** Lets go of everything that is held. */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|VirtualInput")
	static bool ReleaseAll();

	/** JSON: whether a game is running, whether MCP is operating, the cursor position, and what is held. */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|VirtualInput")
	static FString GetState();

	/** Debug: queues a command for the game's Verse side (ue6_boot_component reads them with TakeDebugCommand), e.g.
	 *  "goal" (moves player 1 onto the crystal of the map being played), "fall", "start". */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|VirtualInput")
	static void SendDebugCommand(const FString& Command);
	/** The oldest queued debug command (removed), or empty. */
	static FString TakeDebugCommand();

	/** Where player 1's body is (UE world space, cm), as the game reports it to the camera rig. False if not known. */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|VirtualInput")
	static bool GetPlayerPosition(FVector& Position);

	/** Ends the MCP operation now (lets go of everything, hides the cursor and the indicator, gives input back). */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|VirtualInput")
	static bool EndOperation();

	/** True while MCP is operating (something held or moving, or less than IdleSeconds since its last input). */
	bool IsOperating() const;
	/** The Slate user index of the virtual mouse (its events are never blocked). */
	static int32 VirtualSlateUser();
	/** The game's window (input to it is blocked while operating). */
	TSharedPtr<SWindow> GameWindow() const;

	// UTickableWorldSubsystem
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(USlimeCubeVirtualInput, STATGROUP_Tickables); }
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}
	virtual void Deinitialize() override;

private:
	static USlimeCubeVirtualInput* Get();
	APlayerController* Player() const;

	bool MoveTo(const FVector2D& Normalized);
	bool SendButton(const FKey& Button, bool bDown);
	bool Feed(const FKey& Key, EInputEvent Event, float Amount);
	void EnsureCursor();

	struct FHold
	{
		FKey Key;
		float Value = 1.f;
		float Remaining = 0.f;
		bool bAxis = false;
		bool bPressed = false;
	};
	TArray<FHold> Holds;

	struct FGlide
	{
		FVector2D From, To;
		float Duration = 0.f, Elapsed = 0.f;
	};
	TOptional<FGlide> Glide;
	TArray<TPair<FKey, float>> PendingRelease;   // mouse buttons to release after the given seconds (MouseClick)
	FVector2D Look = FVector2D::ZeroVector;
	float LookRemaining = 0.f;

	FVector2D Cursor = FVector2D(0.5, 0.5);   // 0..1
	TSet<FKey> MouseDown;
	TSharedPtr<SSlimeCubeMcpCursor> CursorWidget;
	TSharedPtr<SWidget> CursorLayer;
	TSharedPtr<SSlimeCubeMcpIndicator> Indicator;
	TSharedPtr<FSlimeCubeInputBlocker> Blocker;
	double LastActivity = -1000.0;
	bool bWasOperating = false;

	void MarkActive();
	void SetBlocking(bool bOn);
};
