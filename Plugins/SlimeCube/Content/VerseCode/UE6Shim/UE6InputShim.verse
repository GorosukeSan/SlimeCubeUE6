using { /Verse.org/Simulation }
using { /Verse.org/SceneGraph }
using { /Verse.org/SpatialMath }
using { /Verse.org/Assets }
using { /SlimeCubeUE6.com/SlimeCubeGlue }
using { /SlimeCubeUE6.com/SlimeCube/UE6Input }

# UE6 stand-in for UEFN's /Verse.org/Input and the Fortnite input actions (/Fortnite.com/Input).
# UE6's own VerseInput plugin cannot be built from the public tree yet, so the shared code reaches input through
# these same names instead. Values come from Enhanced Input through the
# C++ glue (ReadLogicAction etc.); a pump compares them every frame and signals the same events UEFN does.
# Call StartUE6Shim(Root) once at play start (the UE6 game root does); until then no event fires.
# Differences from UEFN: events are plain `event`s (listenable), a logic action triggers once per press,
# an axis action is "detected" while it is not zero and triggers every frame while held.

# ---- /Verse.org/Input names ----

input_events<public>(t:type) := class<final>:
    TriggerActivationEvent<public>:event(tuple(player, t)) = event(tuple(player, t)){}
    CancelActivationEvent<public>:event(tuple(player, t, float)) = event(tuple(player, t, float)){}
    BeginDetectEvent<public>:event(tuple(player, t)) = event(tuple(player, t)){}
    DetectionOngoingEvent<public>:event(tuple(player, t, float)) = event(tuple(player, t, float)){}
    EndDetectEvent<public>:event(tuple(player, float)) = event(tuple(player, float)){}

player_input<public> := class<final>:
    # The player these inputs belong to
    Player<public>:player
    var<private> Watches:[]input_watch = array{}
    var<private> LogicWatches:[]logic_watch = array{}
    var<private> FloatWatches:[]float_watch = array{}
    var<private> VectorWatches:[]vector_watch = array{}

    # Turns InputMapping on for this player (the actions in it start sending values)
    AddInputMapping<public>(InputMapping:input_mapping):void =
        SetInputMapping(Player, InputMapping, true)

    # Turns InputMapping off for this player
    RemoveInputMapping<public>(InputMapping:input_mapping):void =
        SetInputMapping(Player, InputMapping, false)

    # The events of a button action (the same object every time for the same action)
    GetInputEvents<public>(ActionToBind:input_action(logic)):input_events(logic) =
        if (Found := (for (W : LogicWatches, W.Action = ActionToBind) { W })[0]):
            Found.Events
        else:
            W := logic_watch{Action := ActionToBind}
            set LogicWatches += array{W}
            set Watches += array{W}
            W.Events

    # The events of a 1D axis action
    GetInputEvents<public>(ActionToBind:input_action(float)):input_events(float) =
        if (Found := (for (W : FloatWatches, W.Action = ActionToBind) { W })[0]):
            Found.Events
        else:
            W := float_watch{Action := ActionToBind}
            set FloatWatches += array{W}
            set Watches += array{W}
            W.Events

    # The events of a 2D / 3D axis action
    GetInputEvents<public>(ActionToBind:input_action(vector3)):input_events(vector3) =
        if (Found := (for (W : VectorWatches, W.Action = ActionToBind) { W })[0]):
            Found.Events
        else:
            W := vector_watch{Action := ActionToBind}
            set VectorWatches += array{W}
            set Watches += array{W}
            W.Events

    Poll<internal>(Now:float):void =
        for (W : Watches):
            W.Poll(Player, Now)

# The input object of Player (made on first use). Fails for a player who has left
GetPlayerInput<public>(Player:player)<decides><transacts>:player_input =
    Player.IsActive[]
    Session := GetSession()
    Current:[player]player_input = if (M := ShimInputs[Session]) then M else map{}
    if (Found := Current[Player]):
        Found
    else:
        New := player_input{Player := Player}
        if (set ShimInputs[Session] = ConcatenateMaps(Current, map{Player => New})) {}
        New

# Starts the UE6 stand-ins once per round (later calls do nothing): the playspace, the per-frame pump (players
# joining / leaving, their stand-in characters, input events), with Root as the parent of the stand-in characters
# (GetFortCharacter). The UE6 game root calls it at play start
StartUE6Shim<public>(Root:entity):void =
    Session := GetSession()
    if (ShimPumping[Session]?):
        return
    if (set ShimPumping[Session] = true) {}
    Space := MakeShimPlayspace()
    EnsureShimCharacters(Root)
    Generation := if (G := ShimGeneration[Session]) then G else 0
    spawn{ PumpShim(Root, Space, Generation) }

