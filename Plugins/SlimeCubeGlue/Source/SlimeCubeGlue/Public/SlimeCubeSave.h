#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "SlimeCubeSave.generated.h"

class APlayerController;

/**
 * The game's save data in UE6: what the UEFN edition keeps in its persistable save_data (weak_map(player, ...)),
 * kept here as a USaveGame in a slot per local player (Saved/SaveGames/SlimeCube_<n>.sav). The Verse side
 * (VerseCode/Impl/SaveSystem/SaveData.verse) reads and writes it through the glue's Save* natives, with the same
 * functions as the UEFN edition. Every change is written at once.
 */
UCLASS()
class SLIMECUBEGLUE_API USlimeCubeSaveGame : public USaveGame
{
	GENERATED_BODY()
public:
	/** Layout version, for later migrations. 1 = first release */
	UPROPERTY() int32 Version = 1;
	/** Ids unlocked in the collection */
	UPROPERTY() TArray<FString> CollectionIds;
	/** Missions achieved, as "<MapId>/<mission id>" */
	UPROPERTY() TArray<FString> MissionIds;
	/** Best clear time per map, in seconds, keyed by MapId */
	UPROPERTY() TMap<FString, double> BestSeconds;
};

namespace SlimeCubeSave
{
	/** The save data of PC's local player (loaded on first use; a new one if nothing is saved yet). */
	SLIMECUBEGLUE_API USlimeCubeSaveGame* For(APlayerController* PC);
	/** Writes PC's save data to its slot. */
	SLIMECUBEGLUE_API bool Write(APlayerController* PC);
	/** Forgets the loaded data (the next use reads the slot again), e.g. at the end of a play session. */
	SLIMECUBEGLUE_API void Reset();
}
