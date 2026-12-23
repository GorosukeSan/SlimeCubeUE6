using { /Verse.org/SceneGraph }
using { /Verse.org/Simulation }
using { ActivationSystem.TooltipKit }

# Signal that a round started (a subclass of activated_event, so parts waiting for activation start on it)
# Direction: from the Targets of activate_on_round_component (its entity when empty) downward (SendDown)
# Sender: activate_on_round_component. Receivers: parts waiting for activation (those that need the round number take this type). Not consumed
round_started_event<public> := class(activated_event):
    # Number of the round that started (from 1)
    RoundNumber<public>:int

# Signal that a round ended (a subclass of deactivated_event, so parts waiting for activation stop and clean up on it)
# Direction, sender and receivers are the same as round_started_event
round_ended_event<public> := class(deactivated_event):
    # Number of the round that ended (from 1)
    RoundNumber<public>:int

# UE6 version of the round helper. UE6 has no Fortnite round manager, so one play session is one round:
# round 1 starts when Start is called and lasts until Stop (the end of the simulation). OnEnded is not called by the
# end of play, the same as when a UEFN session closes in the middle of a round.
# Role: a helper (run-time class) that receives the start and end of rounds. A component holds one in a field and calls Start in OnBeginSimulation and Stop in OnEndSimulation (no inheritance)
#   OnStarted runs each time a round starts and is canceled when the round ends (you can write work that lasts only for the round as is). If a round is already in progress, it runs right away inside Start
#   OnEnded is called each time a round ends
round_watcher<public> := class<unique>:

    var<private> Running:?round_callback_relay = false
    var<private> InRound:logic = false
    var<private> RoundNumber:int = 0

    # Starts round 1 at once (OnStarted runs in its own task). Always true in UE6
    Start<public>(Owner:entity, OnStarted:type{_()<suspends>:void}, OnEnded:type{_():void}):logic =
        Stop()
        set RoundNumber = 1
        set InRound = true
        Relay := round_callback_relay{Started := OnStarted}
        set Running = option{Relay}
        spawn{ Relay.Run() }
        true

    # Stops the round (ends the running OnStarted) without calling OnEnded
    Stop<public>():void =
        if (Relay := Running?):
            Relay.StopEvent.Signal()
        set Running = false
        set InRound = false
        set RoundNumber = 0

    # Succeeds during a round (from its start to its end)
    IsInRound<public>()<decides><transacts>:void =
        InRound?

    # Number of the current (last started) round. 0 before the first round and after Stop
    GetRoundNumber<public>()<transacts>:int =
        RoundNumber

# Runs one round's OnStarted until Stop (UE6 user code cannot cancel a task, so it races a stop event)
round_callback_relay<internal> := class<internal>:
    Started<internal>:type{_()<suspends>:void}
    StopEvent<internal>:event() = event(){}

    Run<internal>()<suspends>:void =
        race:
            Started()
            StopEvent.Await()

# Role: when a round starts (UE6: when play starts), sends the activation signal (round_started_event) to Targets, and the deactivation signal (round_ended_event) when it ends. Runs signal-driven parts (countdowns, spawners, screens, menus, volumes, loadouts, etc.) only during the round and restarts them every round
#   FirstRound / LastRound limit which rounds send (0 means no limit). Use it to start on "the start of the game (round)" instead of the start of the simulation (turn off the parts' ActiveOnBegin / StartOnBegin)
# Placement: attach to an entity in the editor. When Targets is empty, sends to this entity and its descendants
# Notifies: round_started_event / round_ended_event (with RoundNumber), RoundStartedEvent / RoundEndedEvent (the round number)
# From outside: IsInRound / GetRoundNumber
# Requirements / notes: UE6 has one round per play session
activate_on_round_component<public> := class<final_super>(component):

    # Entities to signal (the entity and its descendants receive it). When empty, sends to this entity and its descendants
    @editable:
        ToolTip := RoundTargetsToolTip
        Categories := array{ActivationCategory}
    Targets<public>:[]entity = array{}
    # Send from this round number (from 1; 0 means from the first). Default 0
    @editable_number(int):
        ToolTip := RoundFirstToolTip
        Categories := array{ActivationCategory}
        MinValue := option{0}
        MaxValue := option{100}
    FirstRound<public>:int = 0
    # Send up to this round number (0 means to the last). Default 0
    @editable_number(int):
        ToolTip := RoundLastToolTip
        Categories := array{ActivationCategory}
        MinValue := option{0}
        MaxValue := option{100}
    LastRound<public>:int = 0

    RoundStartedEventInternal<private><final>:event(int) = event(int){}
    RoundEndedEventInternal<private><final>:event(int) = event(int){}

    # Fires with the round number each time a signaled round starts (Await / Subscribe; cannot be signaled from outside)
    RoundStartedEvent<public><final>:listenable(int) = MakeProxyListenable(RoundStartedEventInternal)

    # Fires with the round number each time a signaled round ends
    RoundEndedEvent<public><final>:listenable(int) = MakeProxyListenable(RoundEndedEventInternal)

    Watcher<private>:round_watcher = round_watcher{}
    var<private> SentRound:int = 0

    OnBeginSimulation<override>():void =
        (super:)OnBeginSimulation()
        Started := Watcher.Start(Entity, OnRoundStarted, OnRoundEnded)
        if (not Started?):
            Print("[activate_on_round_component] fort_round_manager not found (cannot send round signals)")

    OnEndSimulation<override>():void =
        Watcher.Stop()
        (super:)OnEndSimulation()

    # Succeeds during a round
    IsInRound<public>()<decides><transacts>:void =
        Watcher.IsInRound[]

    # Number of the current (last started) round (0 before the first)
    GetRoundNumber<public>()<transacts>:int =
        Watcher.GetRoundNumber()

    OnRoundStarted<private>()<suspends>:void =
        Number := Watcher.GetRoundNumber()
        if (IsTargetRound[Number]):
            set SentRound = Number
            for (Receiver : GetReceivers()):
                Receiver.SendDown(round_started_event{RoundNumber := Number})
            RoundStartedEventInternal.Signal(Number)

    OnRoundEnded<private>():void =
        # Stop only when a signaled round ends (nothing at the end of a round that was not signaled)
        if (SentRound > 0):
            Number := SentRound
            set SentRound = 0
            for (Receiver : GetReceivers()):
                Receiver.SendDown(round_ended_event{RoundNumber := Number})
            RoundEndedEventInternal.Signal(Number)

    IsTargetRound<private>(Number:int)<decides><transacts>:void =
        FirstRound <= 0 or Number >= FirstRound
        LastRound <= 0 or Number <= LastRound

    GetReceivers<private>()<transacts>:[]entity =
        if (Targets.Length > 0) then Targets else array{Entity}
