using { /Verse.org/Simulation }
using { /Verse.org/Colors }
using { /Verse.org/Assets }
using { /UnrealEngine.com/Temporary/UI }
using { /SlimeCubeUE6.com/SlimeCubeGlue }
using { /SlimeCubeUE6.com/SlimeCube/VerseCode/UE6Shim/UI }

# player_ui / GetPlayerUI of the UI stand-in, and the per-frame sending to the C++ glue (see UE6UIWidgets.verse and
# Docs/UI_NATIVES.md). Only the pump (UiPumpPlayers, called by PumpShim) calls the natives; everything the shared code
# calls only changes Verse state, so it is safe inside failure contexts and rolls back with them.

# `widget` creation configuration options.
player_ui_slot<public> := struct:
    # Greater values are drawn in front of lesser values.
    ZOrder<public>:type{_X:int where 0 <= _X, _X <= 2147483647} = 0
    InputMode<public>:ui_input_mode = ui_input_mode.None

# The main interface for adding and removing widgets to a player's UI.
player_ui<public> := class<final><unique><internal>:
    Player<internal>:player
    var<private> Roots:[]ui_root = array{}
    # Roots removed since the last send (their ids)
    var<private> RemovedIds:[]int = array{}
    # Widget to focus at the next send (0 = none)
    var<private> FocusId:int = 0
    # The root being written (UiRegister fills its index)
    var<private> Writing:?ui_root = false

    # Adds Widget with the default player_ui_slot.
    AddWidget<public>(Widget:widget)<transacts>:void =
        AddWidget(Widget, player_ui_slot{})

    # Adds Widget using Slot. Adding a widget that is already a root here only changes its slot.
    AddWidget<public>(Widget:widget, Slot:player_ui_slot)<transacts>:void =
        set Roots = for (R : Roots, R.Widget <> Widget) { R }
        set Roots += array{ui_root{Widget := Widget, Slot := Slot}}
        set Widget.UiHost = option{Self}
        Widget.UiLink(false)

    # Removes Widget from this player_ui.
    RemoveWidget<public>(Widget:widget)<transacts>:void =
        Kept := for (R : Roots, R.Widget <> Widget):
            R
        if (Kept.Length <> Roots.Length):
            set RemovedIds += array{Widget.UiId()}
            set Roots = Kept
            set Widget.UiHost = false

    # Sets the user's focus on Widget (sent with the next frame's update, after the roots).
    SetFocus<public>(Widget:widget)<transacts>:void =
        set FocusId = Widget.UiId()

    UiMarkRootDirty<internal>(Root:widget)<transacts>:void =
        for (R : Roots, R.Widget = Root):
            set R.Dirty = true

    UiRegister<internal>(Widget:widget)<transacts>:void =
        if (R := Writing?, set R.Index[Widget.UiId()] = Widget) {}

    # The key the C++ side resolves to the texture (its object path)
    UiTextureKey<internal>(Image:texture)<transacts>:string = UiTexturePath(Image)

    # The key the C++ side resolves to the material (its object path, or a key it keeps for a material made at runtime)
    UiMaterialKey<internal>(Image:material)<transacts>:string = UiMaterialPath(Image)

    # One frame: deliver the events the C++ side reported, then send removed roots, changed roots and focus
    UiFlush<internal>():void =
        Events := UiPollEvents(Player)
        var I:int = 0
        loop:
            if (I + 1 >= Events.Length):
                break
            if (Kind := Events[I], Id := Events[I + 1], Target := FindWidget[Id]):
                Target.UiSignal(Kind, Player)
            set I += 2
        for (Id : RemovedIds):
            UiRemoveRoot(Player, Id)
        set RemovedIds = array{}
        for (R : Roots):
            if (R.Dirty?):
                set R.Dirty = false
                set R.Index = map{}
                set Writing = option{R}
                Tree := R.Widget.UiWrite(Self, array{})
                set Writing = false
                Mode := if (R.Slot.InputMode = ui_input_mode.All) then 1 else 0
                UiSetRoot(Player, R.Widget.UiId(), R.Slot.ZOrder, Mode, Tree)
        if (FocusId <> 0):
            UiSetFocus(Player, FocusId)
            set FocusId = 0

    FindWidget<private>(Id:int)<transacts><decides>:widget =
        Found := for (R : Roots, W := R.Index[Id]):
            W
        Found[0]

