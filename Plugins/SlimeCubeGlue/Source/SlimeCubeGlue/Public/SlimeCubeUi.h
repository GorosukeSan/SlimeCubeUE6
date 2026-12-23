#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "SlimeCubeUi.generated.h"

class APlayerController;
class UWidget;
class UPanelWidget;
class UMaterialInterface;
class FJsonObject;

/** Forwards one button's clicks and hovers to the UI subsystem with the button's widget id. */
UCLASS()
class USlimeCubeUiButtonRelay : public UObject
{
	GENERATED_BODY()
public:
	int32 WidgetId = 0;
	TWeakObjectPtr<APlayerController> Player;

	UFUNCTION() void OnClicked();
	UFUNCTION() void OnHovered();
	UFUNCTION() void OnUnhovered();
};

/**
 * Draws the Verse UI stand-in (VerseCode/UE6Shim/UI) with UMG. Verse sends each changed root as one JSON tree
 * per frame (see Docs/UI_NATIVES.md); widgets are kept by id and reused, so focus and hover survive updates.
 * Clicks and hovers queue up per player until Verse polls them.
 */
UCLASS()
class SLIMECUBEGLUE_API USlimeCubeUiSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	static USlimeCubeUiSubsystem* Find(APlayerController* PC);

	bool SetRoot(APlayerController* PC, int32 RootId, int32 ZOrder, int32 InputMode, const FString& TreeJson);
	bool RemoveRoot(APlayerController* PC, int32 RootId);
	bool SetFocus(APlayerController* PC, int32 WidgetId);
	TArray<int64> PollEvents(APlayerController* PC);
	void PushEvent(APlayerController* PC, int32 Kind, int32 WidgetId);

	/** Test hook (PIE checks from editor tools): the labels of the buttons on screen, one entry per button (its texts joined). */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|UI")
	TArray<FString> ListButtonLabels() const;

	/** Test hook: clicks the Occurrence-th button whose label contains Text, as a player would. False if there is none. */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|UI")
	bool ClickButtonWithText(const FString& Text, int32 Occurrence = 0);

	/** Keys for runtime materials (material instances made by Verse) that have no asset path. */
	FString KeyForMaterial(UMaterialInterface* Material);

	virtual void Deinitialize() override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}

private:
	struct FRoot
	{
		TWeakObjectPtr<UWidget> Widget;
		TSharedPtr<SWidget> Slate;
		int32 InputMode = 0;
	};
	struct FPlayerUi
	{
		TMap<int32, TWeakObjectPtr<UWidget>> Widgets;   // every widget sent so far, by id (kept alive by their roots)
		TMap<int32, FString> Kinds;
		TMap<int32, FRoot> Roots;
		TArray<int64> Events;
		TSet<int32> Hovered;                            // buttons hovered at the last poll
	};

	FPlayerUi& UiOf(APlayerController* PC);
	UWidget* Build(APlayerController* PC, FPlayerUi& Ui, const TSharedPtr<FJsonObject>& Node, bool bHud);
	void ApplyCommon(UWidget* W, const TSharedPtr<FJsonObject>& Node, bool bHud);
	void ApplySlot(UWidget* Child, const TSharedPtr<FJsonObject>& Slot);
	void UpdateInputMode(APlayerController* PC, FPlayerUi& Ui);

	TMap<TWeakObjectPtr<APlayerController>, FPlayerUi> Players;
	UPROPERTY() TArray<TObjectPtr<UObject>> KeepAlive;   // root widgets and button relays
	TMap<FString, TWeakObjectPtr<UMaterialInterface>> RuntimeMaterials;
};
