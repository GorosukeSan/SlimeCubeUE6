using { /Verse.org/SceneGraph }
using { /Verse.org/Simulation }
using { /Verse.org/SpatialMath }
using { /SlimeCubeUE6.com/SlimeCubeGlue }
using { Library.PlayerSystem }
using { Library.SceneGraphSystem }
using { Library.CharacterSystem }
using { AvatarSystem }
using { AvatarSystem.TooltipKit }
using { CoreSystem }

# What it does: lets the owner's camera react to the body's movement
#   Dash: trembles, and falls back for a moment. Wall kick: trembles a little. Landing: sinks by the landing speed. Very fast (a swing, a wind): falls back
#   It moves only the picture: an offset on the owner's camera rig (the glue's SetCameraFeel), so neither the aim nor the direction the walk input
#   goes changes. A view shown instead of the rig (a gravity zone, the result) does not react
#   Also turns the owner's view on request (core_view_turner): at the start of a run, and when leaving a gravity zone
# UE6 edition: UE6 has no Scene Graph camera in the public tree, so the offset goes to the C++ camera rig. The rest is the same as UEFN
# Placement: Char_Fx directly under the body (root) of PF_Character (with avatar_move_fx_component)
# When: while the owner is playing (core_playing_tag); turning the view, at any time
# The amounts are in AvatarCameraFeelTheme.verse
avatar_camera_feel_component<public> := class<final_super>(component, core_view_turner):

    # Strength of all reactions (0 = off)
    @editable_number(float):
        ToolTip := CameraFeelStrengthToolTip
        Categories := array{CameraFeelCategory}
        MinValue := option{0.0}
        MaxValue := option{2.0}
    Strength<public>:float = 1.0

    var<private> Subscriptions:[]cancelable = array{}
    var<private> Motor:?character_motor_component = false
    var<private> Owner:?player = false
    # Shake strength (0 to 1), and how far the camera has fallen back / sunk now (cm)
    var<private> Shake:float = 0.0
    var<private> PullCm:float = 0.0
    var<private> DipCm:float = 0.0
    var<private> Clock:float = 0.0
    # How fast the body was falling after its last move (cm/s, 0 while rising)
    var<private> FallSpeed:float = 0.0
    # Whether the camera is at its usual place (nothing to write)
    var<private> AtRest:logic = true

    OnSimulate<override>()<suspends>:void =
        if (Strength > 0.0, Body := Entity.FindCharacterMotorAbove[], Player := Body.FindOwner[]):
            set Motor = option{Body}
            set Owner = option{Player}
            set Subscriptions = array{Body.ActionEvent.Subscribe(OnAction), Body.LandedEvent.Subscribe(OnLanded), Body.PostMoveEvent.Subscribe(OnPostMove)}

    OnEndSimulation<override>():void =
        for (Each : Subscriptions):
            Each.Cancel()
        set Subscriptions = array{}
        if (Player := Owner?):
            Took := SetCameraFeel(Player, 0.0, 0.0, 0.0, 0.0)
        (super:)OnEndSimulation()

    OnAction<private>(Action:character_action):void =
        case (Action):
            character_action.Dashed =>
                AddShake(CameraShakeDash())
                set PullCm = Max(PullCm, CameraPullDashCm())
            character_action.WallKicked =>
                AddShake(CameraShakeWallKick())
            _ =>
                {}

    OnLanded<private>(SpeedCmPerSecond:float):void =
        # The event says 0 when the last move ran into the floor and lost its speed there, so the speed from the frame before counts too
        Speed := Max(SpeedCmPerSecond, FallSpeed)
        Hardness := Clamp((Speed - CameraDipMinSpeed()) / (CameraDipFullSpeed() - CameraDipMinSpeed()), 0.0, 1.0)
        set DipCm = Max(DipCm, CameraDipCm() * Hardness)
        AddShake(CameraShakeHardLanding() * Hardness * Hardness)

    AddShake<private>(Amount:float):void =
        set Shake = Min(Shake + Amount, 1.0)

    # Every frame, after the body has moved
    OnPostMove<private>(DeltaTime:float):void =
        if (Player := Owner?, Player.HasPlayerTag[core_playing_tag], Body := Motor?):
            set Clock += DeltaTime
            set FallSpeed = Max(-Body.GetBodyVelocity().Up, 0.0)
            set Shake = Max(Shake - CameraShakeFadePerSecond() * DeltaTime, 0.0)
            Fast := Clamp((Body.GetVelocity().Length() - CameraPullMinSpeed()) / (CameraPullFullSpeed() - CameraPullMinSpeed()), 0.0, 1.0)
            set PullCm = Toward(PullCm, CameraPullFastCm() * Fast, CameraPullEase() * DeltaTime)
            set DipCm = Toward(DipCm, 0.0, CameraDipEase() * DeltaTime)
            Write()
        else:
            set FallSpeed = 0.0
            set Shake = 0.0
            set PullCm = 0.0
            set DipCm = 0.0
            Write()

    TurnViewTo<override>(Direction:vector3):void =
        if (Body := Entity.FindCharacterMotorAbove[], Player := Body.FindOwner[]):
            Took := SetViewDirection(Player, Direction.Forward, Direction.Left, Direction.Up)

    # Moves From a part (Ratio) of the way to Goal; the last bit at once, so that it does come to rest
    Toward<private>(From:float, Goal:float, Ratio:float)<transacts>:float =
        if (Abs(Goal - From) < 0.5) then Goal else From + (Goal - From) * Clamp(Ratio, 0.0, 1.0)

    Write<private>():void =
        Resting := logic{Shake = 0.0, PullCm = 0.0, DipCm = 0.0}
        if (not Resting? or not AtRest?):
            set AtRest = Resting
            # Squared: strong at first, then dying away softly
            Power := Shake * Shake * Strength
            Phase := Clock * CameraShakeHz() * 2.0 * PiFloat
            Side := Sin(Phase) * 0.7 + Sin(Phase * 1.7 + 0.9) * 0.3
            Lift := Sin(Phase * 1.3 + 2.1) * 0.7 + Sin(Phase * 2.1 + 0.4) * 0.3
            if (Player := Owner?):
                Back := -PullCm * Strength
                Left := Side * CameraShakeMoveCm() * Power
                Up := Lift * CameraShakeMoveCm() * Power - DipCm * Strength
                Took := SetCameraFeel(Player, Back, Left, Up, Sin(Phase * 0.8 + 1.2) * CameraShakeRollDegrees() * Power)
