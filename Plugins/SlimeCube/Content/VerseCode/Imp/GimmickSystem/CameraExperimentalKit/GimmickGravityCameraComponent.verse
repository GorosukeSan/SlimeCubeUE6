using { /Verse.org/SceneGraph }
using { /Verse.org/Simulation }
using { /Verse.org/SpatialMath }
using { Library.SceneGraphSystem }
using { Library.CharacterSystem }
using { Library.CharacterSystem.MoveKit }
using { /SlimeCubeUE6.com/SlimeCubeGlue }
using { GimmickSystem }
using { GimmickSystem.TooltipKit }

# What it does: turns the view of a player whose body is inside a gravity zone so that the zone's pull points to the bottom of the screen
#   (only when the zone's AffectsCamera is on). While the body is inside, a camera of its own follows the body, looking along the level's Forward axis
#   (from the side, along the level's Right axis, when the pull is Forward or Back) with the screen turned so that the body's up is the screen's up.
#   The walk input follows this camera while it shows (character_walk_component.SetViewOverride). Leaving the zone returns the usual camera.
# Placement: the gravity zone's entity (same entity as gimmick_gravity_zone_component). Written by the level editor's push (kind gravity)
# When: from the zone's EnteredEvent to its LeftEvent, per player
# UE6 edition: UE6 has no Scene Graph camera, so the view is set through the C++ glue (ShowOrientedView every frame, ClearFixedView on leaving).
#   Same settings and behavior as UEFN; Priority is kept for the same fields but not used (the glue has one view per player).
# Requires / notes: a zone that pulls Down never changes the camera
gimmick_gravity_camera_component<public> := class<final_super>(component):

    # Priority over other cameras (higher wins). Not used in UE6 (kept so prefabs keep their values). Default 20
    @editable:
        ToolTip := GravityCameraPriorityToolTip
        Categories := array{GravityCameraCategory}
    Priority<public>:int = 20
    # Distance from the body to the camera (cm). Default 750
    @editable:
        ToolTip := GravityCameraDistanceToolTip
        Categories := array{GravityCameraCategory}
    DistanceCm<public>:float = 750.0
    # Field of view (degrees). Default 90
    @editable:
        ToolTip := GravityCameraFovToolTip
        Categories := array{GravityCameraCategory}
    FieldOfViewDegrees<public>:float = 90.0

    # Seconds the view takes to turn in and out
    BlendSeconds<private>:float = 0.35

    var<private> EnteredSubscription:?cancelable = false
    var<private> LeftSubscription:?cancelable = false
    # Per player: the generation of their current follow (a newer one, or leaving, ends the older follow)
    var<private> Generations:[player]int = map{}
    var<private> NextGeneration:int = 1

    OnBeginSimulation<override>():void =
        (super:)OnBeginSimulation()
        if (Zone := Entity.GetComponent[gimmick_gravity_zone_component]):
            set EnteredSubscription = option{Zone.EnteredEvent.Subscribe(OnEntered)}
            set LeftSubscription = option{Zone.LeftEvent.Subscribe(OnLeft)}
        else:
            Print("[gimmick_gravity_camera_component] No gimmick_gravity_zone_component on the same entity")

    OnEndSimulation<override>():void =
        EnteredSubscription.CancelIfSet()
        LeftSubscription.CancelIfSet()
        set EnteredSubscription = false
        set LeftSubscription = false
        for (Player -> Generation : Generations):
            ClearFixedView(Player)
        set Generations = map{}
        (super:)OnEndSimulation()

    OnEntered<private>(Motor:character_motor_component):void =
        if:
            Zone := Entity.GetComponent[gimmick_gravity_zone_component]
            Zone.AffectsCamera?
            Zone.Direction <> gimmick_zone_direction.Down
            Player := Motor.FindOwner[]
        then:
            Attach(Player, Motor, Zone)

    OnLeft<private>(Motor:character_motor_component):void =
        if (Player := Motor.FindOwner[], Generations[Player]):
            Detach(Player)
            if (Walk := Motor.FindCharacterWalk[]):
                Walk.SetViewOverride(false)

    Attach<private>(Player:player, Motor:character_motor_component, Zone:gimmick_gravity_zone_component):void =
        Generation := NextGeneration
        set NextGeneration += 1
        if (set Generations[Player] = Generation) {}
        if (Walk := Motor.FindCharacterWalk[]):
            Walk.SetViewOverride(option{GravityViewFront(Zone.Direction)})
        Show(Player, Motor, Zone, BlendSeconds)
        spawn{Follow(Player, Motor, Zone, Generation)}

    Detach<private>(Player:player):void =
        if (Generations[Player]):
            ClearFixedView(Player)
        set Generations = Generations.RemoveKey(Player)

    # Keeps the view behind the body until the player leaves or enters another zone
    Follow<private>(Player:player, Motor:character_motor_component, Zone:gimmick_gravity_zone_component, Generation:int)<suspends>:void =
        loop:
            Sleep(0.0)
            if (Current := Generations[Player], Current = Generation, Player.IsActive[]):
                Show(Player, Motor, Zone, 0.0)
            else:
                break

    # Where the camera sits and how it is turned for this zone's pull: looking along GravityViewFront with the body's up as the screen's up
    Show<private>(Player:player, Motor:character_motor_component, Zone:gimmick_gravity_zone_component, Blend:float):void =
        Up := Zone.GetPullDirection() * -1.0
        Front := GravityViewFront(Zone.Direction)
        At := Motor.GetCenter() + Up * 100.0 - Front * DistanceCm
        ShowOrientedView(Player, At.Forward, At.Left, At.Up, Front.Forward, Front.Left, Front.Up, Up.Forward, Up.Left, Up.Up,
            Clamp(FieldOfViewDegrees, 1.0, 179.0), Blend)

# World direction the gravity camera looks along: the level's Forward axis, or its Right axis when the pull itself is Forward or Back
GravityViewFront<internal>(Direction:gimmick_zone_direction)<transacts>:vector3 =
    case (Direction):
        gimmick_zone_direction.Forward => vector3{Left := -1.0}
        gimmick_zone_direction.Back => vector3{Left := -1.0}
        _ => vector3{Forward := 1.0}
