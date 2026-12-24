using { /Verse.org/Native }
using { /Verse.org/SpatialMath }
using { /Verse.org/Simulation }
using { /Verse.org/Assets }

# The Verse game reads the player's input and writes the camera target and the HUD through these functions.
# Functions with side effects are <transacts> so they can be called anywhere, but C++ state does not roll back:
# never call them inside a failable expression (an `if` condition, a `for` filter).

@doc("Debug: the oldest command a tool queued (SlimeCubeVirtualInput.SendDebugCommand), removed from the queue; empty when none.")
TakeDebugCommand<native><public>()<transacts>:string

@doc("Side effect. Player looks through a fixed camera at (F, L, U) toward (TF, TL, TU) (cm) with FovDegrees (0 = keep), until ClearFixedView. Returns 1 when done.")
ShowFixedView<native><public>(Player:player, F:float, L:float, U:float, TF:float, TL:float, TU:float, FovDegrees:float)<transacts>:int

@doc("Side effect. Player looks through a camera at (F, L, U) (cm) along (DF, DL, DU) with (UF, UL, UU) as the screen's up, FovDegrees (0 = keep), blending over BlendSeconds, until ClearFixedView. Call it every frame to follow something. Returns 1 when done.")
ShowOrientedView<native><public>(Player:player, F:float, L:float, U:float, DF:float, DL:float, DU:float, UF:float, UL:float, UU:float, FovDegrees:float, BlendSeconds:float)<transacts>:int

@doc("Side effect. Switches the level's time of day: day, dusk or dark (anything else is day), blended over a couple of seconds. Stands in for the UEFN edition's Day Sequence devices. Returns 1 when the level has lights to switch.")
SetLightingPreset<native><public>(Name:string)<transacts>:int

@doc("Side effect. Player's view goes back to their own camera. Returns 1 when done.")
ClearFixedView<native><public>(Player:player)<transacts>:int

@doc("Side effect. Moves only the picture of Player's own camera: (Forward, Left, Up) in the camera's own axes (cm) and RollDegrees, until the next call. Zeros put it back. Returns 1 when done.")
SetCameraFeel<native><public>(Player:player, Forward:float, Left:float, Up:float, RollDegrees:float)<transacts>:int

@doc("Side effect. Turns Player's own camera so that it looks along (Forward, Left, Up) (world). From then on the player turns it as usual. Returns 1 when done.")
SetViewDirection<native><public>(Player:player, Forward:float, Left:float, Up:float)<transacts>:int

@doc("Save data: the ids in a saved list (List = collection or missions) of Player.")
SaveListGet<native><public>(Player:player, List:string)<transacts>:[]string

@doc("Side effect. Save data: adds Item to a saved list (collection or missions) and writes the save. Returns 1 if it was new.")
SaveListAdd<native><public>(Player:player, List:string, Item:string)<transacts>:int

@doc("Save data: the MapIds that have a saved best time.")
SaveBestMapIds<native><public>(Player:player)<transacts>:[]string

@doc("Save data: the saved best time on MapId (seconds). Fails if there is none.")
SaveBestGet<native><public>(Player:player, MapId:string)<decides><transacts>:float

@doc("Side effect. Save data: saves Seconds as the best on MapId if better than the saved one, and writes the save. Returns 1 if saved.")
SaveBestSet<native><public>(Player:player, MapId:string, Seconds:float)<transacts>:int

@doc("Real time in seconds (FPlatformTime::Seconds).")
WallSeconds<native><public>()<transacts>:float

@doc("Move input, forward part (-1..1), as the player holds it now.")
GetMoveForward<native><public>()<transacts>:float

@doc("Move input, right part (-1..1), as the player holds it now.")
GetMoveRight<native><public>()<transacts>:float

@doc("How many times the jump button was pressed since play began.")
GetJumpPresses<native><public>()<transacts>:int

@doc("1 while the jump button is held, else 0.")
GetJumpHeld<native><public>()<transacts>:int

@doc("How many times the dash button was pressed since play began.")
GetDashPresses<native><public>()<transacts>:int

@doc("Yaw of the player's view in degrees (0 = looking along Forward, positive turns right).")
GetViewYawDegrees<native><public>()<transacts>:float

