# Changelog

Versions follow `vA.B.C` (A: breaking change, B: new feature, C: bug fix).

## v0.5.0
- Tags that extend a tag of another System are in the `TagKit` of their own System, as in the UEFN edition v0.6.0.

## v0.4.0
- Only Systems sit directly under `Impl`, as in the UEFN edition v0.5.0. The wiring between packages is in the `WireKit` of the System its components are named after.

## v0.3.1
- The end of a Tag match could send a player back to the lobby who had already left and begun another run.

## v0.3.0
- The Verse code is in three layers, as in the UEFN edition v0.3.0: `Library`, `Package` and `Impl`. Prefabs and levels use the classes in their new places.
- The level editor's panel and its Python are split into one file per job.
- A landing always reports its speed; the second path point of a ghost in m08 is in the right place.

## v0.2.0
- Builds and runs with engine commit `3e469b1` (2026-12-18): Slate positions are `FVector2f`, show flags are set through the struct that owns them (`AsMutable<FEditorShowFlags>()`), and a texture's source data is reached through `FTextureBuildData`. Engine versions from before late November 2026 no longer build this project.
- The time of day is played by the engine's Day Sequence plugin instead of our own blending. Day, dusk and dark look the same as before.
- The camera reacts to dashes, wall kicks, landings and very fast movement, and every run starts with a view down the course. It moves closer when a wall is behind it.
- No Verse file uses the deprecated `/UnrealEngine.com/Temporary/SpatialMath` module any more; the build has no warnings.
- Shared code updated to the UEFN edition's v0.2.1.
- Tools: `run_script` takes its pictures with PlayCheck, so the editor's own viewport is never caught instead of the game. `verse_check.py` reads the project file the newer engine writes. New debug commands for checks: `look <preset>`, `dash`, `launch`.
- The AndroidFileServer plugin is off: it wrote a generated token into `Config/DefaultEngine.ini` at every start.

## v0.1.0
- First public version: the Slime Cube Demo running in Unreal Engine 6, with the C++ plugin that stands in for UEFN's input, UI, camera and save data, and the editor tools.
