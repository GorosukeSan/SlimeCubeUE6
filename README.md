# Slime Cube Demo (Unreal Engine 6 edition)

A small cube platformer whose game logic is written in **Verse on Scene Graph**, running in a source-built Unreal Engine 6 (`ue6-main`).
It is the UE6 port of the UEFN project SlimeCubeDemo: the game's Verse code, prefabs and assets are shared, and what UEFN provides for free (input, UI, player camera, save data) is rebuilt with a small C++ plugin.

Unofficial. This project is not affiliated with or endorsed by Epic Games. It contains no engine source code; you need your own access to Unreal Engine.

## Status

Work in progress on a development branch of the engine: expect to fix things when the engine changes.

- The lobby menu, the courses, items, missions, results and save data run in Play In Editor.
- Last built and played with engine commit `3e469b1` (2026-12-18), on Windows, one player. It does not build with engine versions from before late November 2026 (Slate, show flags and texture source data changed).
- Tag, the gravity zones, the three times of day and the way from the menu through a course to the result and back were played in Play In Editor. Playing every course from start to finish by hand has not been done with this version.

## Layout

| Path | What |
|---|---|
| `Plugins/SlimeCube` | The game: Verse code, levels, prefabs and assets |
| `Plugins/SlimeCube/Content/VerseCode/Library` | The foundation (players, signals, conditions, widgets ...) |
| `Plugins/SlimeCube/Content/VerseCode/Package` | Features chosen one by one (characters, movers, pickups ...); they never refer to each other |
| `Plugins/SlimeCube/Content/VerseCode/Impl` | This game, split into Systems (`WireKit` inside a System is the wiring between packages) |
| `Plugins/SlimeCube/Content/VerseCode/UE6Shim` | Stand-ins with UEFN's names for what UE6 does not have (players, input, UI, playspace), so the shared code stays the same |
| `Plugins/SlimeCube/Content/VerseCode/UE6Play` | UE6 only: starts the stand-ins and the follow camera |
| `Plugins/SlimeCube/Content/Maps/L_Play` | The play level (opens at editor start) |
| `Plugins/SlimeCubeGlue` | The C++ plugin. `SlimeCubeGlue` (runtime): input values, camera, UI drawn with UMG, save data, lighting. `SlimeCubeEditor` (editor): the level editor's and thumbnails' helpers. The natives Verse can call are declared in `Source/SlimeCubeGlue/Verse/SlimeCubeGlue.native.verse` |
| `Plugins/SlimeCube/Content/demo_game.verse`, `Content/SlimeCube` | The first playable slice: a one-file game with its own level (`L_Main`) and HUD widget |
| `Content/Python/slime_cube_tools` | Editor tools, see below |
| `Docs/UI_NATIVES.md` | How Verse sends UI to C++ |
| `Tools` | `Launch-Editor.ps1`, `verse_check.py` (type check without the editor), `verse_flow_check.py` (check of the flow analyzer) |

## Build and run

1. Get access to Unreal Engine's source and build `ue6-main` (the editor and `ShaderCompileWorker`).
2. Generate project files for `SlimeCubeUE6.uproject` and build the `SlimeCubeUE6Editor` target.
3. Set `UE_ROOT` to the engine root (the folder that holds `Engine`) and start the editor:

```powershell
$env:UE_ROOT = 'C:\UE\main'; .\Tools\Launch-Editor.ps1
```

4. `L_Play` opens by itself. Press Play.

`Launch-Editor.ps1` also starts the editor's MCP server on port 8002 and mutes the sound (`au.MuteAudio 1`); remove that from the script to hear the game.

## How the port works

- **Input**: the public tree cannot build the `VerseInput` plugin (it needs `EntityActor`, which is not public), so C++ reads Enhanced Input and `UE6Shim` raises the same events UEFN's `/Verse.org/Input` does.
- **UI**: the shared code builds UEFN's widget trees. `UE6Shim/UI` keeps them in Verse and sends each changed screen to C++, which draws it with UMG.
- **Camera**: `ue6_boot_component` follows the player's body. Result screens and gravity zones ask C++ for a fixed view. Dashes, landings and fast movement shake, pull or lower the picture only, never the aim (`avatar_camera_feel_component`).
- **Time of day**: played by the engine's Day Sequence plugin. Dusk and dark are Day Sequence modifiers whose sequences are built at run time, and their weights blend from one look to the other. The level keeps its own lights.
- **Save data**: a `USaveGame` per local player (`Saved/SaveGames`), with the same functions as the UEFN edition.
- **Assets**: copied from the UEFN edition as they are. `[CoreRedirects]` in `Config/DefaultEngine.ini` maps their content mount to `/SlimeCube/`.
- **Left out**: the Library parts that depend on Fortnite devices or characters.

## Editor tools

`Content/Python/init_unreal.py` registers these at editor start. They can be used from Python and from the editor's MCP server.

| Toolset | What it does |
|---|---|
| `SlimeCubeTools` | Builds the Verse code, plays the level with a list of steps (`run_script`: waits, input, clicks, pictures), checks the assets, reads the game's log. `place_game_entity` and `run_clear_test` are for the first playable slice (`L_Main`) |
| `InputTools` | A virtual mouse, keyboard and gamepad for the running game |
| `CameraTools` | Moves the play and editor cameras, takes pictures |
| `LevelEditorTools` | Edits the course prefabs in map cells and renders the map thumbnails |

## Checking the Verse code without the editor

`Tools/verse_check.py` type-checks the game with the engine's Verse compiler. It needs a runtime folder made with [verse-standalone-kit](https://github.com/GorosukeSan/verse-standalone-kit), and the project must have been opened in the editor once.

```bash
python Tools/verse_check.py --runtime <runtime folder>
```

## License

[MIT](LICENSE) for this repository's own code and assets. Unreal Engine is licensed separately by Epic Games.

## Support

If this project helps you, please follow me on X: [@GorosukeSan](https://x.com/GorosukeSan).
