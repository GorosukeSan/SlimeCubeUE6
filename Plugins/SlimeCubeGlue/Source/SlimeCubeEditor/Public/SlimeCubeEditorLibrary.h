#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "SlimeCubeEditorLibrary.generated.h"

/** What the level editor's Python side needs from C++: the selection of the open prefab editors, and a way to hand results back to the panel. */
UCLASS()
class SLIMECUBEEDITOR_API USlimeCubeEditorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	/** Names of the entities selected in the prefab editor that edits Prefab (empty when it is not open). */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|LevelEditor")
	static TArray<FString> GetSelectedPrefabEntityNames(UObject* Prefab);

	/** Selects entities (by name, direct children of the prefab root) in the prefab editor that edits Prefab. */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|LevelEditor")
	static int32 SelectPrefabEntities(UObject* Prefab, const TArray<FString>& Names);

	/** Debug: every entity of the prefab editor's world, as "name | world | outer". */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|LevelEditor")
	static TArray<FString> DescribePrefabEditorEntities(UObject* Prefab);

	/** Opens the Slime Cube Level Editor tab. */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|LevelEditor")
	static void OpenLevelEditorPanel();

	/** Opens the Slime Cube Verse Flow tab. */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|LevelEditor")
	static void OpenVerseFlowPanel();

	/** Redraws the prefab editor that edits Prefab after its contents changed from script. */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|LevelEditor")
	static void RefreshPrefabEditor(UObject* Prefab);

	/** The panel's Python calls store their JSON result here; the panel reads it right after the call. */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|LevelEditor")
	static void SetPanelResult(const FString& Json);

	static FString TakePanelResult();

	/**
	 * Renders a map thumbnail with the real meshes and lights and writes it into a texture asset (made if missing,
	 * overwritten otherwise, then saved). MapClass: the map prefab's generated class (PF_Map_<id>_C). The view is the
	 * UEFN edition's: orthographic from the upper back left (forward +X up-left, +Y up-right), the whole map framed,
	 * on a dark background tinted with Accent (the card's accent color). BoundsMin/Max: the map's extent in cm (empty = measure). Returns an empty string on success, else why not.
	 */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|LevelEditor")
	static FString RenderMapThumbnail(UClass* MapClass, const FString& TexturePath, FLinearColor Accent, FVector BoundsMin, FVector BoundsMax, int32 Width = 480, int32 Height = 270);

	/** In-game thumbnails, step 1: spawns the map prefab at Location in the running play session (PIE), so its Verse
	 *  components give the blocks their colors. Wait a few frames, then FinishGameThumbnail. Empty string = OK. */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|LevelEditor")
	static FString BeginGameThumbnail(UClass* MapClass, FVector Location);

	/** In-game thumbnails, step 2: captures the map spawned by BeginGameThumbnail with the game's lights, writes the
	 *  texture like RenderMapThumbnail (bounds relative to the map root), and removes the map again. */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|LevelEditor")
	static FString FinishGameThumbnail(const FString& TexturePath, FLinearColor Accent, FVector BoundsMin, FVector BoundsMax, int32 Width = 480, int32 Height = 270);

	/** Promo renders, step 2 (after BeginGameThumbnail with any prefab class): frames the spawned thing automatically
	 *  (two probe captures), renders it with the game's lights from Yaw / Pitch (orthographic), and writes a square PNG
	 *  with a transparent background (alpha = covered). MinWidthCm: the smallest view (for things whose see-through
	 *  parts are larger than their solid ones). Contrast / Saturation: icon grading (1 = as rendered).
	 *  Removes the thing again. Empty string = OK. */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|LevelEditor")
	static FString FinishGamePromoPng(const FString& PngPath, int32 Size = 1024, float YawDegrees = 45.f, float PitchDegrees = -30.f, float MinWidthCm = 160.f,
		float Contrast = 1.3f, float Saturation = 1.15f);

	/** Starts a Verse build of this editor's project, the same as the editor's Build Verse button (and the VS Code
	 *  extension's request), without going through the Verse Workflow Server's port: that port is fixed (1962), so with a
	 *  second editor running (UEFN, another project) a request to the port may reach the other editor. The result goes to
	 *  the log (LogVerseBuild). Returns false when a build cannot start now. */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|Verse")
	static bool StartVerseBuild();

	/** Removes a map spawned by BeginGameThumbnail without capturing it. */
	UFUNCTION(BlueprintCallable, Category = "SlimeCube|LevelEditor")
	static void EndGameThumbnail();
};
