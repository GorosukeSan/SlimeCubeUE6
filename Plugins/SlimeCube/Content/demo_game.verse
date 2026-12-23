using { /Verse.org/Verse }
using { /Verse.org/Simulation }
using { /Verse.org/SceneGraph }
using { /Verse.org/SpatialMath }
using { /Verse.org/Assets }
using { /SlimeCubeUE6.com/SlimeCubeGlue }

# First playable slice (pipeline check): a cube avatar that walks and jumps over a small course to a crystal.
# Everything is Scene Graph: the course blocks, the crystal and the avatar are entities made here at play start.
# The avatar is moved by this component with collision queries (no physics body); input, camera and HUD go
# through the C++ glue. Log lines start with "SC|".
demo_game_component<public> := class<final_super>(component):

    @editable
    var MoveSpeed<public>:float = 600.0
    @editable
    var JumpSpeed<public>:float = 900.0
    @editable
    var Gravity<public>:float = 2400.0
    @editable
    var CellSize<public>:float = 100.0

    # half size of the avatar's collision box (cm)
    Half:float = 40.0

    var Avatar:?entity = false
    var Box:?collision_box = false
    var Pos:vector3 = vector3{}
    var StartPos:vector3 = vector3{}
    var GoalPos:vector3 = vector3{}
    var VelUp:float = 0.0
    var Grounded:logic = false
    var SeenJumps:int = 0
    var RunStart:float = 0.0
    var Cleared:logic = false
    var ClearedAt:float = 0.0
    var DbgHit:string = "none"

    OnSimulate<override>()<suspends>:void =
        BuildStage()
        NewBox := collision_box{Extents := vector3{Forward := Half, Left := Half, Up := Half}}
        set Box = option{NewBox}
        Sleep(0.0)
        Respawn(GetSimulationElapsedTime())
        Print("SC|start|cells=1 speed={MoveSpeed}")
        Players := GetEnginePlayers()
        Active := for (P : Players, P.IsActive[]) { P }
        Print("SC|players|count={Players.Length} active={Active.Length}")
        var Prev:float = GetSimulationElapsedTime()
        var NextLog:float = Prev + 1.0
        var NextHud:float = Prev
        loop:
            Sleep(0.0)
            Now := GetSimulationElapsedTime()
            DT := Min(Now - Prev, 0.05)
            set Prev = Now
            if (Cleared?):
                if (Now >= ClearedAt + 3.0):
                    Respawn(Now)
                    Print("SC|restart")
            else:
                Step(DT)
                CheckGoal(Now)
                if (Pos.Up < StartPos.Up - 1500.0):
                    Print("SC|fall")
                    Respawn(Now)
            Show()
            if (Now >= NextHud):
                set NextHud = Now + 0.1
                PushHud(Now)
            if (Now >= NextLog):
                set NextLog += 1.0
                G := if (Grounded?) then 1 else 0
                Print("SC|pos|f={Pos.Forward} l={Pos.Left} u={Pos.Up} grounded={G} hit={DbgHit}")

    # --- stage ---------------------------------------------------------------------------------------------------

    BuildStage():void =
        Base := Entity.GetGlobalTransform().Translation
        var Count:int = 0
        # start deck: 6 x 3 cells at height 0
        for (F := 0..5, L := -1..1):
            MakeBlock(Base, F, L, 0)
            set Count += 1
        # a two cell gap, then a raised deck: 4 x 3 cells one cell up
        for (F := 8..11, L := -1..1):
            MakeBlock(Base, F, L, 1)
            set Count += 1
        set StartPos = vector3{Forward := Base.Forward + CellSize, Left := Base.Left, Up := Base.Up + CellSize * 0.5 + Half + 1.0}
        set GoalPos = vector3{Forward := Base.Forward + CellSize * 11.0, Left := Base.Left, Up := Base.Up + CellSize * 2.5}
        MakeCrystal(GoalPos)
        A := MakeBox(StartPos, Half * 2.0 / CellSize, false, VerseAsset.Material.M_Tile_White{})
        set Avatar = option{A}
        Print("SC|stage|blocks={Count}")

    # Blocks use the UEFN edition's own assets (SM_Box with a material per block kind), so the two look the same.
    MakeBlock(Base:vector3, F:int, L:int, U:int):void =
        Where := vector3{Forward := Base.Forward + CellSize * F, Left := Base.Left + CellSize * L, Up := Base.Up + CellSize * U}
        Mat:material = if (U = 0 and F = 1 and L = 0) then VerseAsset.Material.M_Block_Start{} else VerseAsset.Material.M_Tile_Gray{}
        MakeBox(Where, 1.0, true, Mat)

    # Where is the box's centre. SM_Box has its origin at the bottom centre, so the mesh goes half a box lower.
    MakeBox(Where:vector3, Scale:float, Solid:logic, Mat:material):entity =
        E := entity{}
        M := VerseAsset.Mesh.SM_Box{Entity := E}
        set M.BoxMat = Mat
        E.AddComponents(array{M})
        Entity.AddEntities(array{E})
        Bottom := vector3{Forward := Where.Forward, Left := Where.Left, Up := Where.Up - CellSize * 0.5 * Scale}
        E.SetGlobalTransform(transform{Translation := Bottom, Scale := vector3{Forward := Scale, Left := Scale, Up := Scale}})
        set M.Collidable = Solid
        E

    MakeCrystal(Where:vector3):void =
        E := entity{}
        M := VerseAsset.Mesh.SM_Crystal{Entity := E}
        E.AddComponents(array{M})
        Entity.AddEntities(array{E})
        E.SetGlobalTransform(transform{Translation := Where})
        set M.Collidable = false

    # --- avatar --------------------------------------------------------------------------------------------------

    Respawn(Now:float):void =
        set Pos = StartPos
        set VelUp = 0.0
        set Grounded = false
        set Cleared = false
        set RunStart = Now
        set SeenJumps = GetJumpPresses()

    Step(DT:float):void =
        Yaw := GetViewYawDegrees() * 0.017453292
        F := GetMoveForward()
        R := GetMoveRight()
        C := Cos(Yaw)
        S := Sin(Yaw)
        # view yaw turns right when positive; Verse Left is the opposite of the engine's Y
        VF := (F * C - R * S) * MoveSpeed
        VL := (-F * S - R * C) * MoveSpeed
        Jumps := GetJumpPresses()
        if (Jumps > SeenJumps):
            set SeenJumps = Jumps
            if (Grounded?):
                set VelUp = JumpSpeed
                set Grounded = false
                Print("SC|jump")
        set VelUp -= Gravity * DT
        SlideAxis(0, VF * DT)
        SlideAxis(1, VL * DT)
        Want := VelUp * DT
        Moved := SlideAxis(2, Want)
        if (Want < 0.0, Moved > Want + 0.01):
            if (not Grounded?):
                Print("SC|land|u={Pos.Up}")
            set Grounded = true
            set VelUp = 0.0
        else if (Want > 0.0, Moved < Want - 0.01):
            set VelUp = 0.0
        else if (Want < -0.5):
            set Grounded = false

    # Moves along one axis (0 Forward, 1 Left, 2 Up) by up to D, stopping short of the first solid thing. Returns the move made.
    SlideAxis(Axis:int, D:float):float =
        Dist := Abs(D)
        if (Dist < 0.0001):
            return 0.0
        Delta := AxisVector(Axis, D)
        var Best:float = Dist
        if (A := Avatar?, B := Box?):
            for (H : A.FindSweepHits(Delta, transform{Translation := Pos}, B), H.TargetComponent.Entity <> A):
                if (H.SourceHitDistance < Best):
                    set Best = H.SourceHitDistance
                    if (Axis = 2):
                        T := H.TargetComponent.Entity.GetGlobalTransform().Translation
                        set DbgHit = "d={H.SourceHitDistance} at f={T.Forward} u={T.Up} n={H.ContactNormal.Up}"
        # keep a small skin only when something is in the way
        Allowed := if (Best < Dist) then Max(Best - 0.5, 0.0) else Dist
        Made := D * (Allowed / Dist)
        Step3 := AxisVector(Axis, Made)
        set Pos = vector3{Forward := Pos.Forward + Step3.Forward, Left := Pos.Left + Step3.Left, Up := Pos.Up + Step3.Up}
        Made

    AxisVector(Axis:int, D:float)<computes>:vector3 =
        if (Axis = 0) then vector3{Forward := D, Left := 0.0, Up := 0.0}
        else if (Axis = 1) then vector3{Forward := 0.0, Left := D, Up := 0.0}
        else vector3{Forward := 0.0, Left := 0.0, Up := D}

    CheckGoal(Now:float):void =
        DF := Pos.Forward - GoalPos.Forward
        DL := Pos.Left - GoalPos.Left
        DU := Pos.Up - GoalPos.Up
        if (DF * DF + DL * DL + DU * DU < 130.0 * 130.0):
            set Cleared = true
            set ClearedAt = Now
            Print("SC|goal|time={Tenths(Now - RunStart)}")
            SetHudTexts(TimeString(Now - RunStart), "CLEAR!")

    Show():void =
        if (A := Avatar?):
            Scale := Half * 2.0 / CellSize
            Bottom := vector3{Forward := Pos.Forward, Left := Pos.Left, Up := Pos.Up - Half}
            A.SetGlobalTransform(transform{Translation := Bottom, Scale := vector3{Forward := Scale, Left := Scale, Up := Scale}})
        SetCameraTarget(Pos.Forward, Pos.Left, Pos.Up)

    PushHud(Now:float):void =
        if (not Cleared?):
            SetHudTexts(TimeString(Now - RunStart), "Reach the crystal")

    # time in tenths of a second, as an int (floats print with six decimals)
    Tenths(T:float)<transacts>:int =
        if (V := Floor[T * 10.0]) then V else 0

    TimeString(T:float)<transacts>:string =
        V := Tenths(T)
        if (Whole := Floor[V * 0.1], Part := Mod[V, 10]) then "{Whole}.{Part}" else "{V}"