# Ends this round's stand-ins (the UE6 game root calls it when it stops). UE6 difference: in the editor every Play In
# Editor run gets the same session (GetSession), so what a run left in the session maps would be found by the next run
# (StartUE6Shim would think it is already running, the old playspace would be reused). This clears them, and the old
# pump stops on its next frame
StopUE6Shim<public>():void =
    Session := GetSession()
    Next := if (G := ShimGeneration[Session]) then G + 1 else 1
    if (set ShimGeneration[Session] = Next) {}
    if (set ShimPumping[Session] = false) {}
    if (set ShimPlayspaces[Session] = false) {}
    if (set ShimInputs[Session] = map{}) {}
    if (set ShimCharacters[Session] = map{}) {}
    if (set ShimViews[Session] = map{}) {}
    UI.UiResetPlayers()

# ---- internals ----

var ShimInputs<internal>:weak_map(session, [player]player_input) = map{}
var ShimPumping<internal>:weak_map(session, logic) = map{}
var ShimGeneration<internal>:weak_map(session, int) = map{}

PumpShim<internal>(Root:entity, Space:fort_playspace, Generation:int)<suspends>:void =
    loop:
        Sleep(0.0)
        # a later StopUE6Shim ends this pump
        if (G := ShimGeneration[GetSession()], G <> Generation):
            break
        # characters first, so a PlayerAddedEvent listener can already find the new player's character
        EnsureShimCharacters(Root)
        Space.Compare()
        Now := GetSimulationElapsedTime()
        if (Inputs := ShimInputs[GetSession()]):
            for (Player -> Input : Inputs, Player.IsActive[]):
                Input.Poll(Now)
        # the viewport copy for DeprojectViewportToWorld / ProjectWorldToViewport
        UpdateShimViews(Space.GetPlayers())
        # the Verse UI stand-in: clicks from the C++ side, then the changed widget trees to it
        UI.UiPumpPlayers()

input_watch<internal> := interface:
    Poll<internal>(Player:player, Now:float):void

logic_watch<internal> := class(input_watch):
    Action<internal>:input_action(logic)
    Events<internal>:input_events(logic) = input_events(logic){}
    var<private> Down:logic = false
    var<private> Since:float = 0.0

    Poll<override>(Player:player, Now:float):void =
        Held := ReadLogicAction(Player, Action)
        if (Held?):
            if (Down?):
                Events.DetectionOngoingEvent.Signal((Player, true, Now - Since))
            else:
                set Down = true
                set Since = Now
                Events.BeginDetectEvent.Signal((Player, true))
                Events.TriggerActivationEvent.Signal((Player, true))
        else if (Down?):
            set Down = false
            Events.EndDetectEvent.Signal((Player, Now - Since))

float_watch<internal> := class(input_watch):
    Action<internal>:input_action(float)
    Events<internal>:input_events(float) = input_events(float){}
    var<private> Active:logic = false
    var<private> Since:float = 0.0

    Poll<override>(Player:player, Now:float):void =
        Value := ReadFloatAction(Player, Action)
        if (Abs(Value) > 0.0001):
            if (not Active?):
                set Active = true
                set Since = Now
                Events.BeginDetectEvent.Signal((Player, Value))
            else:
                Events.DetectionOngoingEvent.Signal((Player, Value, Now - Since))
            Events.TriggerActivationEvent.Signal((Player, Value))
        else if (Active?):
            set Active = false
            Events.EndDetectEvent.Signal((Player, Now - Since))

vector_watch<internal> := class(input_watch):
    Action<internal>:input_action(vector3)
    Events<internal>:input_events(vector3) = input_events(vector3){}
    var<private> Active:logic = false
    var<private> Since:float = 0.0

    Poll<override>(Player:player, Now:float):void =
        Value := ReadVectorAction(Player, Action)
        if (Value.Length() > 0.0001):
            if (not Active?):
                set Active = true
                set Since = Now
                Events.BeginDetectEvent.Signal((Player, Value))
            else:
                Events.DetectionOngoingEvent.Signal((Player, Value, Now - Since))
            Events.TriggerActivationEvent.Signal((Player, Value))
        else if (Active?):
            set Active = false
            Events.EndDetectEvent.Signal((Player, Now - Since))
