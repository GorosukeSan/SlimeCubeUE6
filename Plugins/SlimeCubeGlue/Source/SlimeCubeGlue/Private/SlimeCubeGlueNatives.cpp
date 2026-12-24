#include "SlimeCubeRig.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "SpatialMath/Vector3.h"
#include "SpatialMath/Transform.h"
#include "Camera/PlayerCameraManager.h"
#include "VerseString.h"
#include "Player/VersePlayer.h"
#include "GameFramework/PlayerController.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "EnhancedPlayerInput.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Assets/AssetTypes.h"
#include "Materials/MaterialInterface.h"
#include "SlimeCubeUi.h"
#include "SlimeCubeVirtualInput.h"
#include "SlimeCubeSave.h"
#include "SlimeCubeLighting.h"
#include "SlimeCubeGlue.gen.ipp"

// A plain native function gets no world. The game is single player, so the first game world is the one.
static UWorld* FindGameWorld()
{
	if (!GEngine) { return nullptr; }
	// Only a PIE or game world with a player in it: other game-type worlds exist too (entity prefab previews, ...)
	for (const FWorldContext& C : GEngine->GetWorldContexts())
	{
		UWorld* W = C.World();
		if (W && (C.WorldType == EWorldType::PIE || C.WorldType == EWorldType::Game) && W->GetFirstPlayerController())
		{
			return W;
		}
	}
	return nullptr;
}

static ASlimeCubeCameraPawn* FindRig()
{
	UWorld* W = FindGameWorld();
	return W ? Cast<ASlimeCubeCameraPawn>(UGameplayStatics::GetPlayerPawn(W, 0)) : nullptr;
}

static UEnhancedInputLocalPlayerSubsystem* FindInputSubsystem(const verse::player* Player)
{
	APlayerController* PC = Player ? Player->GetPlayerController() : nullptr;
	ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr;
	return LP ? LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
}

// The Enhanced Input value of the UInputAction behind a reflected input_action asset, for Player's local player.
static FInputActionValue ReadActionValue(const verse::player* Player, UVerseAssetPtr* Action)
{
	UInputAction* IA = Action ? Cast<UInputAction>(Action->Get()) : nullptr;
	UEnhancedInputLocalPlayerSubsystem* Sub = FindInputSubsystem(Player);
	UEnhancedPlayerInput* Input = Sub ? Sub->GetPlayerInput() : nullptr;
	return (IA && Input) ? Input->GetActionValue(IA) : FInputActionValue();
}

namespace verse::SlimeCubeGlue
{
	double WallSeconds() { return FPlatformTime::Seconds(); }

	verse::string TakeDebugCommand() { return FStringToVerseString(USlimeCubeVirtualInput::TakeDebugCommand()); }

	int64 ShowFixedView(TNonNullPtr<verse::player> Player, double F, double L, double U, double TF, double TL, double TU, double FovDegrees)
	{
		ASlimeCubePlayerController* PC = Cast<ASlimeCubePlayerController>(Player->GetPlayerController());
		if (!PC) { return 0; }
		const FVector From(F, -L, U), To(TF, -TL, TU);   // Verse (Forward, Left, Up) -> UE (X, -Y, Z)
		PC->ShowFixedView(From, (To - From).Rotation(), 0.f, float(FovDegrees));
		return 1;
	}

	TArray<verse::string> SaveListGet(TNonNullPtr<verse::player> Player, verse::string const& List)
	{
		TArray<verse::string> Out;
		if (USlimeCubeSaveGame* Data = SlimeCubeSave::For(Player->GetPlayerController()))
		{
			const FString Name = VerseStringToFString(List);
			for (const FString& Id : Name == TEXT("missions") ? Data->MissionIds : Data->CollectionIds) { Out.Add(FStringToVerseString(Id)); }
		}
		return Out;
	}

