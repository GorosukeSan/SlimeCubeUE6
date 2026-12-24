using { /Verse.org/Simulation }
using { /Verse.org/SceneGraph }
using { /SlimeCubeUE6.com/SlimeCubeGlue }

# UE6 stand-in for UEFN's /Fortnite.com/Playspaces. UE6 has one world per play session and no playspace, so every
# entity in the scene shares one playspace (made by StartUE6Shim). The players come from the glue's GetPlayers (one
# per player controller); the shim's pump compares the list every frame and signals PlayerAddedEvent /
# PlayerRemovedEvent. GetPlayers returns the players announced so far, so "list now + later events" never counts
# a player twice.

fort_playspace<public> := class<unique>:
    PlayerAddedEventInternal<private>:event(player) = event(player){}
    PlayerRemovedEventInternal<private>:event(player) = event(player){}
    var<private> Known:[]player = array{}

    # The players in the game now
    GetPlayers<public>()<transacts>:[]player = Known

    # Every agent taking part (UE6: the players)
    GetParticipants<public>()<transacts>:[]agent =
        for (P : Known):
            P

    # Fires with a player who joined
    PlayerAddedEvent<public>()<transacts>:listenable(player) = PlayerAddedEventInternal

    # Fires with a player who left
    PlayerRemovedEvent<public>()<transacts>:listenable(player) = PlayerRemovedEventInternal

    Compare<internal>():void =
        Now := for (P : GetEnginePlayers(), P.IsActive[]):
            P
        Gone := for (P : Known, not Now.Find[P]):
            P
        Came := for (P : Now, not Known.Find[P]):
            P
        set Known = Now
        for (P : Gone):
            PlayerRemovedEventInternal.Signal(P)
        for (P : Came):
            PlayerAddedEventInternal.Signal(P)

# The playspace InEntity is in. Fails when InEntity is not in the scene.
#   Made on first use, so a component that begins before StartUE6Shim (the order of top-level entities is not fixed)
#   still gets the same playspace and hears the join of every player, including the ones already there
(InEntity:entity).GetPlayspaceForEntity<public>()<decides><transacts>:fort_playspace =
    InEntity.GetSimulationEntity[]
    MakeShimPlayspace()

var ShimPlayspaces<internal>:weak_map(session, ?fort_playspace) = map{}

# This round's playspace (made empty on first use: the pump's first Compare announces every player with
# PlayerAddedEvent, so listeners that subscribed early do not miss anyone)
MakeShimPlayspace<internal>()<transacts>:fort_playspace =
    if (Found := ShimPlayspaces[GetSession()]?):
        Found
    else:
        Space := fort_playspace{}
        if (set ShimPlayspaces[GetSession()] = option{Space}) {}
        Space
