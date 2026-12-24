#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "Blueprint/UserWidget.h"
#include "Subsystems/WorldSubsystem.h"
#include "MVVMViewModelBase.h"
#include "InputActionValue.h"
#include "SlimeCubeRig.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UInputMappingContext;
class UInputAction;
class ACameraActor;

/**
 * The player's pawn is only a camera rig and an input reader. The avatar itself is a Scene Graph entity that the
 * Verse game moves; Verse tells this rig where the avatar is (SetCameraTarget) and reads the input values kept here.
 */
UCLASS()
class SLIMECUBEGLUE_API ASlimeCubeCameraPawn : public APawn
{
	GENERATED_BODY()
public:
	ASlimeCubeCameraPawn();

	virtual void PawnClientRestart() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void Tick(float DeltaSeconds) override;

	/** Where the avatar is, in world space. The rig eases toward it. */
	void SetTarget(const FVector& InTarget);
	/** The last avatar position the game reported (world space), and whether there is one. */
	bool GetTarget(FVector& Out) const { Out = Target; return bHasTarget; }

	/** Offsets only the picture, in the camera's own axes (X forward, Y right, Z up; cm) and roll (degrees). Aim and walk direction stay. */
	void SetFeel(const FVector& Offset, float RollDegrees);

	FVector2D GetMove() const { return Move; }
	int32 GetJumpPresses() const { return JumpPresses; }
	bool IsJumpHeld() const { return bJumpHeld; }
	int32 GetDashPresses() const { return DashPresses; }

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USpringArmComponent> Arm;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(EditAnywhere, Category = "Input") TSoftObjectPtr<UInputMappingContext> MappingContext;
	UPROPERTY(EditAnywhere, Category = "Input") TSoftObjectPtr<UInputAction> MoveAction;
	UPROPERTY(EditAnywhere, Category = "Input") TSoftObjectPtr<UInputAction> LookAction;
	UPROPERTY(EditAnywhere, Category = "Input") TSoftObjectPtr<UInputAction> JumpAction;
	UPROPERTY(EditAnywhere, Category = "Input") TSoftObjectPtr<UInputAction> DashAction;

	/** How fast the rig catches up with the avatar (1/s). 0 snaps. */
	UPROPERTY(EditAnywhere, Category = "Camera") float FollowSpeed = 12.f;
	/** Distance from the avatar to the camera when nothing is in the way (cm). */
	UPROPERTY(EditAnywhere, Category = "Camera") float ArmLength = 900.f;
	/** Radius of the camera when looking for walls between it and the avatar (cm). 0 lets it pass through. */
	UPROPERTY(EditAnywhere, Category = "Camera") float WallProbeRadius = 12.f;
	/** How fast the camera moves back out once the wall is gone (1/s). It moves in at once. */
	UPROPERTY(EditAnywhere, Category = "Camera") float ArmRecoverSpeed = 6.f;

private:
	/** How far the camera can go back before a wall: ArmLength when nothing is in the way. */
	float FreeArmLength() const;

	void OnMove(const FInputActionValue& Value);
	void OnMoveEnd(const FInputActionValue& Value);
	void OnLook(const FInputActionValue& Value);
	void OnJumpStart(const FInputActionValue& Value);
	void OnJumpEnd(const FInputActionValue& Value);
	void OnDash(const FInputActionValue& Value);

	FVector2D Move = FVector2D::ZeroVector;
	int32 JumpPresses = 0;
	int32 DashPresses = 0;
	bool bJumpHeld = false;
	bool bHasTarget = false;
	FVector Target = FVector::ZeroVector;
};

UCLASS()
class SLIMECUBEGLUE_API ASlimeCubeGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	ASlimeCubeGameMode();
};

/** Creates the HUD widget and connects the view model that Verse writes to. */
UCLASS()
class SLIMECUBEGLUE_API ASlimeCubePlayerController : public APlayerController
{
	GENERATED_BODY()
public:
	ASlimeCubePlayerController();

	/** Tool view (for editor tools and MCP): looks through a fixed camera at Location / Rotation until ClearFixedView. */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|Camera")
	void ShowFixedView(FVector Location, FRotator Rotation, float BlendSeconds = 0.f, float FovDegrees = 0.f);

	/** Gives the view back to the player's own camera rig. */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|Camera")
	void ClearFixedView(float BlendSeconds = 0.f);

	UFUNCTION(BlueprintPure, Category = "SlimeCube|Camera")
	bool IsShowingFixedView() const { return FixedView != nullptr; }
protected:
	virtual void BeginPlay() override;
private:
	UPROPERTY() TObjectPtr<ACameraActor> FixedView;
	UPROPERTY() TObjectPtr<UUserWidget> HudWidget;
	TSoftClassPtr<UUserWidget> HudWidgetClass;
};

UCLASS()
class SLIMECUBEGLUE_API USlimeCubeHudViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintReadWrite, FieldNotify, Setter, Getter) FString TimeText;
	UPROPERTY(BlueprintReadWrite, FieldNotify, Setter, Getter) FString StatusText;

	void SetTimeText(const FString& V) { UE_MVVM_SET_PROPERTY_VALUE(TimeText, V); }
	FString GetTimeText() const { return TimeText; }
	void SetStatusText(const FString& V) { UE_MVVM_SET_PROPERTY_VALUE(StatusText, V); }
	FString GetStatusText() const { return StatusText; }
};

/** One per game world; Verse and the HUD look at the same view model. */
UCLASS()
class SLIMECUBEGLUE_API USlimeCubeHudSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	USlimeCubeHudViewModel* GetViewModel() const { return ViewModel; }
	static USlimeCubeHudViewModel* Find(const UObject* WorldContext);
protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}
private:
	UPROPERTY() TObjectPtr<USlimeCubeHudViewModel> ViewModel;
};