# Returns the player_ui of Player (made on first use). Fails for a player who has left.
GetPlayerUI<public>(Player:player)<transacts><decides>:player_ui =
    Player.IsActive[]
    Session := GetSession()
    Current:[player]player_ui = if (M := UiPlayers[Session]) then M else map{}
    if (Found := Current[Player]):
        Found
    else:
        New := player_ui{Player := Player}
        if (set UiPlayers[Session] = ConcatenateMaps(Current, map{Player => New})) {}
        New

# Called every frame by the shim's pump (PumpShim)
UiPumpPlayers<public>():void =
    if (UIs := UiPlayers[GetSession()]):
        for (Player -> PlayerUI : UIs):
            if (Player.IsActive[]):
                PlayerUI.UiFlush()

# ---- internals ----

var UiPlayers<internal>:weak_map(session, [player]player_ui) = map{}

# Forgets every player's UI (StopUE6Shim, at the end of a play run; the C++ side drops its widgets with the world)
UiResetPlayers<public>():void =
    if (set UiPlayers[GetSession()] = map{}) {}

ui_root<internal> := class<internal>:
    Widget<internal>:widget
    Slot<internal>:player_ui_slot
    var Dirty<internal>:logic = true
    # id -> widget of the tree as last sent (to route events)
    var Index<internal>:[int]widget = map{}

# ---- JSON writing ----

UiField<internal>(Name:string, Value:string)<transacts>:string = "\"{Name}\":{Value}"

UiJoin<internal>(Parts:[]string)<transacts>:string =
    var Out:string = ""
    for (Index -> Part : Parts):
        if (Index > 0):
            set Out += ","
        set Out += Part
    Out

UiObj<internal>(Fields:[]string)<transacts>:string = "\{" + UiJoin(Fields) + "\}"

UiList<internal>(Items:[]string)<transacts>:string = "[" + UiJoin(Items) + "]"

UiBool<internal>(Value:logic)<transacts>:string = if (Value?) then "true" else "false"

UiVec2<internal>(V:vector2)<transacts>:string = "[{V.X},{V.Y}]"

UiMargin<internal>(M:margin)<transacts>:string = "[{M.Left},{M.Top},{M.Right},{M.Bottom}]"

# sRGB (gamma) components 0.0-1.0
UiColor<internal>(C:color)<transacts>:string =
    S := MakeSRGBFromColor(C)
    "[{S(0)},{S(1)},{S(2)}]"

# A JSON string literal
UiQuote<internal>(Text:string)<transacts>:string =
    var Out:string = "\""
    for (C : Text):
        if (C = '"'):
            set Out += "\\\""
        else if (C = '\\'):
            set Out += "\\\\"
        else if (C = '\n'):
            set Out += "\\n"
        else if (C = '\r'):
            set Out += "\\r"
        else if (C = '\t'):
            set Out += "\\t"
        else:
            set Out += array{C}
    Out + "\""

UiHAlign<internal>(H:horizontal_alignment)<transacts>:string =
    case (H):
        horizontal_alignment.Center => "center"
        horizontal_alignment.Left => "left"
        horizontal_alignment.Right => "right"
        horizontal_alignment.Fill => "fill"

UiVAlign<internal>(V:vertical_alignment)<transacts>:string =
    case (V):
        vertical_alignment.Center => "center"
        vertical_alignment.Top => "top"
        vertical_alignment.Bottom => "bottom"
        vertical_alignment.Fill => "fill"

# The "s" field of a child in a button / overlay / stack_box
UiAlignSlot<internal>(H:horizontal_alignment, V:vertical_alignment, Padding:margin, ?Extra:[]string = array{})<transacts>:[]string =
    array{UiField("s", UiObj(array{UiField("h", UiQuote(UiHAlign(H))), UiField("v", UiQuote(UiVAlign(V))), UiField("pad", UiMargin(Padding))} + Extra))}