@doc("Location of the level's PlayerStart. Fails when there is none.")
GetPlayerStartPosition<native><public>()<decides><transacts>:vector3

@doc("Side effect. Tells the camera rig where the avatar is (Forward, Left, Up in cm). Returns 1 when a rig took it.")
SetCameraTarget<native><public>(Forward:float, Left:float, Up:float)<transacts>:int

@doc("Side effect. Writes the HUD view model. Returns 1 when written.")
SetHudTexts<native><public>(TimeText:string, StatusText:string)<transacts>:int

@doc("The players in the game, one per player controller (the engine makes each player entity on first use). Stands in for UEFN's GetPlayspace().GetPlayers().")
GetEnginePlayers<native><public>()<transacts>:[]player

# Generic input, for the /Verse.org/Input stand-in (UE6's VerseInput plugin cannot be built from the public tree yet).
# Each reads the Enhanced Input value of the UInputAction behind a reflected input_action asset, for Player's local player.
# A value is only there while an input mapping that holds the action is on (SetInputMapping).

@doc("Current value of a button action (true while held). false when the player or the action is unknown.")
ReadLogicAction<native><public>(Player:player, Action:input_action(logic))<transacts>:logic

@doc("Current value of a 1D axis action. 0.0 when unknown.")
ReadFloatAction<native><public>(Player:player, Action:input_action(float))<transacts>:float

@doc("Current value of a 2D / 3D axis action, in Verse axes: Forward = the action's Y, Left = minus its X, Up = its Z. Zero when unknown.")
ReadVectorAction<native><public>(Player:player, Action:input_action(vector3))<transacts>:vector3

@doc("Where Player's camera is and where it looks (Translation and Rotation). Identity when unknown.")
GetViewTransform<native><public>(Player:player)<transacts>:transform

@doc("Side effect. Turns an input mapping (an Enhanced Input mapping context) on or off for Player. Returns 1 when done.")
SetInputMapping<native><public>(Player:player, Mapping:input_mapping, On:logic)<transacts>:int

# ---- Verse UI stand-in (UE6Shim/UI) ----
# UE6 has no Verse UI. The Verse side keeps the widget tree and sends each changed root once per frame as one JSON text;
# the C++ side builds / updates UMG widgets from it and reports clicks back. The contract (tree format, units, colors,
# events) is Docs/UI_NATIVES.md. Called only from the shim's per-frame pump, never inside a failure context.

@doc("Side effect. Creates or replaces the root widget tree RootId on Player's screen. ZOrder: larger is in front. InputMode: 0 = takes no input, 1 = takes all input (menu). Tree: the JSON of the tree (Docs/UI_NATIVES.md). Returns 1 when shown.")
UiSetRoot<native><public>(Player:player, RootId:int, ZOrder:int, InputMode:int, Tree:string)<transacts>:int

@doc("Side effect. Removes the root RootId from Player's screen. Returns 1 when it was there.")
UiRemoveRoot<native><public>(Player:player, RootId:int)<transacts>:int

@doc("Side effect. Moves Player's keyboard / gamepad focus to the widget WidgetId (already sent with UiSetRoot). Returns 1 when done.")
UiSetFocus<native><public>(Player:player, WidgetId:int)<transacts>:int

@doc("Takes the UI events of Player since the last call, as pairs (Kind, WidgetId): Kind 1 = clicked, 2 = hovered / focused, 3 = unhovered / unfocused. Empty when none.")
UiPollEvents<native><public>(Player:player)<transacts>:[]int

@doc("The key the tree uses for Image (its object path). The C++ side resolves it when it builds a texture widget.")
UiTexturePath<native><public>(Image:texture)<transacts>:string

@doc("The key the tree uses for Image (its object path, or a key the C++ side keeps for a material made at runtime).")
UiMaterialPath<native><public>(Image:material)<transacts>:string

@doc("Player's viewport for the /Verse.org/Input viewport stand-ins (DeprojectViewportToWorld etc.): [WidthPx, HeightPx, HorizontalFovDegrees] of the view now. Empty when unknown.")
UiGetViewInfo<native><public>(Player:player)<transacts>:[]float
