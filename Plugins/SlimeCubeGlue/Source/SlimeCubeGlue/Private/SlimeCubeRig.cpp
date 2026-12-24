#include "SlimeCubeRig.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraComponent.h"
#include "MVVMSubsystem.h"
#include "View/MVVMView.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Camera/CameraActor.h"

DEFINE_LOG_CATEGORY_STATIC(LogSlimeCubeGlue, Log, All);

ASlimeCubeCameraPawn::ASlimeCubeCameraPawn()
{
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Arm = CreateDefaultSubobject<USpringArmComponent>(TEXT("Arm"));
	Arm->SetupAttachment(Root);
	Arm->TargetArmLength = ArmLength;
	Arm->bUsePawnControlRotation = true;
	Arm->bDoCollisionTest = false;
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Arm);

	// Input assets live in the SlimeCube plugin (UE6Input), where Verse also sees them as input_action values; loaded when the pawn is possessed, never in the constructor.
	MappingContext = TSoftObjectPtr<UInputMappingContext>(FSoftObjectPath(TEXT("/SlimeCube/UE6Input/IMC_Game.IMC_Game")));
	MoveAction = TSoftObjectPtr<UInputAction>(FSoftObjectPath(TEXT("/SlimeCube/UE6Input/IA_Move.IA_Move")));
	LookAction = TSoftObjectPtr<UInputAction>(FSoftObjectPath(TEXT("/SlimeCube/UE6Input/IA_Look.IA_Look")));
	JumpAction = TSoftObjectPtr<UInputAction>(FSoftObjectPath(TEXT("/SlimeCube/UE6Input/IA_Jump.IA_Jump")));
	DashAction = TSoftObjectPtr<UInputAction>(FSoftObjectPath(TEXT("/SlimeCube/UE6Input/IA_Dash.IA_Dash")));
}

void ASlimeCubeCameraPawn::PawnClientRestart()
{
	Super::PawnClientRestart();
	const APlayerController* PC = Cast<APlayerController>(GetController());
	const ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr;
	auto* Sub = LP ? LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (UInputMappingContext* IMC = MappingContext.LoadSynchronous(); Sub && IMC)
	{
		Sub->AddMappingContext(IMC, 0);
	}
	if (AController* C = GetController())
	{
		C->SetControlRotation(FRotator(-30.f, 0.f, 0.f));
	}
}

void ASlimeCubeCameraPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!EIC) { return; }
	if (UInputAction* A = MoveAction.LoadSynchronous())
	{
		EIC->BindAction(A, ETriggerEvent::Triggered, this, &ASlimeCubeCameraPawn::OnMove);
		EIC->BindAction(A, ETriggerEvent::Completed, this, &ASlimeCubeCameraPawn::OnMoveEnd);
	}
	if (UInputAction* A = LookAction.LoadSynchronous())
	{
		EIC->BindAction(A, ETriggerEvent::Triggered, this, &ASlimeCubeCameraPawn::OnLook);
	}
	if (UInputAction* A = JumpAction.LoadSynchronous())
	{
		EIC->BindAction(A, ETriggerEvent::Started, this, &ASlimeCubeCameraPawn::OnJumpStart);
		EIC->BindAction(A, ETriggerEvent::Completed, this, &ASlimeCubeCameraPawn::OnJumpEnd);
	}
	if (UInputAction* A = DashAction.LoadSynchronous())
	{
		EIC->BindAction(A, ETriggerEvent::Started, this, &ASlimeCubeCameraPawn::OnDash);
	}
}

void ASlimeCubeCameraPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bHasTarget) { return; }
	const FVector Now = GetActorLocation();
	const float Alpha = FollowSpeed <= 0.f ? 1.f : FMath::Clamp(FollowSpeed * DeltaSeconds, 0.f, 1.f);
	SetActorLocation(FMath::Lerp(Now, Target, Alpha));

	const float Free = FreeArmLength();
	Arm->TargetArmLength = Free < Arm->TargetArmLength ? Free : FMath::FInterpTo(Arm->TargetArmLength, Free, DeltaSeconds, ArmRecoverSpeed);
}

float ASlimeCubeCameraPawn::FreeArmLength() const
{
	if (WallProbeRadius <= 0.f) { return ArmLength; }
	// Not the spring arm's own test: it starts inside the avatar's body (an entity, not this pawn), which would always stop it
	const FVector From = GetActorLocation();
	const FVector To = From - GetControlRotation().Vector() * ArmLength;
	TArray<FHitResult> Hits;
	GetWorld()->SweepMultiByChannel(Hits, From, To, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(WallProbeRadius),
		FCollisionQueryParams(SCENE_QUERY_STAT(SlimeCubeCamera), false, this));
	float Free = ArmLength;
	for (const FHitResult& Hit : Hits)
	{
		// Hit.GetComponent() is empty for a block (an entity), so only the hit itself is looked at
		if (Hit.bBlockingHit && !Hit.bStartPenetrating) { Free = FMath::Min(Free, Hit.Distance); }
	}
	return Free;
}