	int64 SaveListAdd(TNonNullPtr<verse::player> Player, verse::string const& List, verse::string const& Item)
	{
		APlayerController* PC = Player->GetPlayerController();
		USlimeCubeSaveGame* Data = SlimeCubeSave::For(PC);
		if (!Data) { return 0; }
		TArray<FString>& Ids = VerseStringToFString(List) == TEXT("missions") ? Data->MissionIds : Data->CollectionIds;
		const FString Id = VerseStringToFString(Item);
		if (Ids.Contains(Id)) { return 0; }
		Ids.Add(Id);
		SlimeCubeSave::Write(PC);
		return 1;
	}

	TArray<verse::string> SaveBestMapIds(TNonNullPtr<verse::player> Player)
	{
		TArray<verse::string> Out;
		if (USlimeCubeSaveGame* Data = SlimeCubeSave::For(Player->GetPlayerController()))
		{
			for (const TPair<FString, double>& It : Data->BestSeconds) { Out.Add(FStringToVerseString(It.Key)); }
		}
		return Out;
	}

	TOptional<double> SaveBestGet(TNonNullPtr<verse::player> Player, verse::string const& MapId)
	{
		if (USlimeCubeSaveGame* Data = SlimeCubeSave::For(Player->GetPlayerController()))
		{
			if (const double* Found = Data->BestSeconds.Find(VerseStringToFString(MapId))) { return *Found; }
		}
		return {};
	}

	int64 SaveBestSet(TNonNullPtr<verse::player> Player, verse::string const& MapId, double Seconds)
	{
		APlayerController* PC = Player->GetPlayerController();
		USlimeCubeSaveGame* Data = SlimeCubeSave::For(PC);
		if (!Data) { return 0; }
		const FString Key = VerseStringToFString(MapId);
		if (const double* Old = Data->BestSeconds.Find(Key); Old && *Old <= Seconds) { return 0; }
		Data->BestSeconds.Add(Key, Seconds);
		SlimeCubeSave::Write(PC);
		return 1;
	}

	int64 ShowOrientedView(TNonNullPtr<verse::player> Player, double F, double L, double U, double DF, double DL, double DU, double UF, double UL, double UU, double FovDegrees, double BlendSeconds)
	{
		ASlimeCubePlayerController* PC = Cast<ASlimeCubePlayerController>(Player->GetPlayerController());
		if (!PC) { return 0; }
		const FVector At(F, -L, U), Dir(DF, -DL, DU), Up(UF, -UL, UU);   // Verse (Forward, Left, Up) -> UE (X, -Y, Z)
		if (Dir.IsNearlyZero()) { return 0; }
		const FRotator Rot = FRotationMatrix::MakeFromXZ(Dir.GetSafeNormal(), Up.IsNearlyZero() ? FVector::UpVector : Up.GetSafeNormal()).Rotator();
		PC->ShowFixedView(At, Rot, float(BlendSeconds), float(FovDegrees));
		return 1;
	}

	int64 SetLightingPreset(verse::string const& Name)
	{
		UWorld* W = FindGameWorld();
		USlimeCubeLightingSubsystem* Sub = W ? W->GetSubsystem<USlimeCubeLightingSubsystem>() : nullptr;
		if (!Sub) { return 0; }
		Sub->SetPreset(VerseStringToFString(Name));
		return 1;
	}

	int64 ClearFixedView(TNonNullPtr<verse::player> Player)
	{
		ASlimeCubePlayerController* PC = Cast<ASlimeCubePlayerController>(Player->GetPlayerController());
		if (!PC) { return 0; }
		PC->ClearFixedView(0.f);
		return 1;
	}

	int64 SetCameraFeel(TNonNullPtr<verse::player> Player, double Forward, double Left, double Up, double RollDegrees)
	{
		APlayerController* PC = Player->GetPlayerController();
		ASlimeCubeCameraPawn* Rig = PC ? Cast<ASlimeCubeCameraPawn>(PC->GetPawn()) : nullptr;
		if (!Rig) { return 0; }
		Rig->SetFeel(FVector(Forward, -Left, Up), float(RollDegrees));
		return 1;
	}

