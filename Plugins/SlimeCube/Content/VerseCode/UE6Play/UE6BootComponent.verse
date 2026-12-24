using { /Verse.org/Simulation }
using { /Verse.org/SceneGraph }
using { /Verse.org/SpatialMath }
using { /SlimeCubeUE6.com/SlimeCubeGlue }
using { /SlimeCubeUE6.com/SlimeCube/VerseCode/UE6Shim }
using { Package.CharacterSystem }
using { Library.MovementSystem }
using { Impl.CourseSystem }
using { Impl.MapSelectSystem }
using { Library.PlayerSystem }
using { Impl.LightingSystem }
using { Impl.GimmickSystem }
using { Impl.GimmickSystem.CameraExperimentalKit }

# UE6 only. Starts what UEFN gives for free, so the UEFN edition's game (Game / Lobby / Result / Loadout / Course_Map_<id>
# placed in the level, run by flow_game_component) plays unchanged:
#   - the UE6 stand-ins (StartUE6Shim: players, input, UI, playspace)
#   - a camera that follows the player's body (UEFN's character camera is a Fortnite device that UE6 does not have),
#     unless a fixed view (result stage) has been set on the controller
# Placement: one top-level entity in the level with only this component. Log lines start with "SC|boot".
ue6_boot_component<public> := class<final_super>(component):

    OnBeginSimulation<override>():void =
        (super:)OnBeginSimulation()
        StartUE6Shim(Entity)
        Print("SC|boot|shim started")

    OnEndSimulation<override>():void =
        StopUE6Shim()
        (super:)OnEndSimulation()

    OnSimulate<override>()<suspends>:void =
        var NextLog:float = 1.0
        loop:
            Sleep(0.0)
            Now := GetSimulationElapsedTime()
            Command := TakeDebugCommand()
            if (Command <> ""):
                RunDebugCommand(Command)
            if (Space := Entity.GetPlayspaceForEntity[]):
                for (P : Space.GetPlayers(), Motor := Entity.FindCharacterMotorFor[P]):
                    Feet := Motor.Entity.GetGlobalTransform().Translation
                    Took := SetCameraTarget(Feet.Forward, Feet.Left, Feet.Up)
                    if (Now >= NextLog):
                        Print("SC|pos|f={Feet.Forward} l={Feet.Left} u={Feet.Up} cam={Took}")
            if (Now >= NextLog):
                set NextLog = Now + 1.0

    # Debug commands from tools (SlimeCubeVirtualInput.SendDebugCommand), for checks that would otherwise need a whole
    # course played: "goal" puts every playing player onto the crystal of their map, "start" back on its start,
    # "look <preset>" shows that time of day wherever they are ("look auto" gives it back to the maps),
    # "launch" throws them straight up and "dash" makes them dash (both to see the camera react),
    # "play <MapId>" starts that map for every player in the lobby (a locked map is unlocked by a 999 s record of the map it requires)
    RunDebugCommand<private>(Command:string):void =
        Print("SC|boot|debug {Command}")
        if (Command.Length > 5, Command.Slice[0, 5] = "play ", MapId := Command.Slice[5]):
            PlayMap(MapId)
        if (Command = "walk"):
            if (Space := Entity.GetPlayspaceForEntity[]):
                for (P : Space.GetPlayers(), Motor := Entity.FindCharacterMotorFor[P]):
                    if (Walk := Motor.FindCharacterWalk[]):
                        In := Walk.GetMoveInput()
                        Dir := Walk.GetInputDirection()
                        Print("SC|boot|walk input F {In.Forward} L {In.Left} -> direction F {Dir.Forward} L {Dir.Left}")
                    if (Character := P.GetFortCharacter[]):
                        View := Character.GetViewDirection()
                        Print("SC|boot|view F {View.Forward} L {View.Left} U {View.Up}")
                    Facing := Motor.GetBodyFacing()
                    Print("SC|boot|facing F {Facing.Forward} L {Facing.Left}")
        if (Command = "lighting"):
            if (World := Entity.GetSimulationEntity[]):
                for (Lighting : World.FindDescendantComponents(lighting_component)):
                    Print("SC|boot|lighting {Lighting.GetPresetName()}")
        if (Command.Length > 5, Command.Slice[0, 5] = "look ", Name := Command.Slice[5]):
            if (World := Entity.GetSimulationEntity[]):
                for (Lighting : World.FindDescendantComponents(lighting_component)):
                    Lighting.SetPresetOverride(if (Name = "auto") then "" else Name)
        if (Command = "gravity"):
            GoToGravityZone()
        if (Command = "cross"):
            C := CrossProduct(vector3{Up := 1.0}, vector3{Forward := 1.0})
            Print("SC|boot|cross(Up, Forward) = F {C.Forward} L {C.Left} U {C.Up}")
        if (Space := Entity.GetPlayspaceForEntity[]):
            for (P : Space.GetPlayers(), Motor := Entity.FindCharacterMotorFor[P], Map := Entity.FindCourseMapOf[P]):
                if (Command = "goal"):
                    for (Crystal : Map.Entity.FindDescendantComponents(course_crystal_component)):
                        Motor.TeleportTo(Crystal.Entity.GetGlobalTransform().Translation)
                        Motor.SetVelocity(vector3{})
                else if (Command = "launch"):
                    Motor.SetVelocity(vector3{Up := 1600.0})
                else if (Command = "dash", Dash := Motor.Entity.GetComponent[character_dash_component]):
                    # The dash normally needs an item
                    Grant := Motor.AddModifier(character_modifier{GrantsDash := true})
                    Done := Dash.Dash()
                    Grant.Cancel()
                    Print("SC|boot|dash {if (Done?) then "done" else "refused"}")
                else if (Command = "start"):
                    for (Start : Map.Entity.FindDescendantComponents(course_start_component)):
                        Motor.TeleportTo(Start.GetSpawnPosition())
                        Motor.SetVelocity(vector3{})

    PlayMap<private>(MapId:string):void =
        if (World := Entity.GetSimulationEntity[], Space := Entity.GetPlayspaceForEntity[]):
            for (Select : World.FindDescendantComponents(map_select_component), Map : Select.GetMaps(), Map.MapId = MapId):
                for (P : Space.GetPlayers()):
                    if (not Select.IsUnlockedFor[P, Map], Record := Entity.FindCourseRecord[]):
                        Record.RecordTime(P, Map.RequiresMapId, 999.0)
                    Sent := Select.ChooseMap(P, Map)
                    Print("SC|boot|play {MapId}: {if (Sent?) then "started" else "not started (not in the lobby?)"}")
                    if (Sent?):
                        spawn{CloseSelectAfterLeaving(Select, P)}

    CloseSelectAfterLeaving<private>(Select:map_select_component, P:player)<suspends>:void =
        Select.AwaitLeftLobby(P)
        Select.HideFor(P)

    # Debug: puts every playing player into the first gravity zone of their map that turns the camera
    GoToGravityZone<private>():void =
        Print("SC|boot|gravity: looking")
        if (Space := Entity.GetPlayspaceForEntity[]):
            for (P : Space.GetPlayers()):
                if (Motor := Entity.FindCharacterMotorFor[P]):
                    if (Map := Entity.FindCourseMapOf[P]):
                        Zones := for (Zone : Map.Entity.FindDescendantComponents(gimmick_gravity_zone_component)):
                            Zone
                        Cameras := for (Camera : Map.Entity.FindDescendantComponents(gimmick_gravity_camera_component)):
                            Camera
                        Turning := for (Zone : Zones, Zone.AffectsCamera?):
                            Zone
                        Print("SC|boot|gravity zones {Zones.Length}, turning the camera {Turning.Length}, camera parts {Cameras.Length}")
                        if (Zone := Turning[0]):
                            At := Zone.Entity.GetGlobalTransform().Translation
                            Print("SC|boot|gravity to f={At.Forward} l={At.Left} u={At.Up}")
                            Motor.TeleportTo(At)
                            Motor.SetVelocity(vector3{})
                    else:
                        Print("SC|boot|gravity: not in a map")
                else:
                    Print("SC|boot|gravity: no body")
