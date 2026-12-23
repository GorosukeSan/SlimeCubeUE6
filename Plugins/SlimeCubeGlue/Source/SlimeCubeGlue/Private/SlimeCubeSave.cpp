#include "SlimeCubeSave.h"

#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/StrongObjectPtr.h"

namespace SlimeCubeSave
{
	namespace
	{
		TMap<FString, TStrongObjectPtr<USlimeCubeSaveGame>> Loaded;

		int32 UserIndex(APlayerController* PC)
		{
			const ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr;
			return LP ? LP->GetLocalPlayerIndex() : 0;
		}

		FString SlotOf(APlayerController* PC)
		{
			return FString::Printf(TEXT("SlimeCube_%d"), UserIndex(PC));
		}
	}

	USlimeCubeSaveGame* For(APlayerController* PC)
	{
		const FString Slot = SlotOf(PC);
		if (TStrongObjectPtr<USlimeCubeSaveGame>* Found = Loaded.Find(Slot); Found && Found->IsValid())
		{
			return Found->Get();
		}
		USlimeCubeSaveGame* Data = nullptr;
		if (UGameplayStatics::DoesSaveGameExist(Slot, UserIndex(PC)))
		{
			Data = Cast<USlimeCubeSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, UserIndex(PC)));
		}
		if (!Data)
		{
			Data = Cast<USlimeCubeSaveGame>(UGameplayStatics::CreateSaveGameObject(USlimeCubeSaveGame::StaticClass()));
		}
		Loaded.Add(Slot, TStrongObjectPtr<USlimeCubeSaveGame>(Data));
		return Data;
	}

	bool Write(APlayerController* PC)
	{
		USlimeCubeSaveGame* Data = For(PC);
		return Data && UGameplayStatics::SaveGameToSlot(Data, SlotOf(PC), UserIndex(PC));
	}

	void Reset()
	{
		Loaded.Reset();
	}
}