	int64 SetViewDirection(TNonNullPtr<verse::player> Player, double Forward, double Left, double Up)
	{
		APlayerController* PC = Player->GetPlayerController();
		const FVector Direction(Forward, -Left, Up);
		if (!PC || Direction.IsNearlyZero()) { return 0; }
		FRotator Rotation = Direction.Rotation();
		Rotation.Roll = 0.0;
		PC->SetControlRotation(Rotation);
		return 1;
	}

	TArray<TNonNullPtr<verse::player>> GetEnginePlayers()
	{
		TArray<TNonNullPtr<verse::player>> Out;
		if (UWorld* W = FindGameWorld())
		{
			for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
			{
				if (APlayerController* PC = It->Get())
				{
					if (verse::player* P = verse::player::GetPlayerForController(W, PC))
					{
						Out.Add(TNonNullPtr<verse::player>(P));
					}
				}
			}
		}
		return Out;
	}

	bool ReadLogicAction(TNonNullPtr<verse::player> Player, TNonNullPtr<verse::input_action> Action)
	{
		return ReadActionValue(Player, Action).Get<bool>();
	}

	double ReadFloatAction(TNonNullPtr<verse::player> Player, TNonNullPtr<verse::input_action> Action)
	{
		return ReadActionValue(Player, Action).Get<float>();
	}

	void ReadVectorAction(TNonNullPtr<verse::player> Player, TNonNullPtr<verse::input_action> Action, ::FVVector3& Out)
	{
		const FVector V = ReadActionValue(Player, Action).Get<FVector>();
		// Enhanced Input axes: X right, Y forward, Z up. The side axis goes into Left WITH UE's sign (right = positive),
		// as UEFN's Fortnite move input delivers it (v43.00: A gives Left = -1, D gives +1); the Library's walk flips it back.
		// Converting it to Verse's "left = positive" here flipped it twice: D walked left.
		Out = VerseSpatialMath::CreateVector3(V.Y, V.X, V.Z);
	}

	void GetViewTransform(TNonNullPtr<verse::player> Player, ::FVTransform& Out)
	{
		APlayerController* PC = Player->GetPlayerController();
		if (PC && PC->PlayerCameraManager)
		{
			const FTransform View(PC->PlayerCameraManager->GetCameraRotation(), PC->PlayerCameraManager->GetCameraLocation());
			Out = VerseSpatialMath::CreateFromFTransform(View);
		}
		else
		{
			Out = VerseSpatialMath::IdentityTransform();
		}
	}

	int64 SetInputMapping(TNonNullPtr<verse::player> Player, TNonNullPtr<verse::input_mapping> Mapping, bool bOn)
	{
		UInputMappingContext* IMC = Cast<UInputMappingContext>(Mapping->Get());
		UEnhancedInputLocalPlayerSubsystem* Sub = FindInputSubsystem(Player);
		if (!IMC || !Sub) { return 0; }
		if (bOn)
		{
			if (!Sub->HasMappingContext(IMC)) { Sub->AddMappingContext(IMC, 0); }
		}
		else
		{
			Sub->RemoveMappingContext(IMC);
		}
		return 1;
	}

	// ---- Verse UI stand-in (Docs/UI_NATIVES.md); drawn by USlimeCubeUiSubsystem

	int64 UiSetRoot(TNonNullPtr<verse::player> Player, int64 RootId, int64 ZOrder, int64 InputMode, verse::string const& Tree)
	{
		APlayerController* PC = Player->GetPlayerController();
		USlimeCubeUiSubsystem* S = USlimeCubeUiSubsystem::Find(PC);
		return S && S->SetRoot(PC, int32(RootId), int32(ZOrder), int32(InputMode), VerseStringToFString(Tree)) ? 1 : 0;
	}

	int64 UiRemoveRoot(TNonNullPtr<verse::player> Player, int64 RootId)
	{
		APlayerController* PC = Player->GetPlayerController();
		USlimeCubeUiSubsystem* S = USlimeCubeUiSubsystem::Find(PC);
		return S && S->RemoveRoot(PC, int32(RootId)) ? 1 : 0;
	}

