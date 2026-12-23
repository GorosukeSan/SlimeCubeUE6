using { /Verse.org/Simulation }
using { /Verse.org/SceneGraph }
using { /Verse.org/SpatialMath }
using { /UnrealEngine.com/Temporary/SpatialMath }
using { /SlimeCubeUE6.com/SlimeCubeGlue }

# UE6 stand-in for UEFN's /Fortnite.com/Characters (fort_character and GetFortCharacter).
# UE6 has no Fortnite character. The shared code only uses it as "where the player is in the world" and "where the
# player looks" (the game's real body is the custom character, an entity moved by character_motor_component). So each
# player gets a plain anchor entity under the root given to StartUE6Shim, placed at the level's PlayerStart, and the
# view comes from the player's camera through the C++ glue.
# Not simulated: velocity is only remembered, stasis / hide only set flags, the Jumped / Crouched / Sprinted /
# Eliminated events never fire, and IsOnGround always succeeds (the anchor stands still).

# Same members as UEFN's stasis_args
stasis_args<public> := struct:
    AllowTurning<public>:logic = true
    AllowFalling<public>:logic = true
    AllowEmotes<public>:logic = true

# Same members as UEFN's elimination_result
elimination_result<public> := struct:
    EliminatedCharacter<public>:fort_character
    EliminatingCharacter<public>:?fort_character = false

fort_character<public> := class<unique>:
    # The player (or other agent) this character belongs to
    Agent<public>:agent
    # The anchor entity that stands for the character in the world
    Body<public>:entity
    var<private> Velocity:(/Verse.org/SpatialMath:)vector3 = (/Verse.org/SpatialMath:)vector3{}
    var<private> Hidden:logic = false
    var<private> InStasis:logic = false
    JumpedEventInternal<private>:event(fort_character) = event(fort_character){}
    CrouchedEventInternal<private>:event(tuple(fort_character, logic)) = event(tuple(fort_character, logic)){}
    SprintedEventInternal<private>:event(tuple(fort_character, logic)) = event(tuple(fort_character, logic)){}
    EliminatedEventInternal<private>:event(elimination_result) = event(elimination_result){}

    EliminatedEvent<public>():listenable(elimination_result) = EliminatedEventInternal
    JumpedEvent<public>():listenable(fort_character) = JumpedEventInternal
    CrouchedEvent<public>():listenable(tuple(fort_character, logic)) = CrouchedEventInternal
    SprintedEvent<public>():listenable(tuple(fort_character, logic)) = SprintedEventInternal

    # Where the player's camera looks
    GetViewRotation<public>()<transacts>:(/UnrealEngine.com/Temporary/SpatialMath:)rotation =
        (/UnrealEngine.com/Temporary/SpatialMath:)FromRotation(ViewTransform().Rotation)

    # Where the player's camera is
    GetViewLocation<public>()<transacts>:(/UnrealEngine.com/Temporary/SpatialMath:)vector3 =
        (/UnrealEngine.com/Temporary/SpatialMath:)FromVector3(ViewTransform().Translation)

    # The anchor's transform (UEFN: positional.GetTransform)
    GetTransform<public>()<transacts>:(/UnrealEngine.com/Temporary/SpatialMath:)transform =
        (/UnrealEngine.com/Temporary/SpatialMath:)FromTransform(Body.GetGlobalTransform())

    IsActive<public>()<transacts><decides>:void =
        player[Agent].IsActive[]

    IsDownButNotOut<public>()<transacts><decides>:void = false?
    IsCrouching<public>()<transacts><decides>:void = false?
    IsOnGround<public>()<transacts><decides>:void = true?
    IsInAir<public>()<transacts><decides>:void = false?
    IsInWater<public>()<transacts><decides>:void = false?
    IsFalling<public>()<transacts><decides>:void = false?
    IsGliding<public>()<transacts><decides>:void = false?
    IsFlying<public>()<transacts><decides>:void = false?

    PutInStasis<public>(Args:stasis_args)<transacts>:void =
        set InStasis = true

    ReleaseFromStasis<public>()<transacts>:void =
        set InStasis = false

    Show<public>():void =
        set Hidden = false

    Hide<public>():void =
        set Hidden = true

    # Moves the anchor
    TeleportTo<public>(Position:(/UnrealEngine.com/Temporary/SpatialMath:)vector3, Rotation:(/UnrealEngine.com/Temporary/SpatialMath:)rotation)<transacts><decides>:void =
        NewPosition := (/UnrealEngine.com/Temporary/SpatialMath:)FromVector3(Position)
        NewRotation := (/UnrealEngine.com/Temporary/SpatialMath:)FromRotation(Rotation)
        Body.SetGlobalTransform((/Verse.org/SpatialMath:)transform{Translation := NewPosition, Rotation := NewRotation})

    GetEntity<public>()<transacts><decides>:entity = Body

    GetLinearVelocity<public>()<reads>:(/Verse.org/SpatialMath:)vector3 = Velocity

    SetLinearVelocity<public>(LinearVelocity:(/Verse.org/SpatialMath:)vector3):void =
        set Velocity = LinearVelocity

    ViewTransform<private>()<transacts>:(/Verse.org/SpatialMath:)transform =
        if (P := player[Agent]) then GetViewTransform(P) else Body.GetGlobalTransform()

# The character of InAgent. Fails for an agent that is not an active player, and until the shim made the character
# (StartUE6Shim makes one for each player on the next frame, standing at the level's PlayerStart)
(InAgent:agent).GetFortCharacter<public>()<transacts><decides>:fort_character =
    Player := player[InAgent]
    Player.IsActive[]
    ShimCharacters[GetSession()][InAgent]

var ShimCharacters<internal>:weak_map(session, [agent]fort_character) = map{}

# Makes the characters of players who have none yet (called every frame by the shim's pump)
EnsureShimCharacters<internal>(Root:entity):void =
    Session := GetSession()
    Current:[agent]fort_character = if (M := ShimCharacters[Session]) then M else map{}
    Missing := for (P : GetEnginePlayers(), P.IsActive[], not Current[P]) { P }
    if (Missing.Length > 0):
        var Next:[agent]fort_character = Current
        for (P : Missing):
            Anchor := entity{}
            Root.AddEntities(array{Anchor})
            Start := if (Found := GetPlayerStartPosition[]) then Found else Root.GetGlobalTransform().Translation
            Anchor.SetGlobalTransform((/Verse.org/SpatialMath:)transform{Translation := Start})
            set Next = ConcatenateMaps(Next, map{P => fort_character{Agent := P, Body := Anchor}})
        if (set ShimCharacters[Session] = Next) {}