void ASlimeCubeCameraPawn::SetTarget(const FVector& InTarget)
{
	if (!bHasTarget)
	{
		SetActorLocation(InTarget);
		// PawnClientRestart can run before the controller is ready; look down at the avatar from the first target on
		if (AController* C = GetController(); C && FMath::IsNearlyZero(C->GetControlRotation().Pitch))
		{
			C->SetControlRotation(FRotator(-30.f, C->GetControlRotation().Yaw, 0.f));
		}
	}
	bHasTarget = true;
	Target = InTarget;
}

void ASlimeCubeCameraPawn::SetFeel(const FVector& Offset, float RollDegrees)
{
	Camera->ClearAdditiveOffset();
	if (!Offset.IsNearlyZero() || !FMath::IsNearlyZero(RollDegrees))
	{
		Camera->AddAdditiveOffset(FTransform(FRotator(0.f, 0.f, RollDegrees), Offset), 0.f);
	}
}

void ASlimeCubeCameraPawn::OnMove(const FInputActionValue& Value) { Move = Value.Get<FVector2D>(); }
void ASlimeCubeCameraPawn::OnMoveEnd(const FInputActionValue& Value) { Move = FVector2D::ZeroVector; }
void ASlimeCubeCameraPawn::OnLook(const FInputActionValue& Value)
{
	const FVector2D V = Value.Get<FVector2D>();
	AddControllerYawInput(V.X);
	AddControllerPitchInput(V.Y);
}
void ASlimeCubeCameraPawn::OnJumpStart(const FInputActionValue& Value) { ++JumpPresses; bJumpHeld = true; }
void ASlimeCubeCameraPawn::OnJumpEnd(const FInputActionValue& Value) { bJumpHeld = false; }
void ASlimeCubeCameraPawn::OnDash(const FInputActionValue& Value) { ++DashPresses; }

ASlimeCubeGameMode::ASlimeCubeGameMode()
{
	DefaultPawnClass = ASlimeCubeCameraPawn::StaticClass();
	PlayerControllerClass = ASlimeCubePlayerController::StaticClass();
}

ASlimeCubePlayerController::ASlimeCubePlayerController()
{
	HudWidgetClass = TSoftClassPtr<UUserWidget>(FSoftObjectPath(TEXT("/Game/SlimeCube/UI/WBP_GameHud.WBP_GameHud_C")));
}

void ASlimeCubePlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalController()) { return; }
	UClass* Cls = HudWidgetClass.LoadSynchronous();
	if (!Cls)
	{
		UE_LOGF(LogSlimeCubeGlue, Warning, "HUD widget class not found (/Game/SlimeCube/UI/WBP_GameHud)");
		return;
	}
	HudWidget = CreateWidget<UUserWidget>(this, Cls);
	UMVVMView* View = HudWidget ? UMVVMSubsystem::GetViewFromUserWidget(HudWidget) : nullptr;
	USlimeCubeHudViewModel* VM = USlimeCubeHudSubsystem::Find(this);
	if (View && VM) { View->SetViewModelByClass(VM); }
	if (HudWidget) { HudWidget->AddToViewport(); }
}

void USlimeCubeHudSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	ViewModel = NewObject<USlimeCubeHudViewModel>(this);
}

USlimeCubeHudViewModel* USlimeCubeHudSubsystem::Find(const UObject* WorldContext)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	USlimeCubeHudSubsystem* Sub = World ? World->GetSubsystem<USlimeCubeHudSubsystem>() : nullptr;
	return Sub ? Sub->GetViewModel() : nullptr;
}
void ASlimeCubePlayerController::ShowFixedView(FVector Location, FRotator Rotation, float BlendSeconds, float FovDegrees)
{
	if (!FixedView)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		FixedView = GetWorld()->SpawnActor<ACameraActor>(Location, Rotation, Params);
	}
	else
	{
		FixedView->SetActorLocationAndRotation(Location, Rotation);
	}
	if (FixedView)
	{
		if (FovDegrees > 1.f) { FixedView->GetCameraComponent()->SetFieldOfView(FovDegrees); }
		FixedView->GetCameraComponent()->SetConstraintAspectRatio(false);   // fill the screen (no black bars)
		SetViewTargetWithBlend(FixedView, BlendSeconds);
	}
}

void ASlimeCubePlayerController::ClearFixedView(float BlendSeconds)
{
	if (APawn* P = GetPawn())
	{
		SetViewTargetWithBlend(P, BlendSeconds);
	}
	if (FixedView)
	{
		FixedView->Destroy();
		FixedView = nullptr;
	}
}