using { /Verse.org/Simulation }
using { /Verse.org/SceneGraph }
using { /Verse.org/SpatialMath }
using { /SlimeCubeUE6.com/SlimeCubeGlue }
using { /SlimeCubeUE6.com/SlimeCube/VersePrefab/Game }
using { /SlimeCubeUE6.com/SlimeCube/VersePrefab/Map }
using { /SlimeCubeUE6.com/SlimeCube/VerseCode/UE6Shim }
using { Library.PlayerSystem }
using { Package.LoadoutSystem }
using { Package.CharacterSystem }
using { Impl.CoreSystem }
using { Impl.CourseSystem }
using { Impl.CoreSystem.TagKit }

# UE6 only. A small game root that plays one map of the UEFN edition with the UEFN edition's own prefabs, while the
# UEFN game flow (lobby, map select, HUD, results: flow_game_component and the UI behind it) is not ported yet.
# What it does: starts the UE6 stand-ins (StartUE6Shim), puts the map prefab under this entity, gives every player the
#   character prefab (player_manager_component + loadout_component, the same parts the UEFN game uses) and the playing
#   state (core_playing_tag), keeps the camera rig on the player's body, sends the body back to the map's start when it
#   falls, and restarts the run a few seconds after the crystal is touched.
# Placement: one entity in the level with this component (the level also needs a PlayerStart). Log lines start with "SC|".
ue6_play_component<public> := class<final_super>(component):

    # The map to play (a VersePrefab/Map prefab of the UEFN edition). Not @editable: a level under /Game cannot save a
    # reference to the plugin's prefab classes (PKG_NotExternallyReferenceable)
    MapPrefab<public>:concrete_subtype(entity) = PF_Map_m01

    # The player's body (the UEFN edition's character prefab)
    CharacterPrefab<public>:concrete_subtype(entity) = PF_Character

    # A body this far below the start falls back to the start (cm)
    @editable
    FallDepthCm<public>:float = 1500.0

    # Seconds between touching the crystal and starting again
    @editable
    RestartSeconds<public>:float = 3.0

    Playing<private>:player_tag_holder = player_tag_holder{}
    var<private> Map:?entity = false
    var<private> Tagged:[]player = array{}
    var<private> Placed:[]player = array{}
    var<private> RunStart:float = 0.0
    var<private> ClearedAt:float = -1.0

    OnBeginSimulation<override>():void =
        (super:)OnBeginSimulation()
        StartUE6Shim(Entity)
        Manager := player_manager_component{Entity := Entity}
        Loadout := loadout_component{Entity := Entity, Prefab := CharacterPrefab, ApplyToEveryone := true, ActiveOnBegin := true}
        Entity.AddComponents(array{Manager, Loadout})
        NewMap := MapPrefab{}
        Entity.AddEntities(array{NewMap})
        set Map = option{NewMap}
        Print("SC|play|map added")

    OnEndSimulation<override>():void =
        Playing.RemoveAll()
        (super:)OnEndSimulation()

    OnSimulate<override>()<suspends>:void =
        Sleep(0.0)
        if (M := Map?):
            Starts := for (S : M.FindDescendantComponents(course_start_component)):
                S
            Crystals := for (C : M.FindDescendantComponents(course_crystal_component)):
                C
            Print("SC|play|starts={Starts.Length} crystals={Crystals.Length}")
            for (Crystal : Crystals):
                Crystal.TouchedEvent.Subscribe(OnCrystal)
        set RunStart = GetSimulationElapsedTime()
        var NextLog:float = RunStart + 1.0
        loop:
            Sleep(0.0)
            Now := GetSimulationElapsedTime()
            TagNewPlayers()
            if (ClearedAt >= 0.0, Now >= ClearedAt + RestartSeconds):
                set ClearedAt = -1.0
                set RunStart = Now
                SendAllToStart()
                Print("SC|restart")
            for (P : Tagged, Motor := Entity.FindCharacterMotorFor[P]):
                if (not Placed.Find[P], Start := FindStart[]):
                    set Placed += array{P}
                    Motor.TeleportTo(Start.GetSpawnPosition())
                    Motor.SetVelocity(vector3{})
                    Print("SC|play|body placed at start")
                Feet := Motor.Entity.GetGlobalTransform().Translation
                Took := SetCameraTarget(Feet.Forward, Feet.Left, Feet.Up)
                if (Start := FindStart[], Feet.Up < Start.GetSpawnPosition().Up - FallDepthCm):
                    Motor.TeleportTo(Start.GetSpawnPosition())
                    Motor.SetVelocity(vector3{})
                    Print("SC|fall")
                if (Now >= NextLog):
                    Print("SC|pos|f={Feet.Forward} l={Feet.Left} u={Feet.Up} cam={Took}")
            if (Now >= NextLog):
                set NextLog += 1.0


    TagNewPlayers<private>():void =
        if (Space := Entity.GetPlayspaceForEntity[]):
            for (P : Space.GetPlayers(), not Tagged.Find[P]):
                Playing.Add(P, core_playing_tag{})
                set Tagged += array{P}
                Print("SC|play|player tagged")

    OnCrystal<private>(Agent:agent):void =
        if (ClearedAt < 0.0):
            Now := GetSimulationElapsedTime()
            set ClearedAt = Now
            Tenths := if (V := Floor[(Now - RunStart) * 10.0]) then V else 0
            Print("SC|goal|time={Tenths}")

    SendAllToStart<private>():void =
        if (Start := FindStart[]):
            for (P : Tagged, Motor := Entity.FindCharacterMotorFor[P]):
                Motor.TeleportTo(Start.GetSpawnPosition())
                Motor.SetVelocity(vector3{})

    FindStart<private>()<decides><transacts>:course_start_component =
        M := Map?
        Starts := for (S : M.FindDescendantComponents(course_start_component)):
            S
        Starts[0]