	int64 UiSetFocus(TNonNullPtr<verse::player> Player, int64 WidgetId)
	{
		APlayerController* PC = Player->GetPlayerController();
		USlimeCubeUiSubsystem* S = USlimeCubeUiSubsystem::Find(PC);
		return S && S->SetFocus(PC, int32(WidgetId)) ? 1 : 0;
	}

	TArray<int64> UiPollEvents(TNonNullPtr<verse::player> Player)
	{
		APlayerController* PC = Player->GetPlayerController();
		USlimeCubeUiSubsystem* S = USlimeCubeUiSubsystem::Find(PC);
		return S ? S->PollEvents(PC) : TArray<int64>();
	}

	verse::string UiTexturePath(TNonNullPtr<verse::texture> Image)
	{
		UObject* Tex = Image->Get();
		return FStringToVerseString(Tex ? Tex->GetPathName() : FString());
	}

	verse::string UiMaterialPath(TNonNullPtr<verse::material> Image)
	{
		UMaterialInterface* Mat = Image->GetMaterialInterface();
		USlimeCubeUiSubsystem* S = nullptr;
		if (UWorld* W = FindGameWorld()) { S = W->GetSubsystem<USlimeCubeUiSubsystem>(); }
		return FStringToVerseString(S ? S->KeyForMaterial(Mat) : (Mat ? Mat->GetPathName() : FString()));
	}

	TArray<double> UiGetViewInfo(TNonNullPtr<verse::player> Player)
	{
		TArray<double> Out;
		APlayerController* PC = Player->GetPlayerController();
		int32 X = 0, Y = 0;
		if (PC && PC->PlayerCameraManager)
		{
			PC->GetViewportSize(X, Y);
			if (X > 0 && Y > 0)
			{
				Out = { double(X), double(Y), double(PC->PlayerCameraManager->GetFOVAngle()) };
			}
		}
		return Out;
	}

	double GetMoveForward()
	{
		const ASlimeCubeCameraPawn* P = FindRig();
		return P ? P->GetMove().Y : 0.0;
	}

	double GetMoveRight()
	{
		const ASlimeCubeCameraPawn* P = FindRig();
		return P ? P->GetMove().X : 0.0;
	}

	int64 GetJumpPresses()
	{
		const ASlimeCubeCameraPawn* P = FindRig();
		return P ? P->GetJumpPresses() : 0;
	}

	int64 GetJumpHeld()
	{
		const ASlimeCubeCameraPawn* P = FindRig();
		return P && P->IsJumpHeld() ? 1 : 0;
	}

	int64 GetDashPresses()
	{
		const ASlimeCubeCameraPawn* P = FindRig();
		return P ? P->GetDashPresses() : 0;
	}

	double GetViewYawDegrees()
	{
		const ASlimeCubeCameraPawn* P = FindRig();
		const AController* C = P ? P->GetController() : nullptr;
		return C ? C->GetControlRotation().Yaw : 0.0;
	}

	void GetPlayerStartPosition(TOptional<::FVVector3>& Out)
	{
		if (UWorld* W = FindGameWorld())
		{
			for (TActorIterator<APlayerStart> It(W); It; ++It)
			{
				Out = VerseSpatialMath::FromDVector(It->GetActorLocation());
				return;
			}
		}
	}

	int64 SetCameraTarget(double Forward, double Left, double Up)
	{
		ASlimeCubeCameraPawn* P = FindRig();
		if (!P) { return 0; }
		P->SetTarget(FVector(Forward, -Left, Up));   // Verse (Forward, Left, Up) -> UE (X, -Y, Z)
		return 1;
	}

	int64 SetHudTexts(verse::string const& TimeText, verse::string const& StatusText)
	{
		USlimeCubeHudViewModel* VM = USlimeCubeHudSubsystem::Find(FindGameWorld());
		if (!VM) { return 0; }
		VM->SetTimeText(VerseStringToFString(TimeText));
		VM->SetStatusText(VerseStringToFString(StatusText));
		return 1;
	}
}