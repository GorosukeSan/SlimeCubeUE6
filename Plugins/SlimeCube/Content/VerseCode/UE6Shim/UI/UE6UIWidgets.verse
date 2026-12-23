using { /Verse.org/Simulation }
using { /Verse.org/Colors }
using { /Verse.org/Assets }
using { /UnrealEngine.com/Temporary/UI }
using { /SlimeCubeUE6.com/SlimeCube/VerseCode/UE6Shim/UI }

# UE6 stand-in for UEFN's Verse UI (/UnrealEngine.com/Temporary/UI widgets and /Fortnite.com/UI).
# UE6 has no Verse UI, so the shared code keeps building the same widget trees with the same names, and this module
# keeps the tree in Verse. Every change marks the root (the widget added to player_ui) dirty; the shim's per-frame
# pump (PumpShim) sends each dirty root once per frame to the C++ glue as one JSON text (UiSetRoot), and turns the
# clicks / hovers the glue reports (UiPollEvents) into OnClick / HighlightEvent / UnhighlightEvent.
# The C++ side (UMG) and the tree format are described in Docs/UI_NATIVES.md.
# Differences from UEFN:
#   - some widgets can be subclassed here (UEFN marks them epic_internal / final); do not rely on it
#   - setting AutoWrap / WrapWidth / WrappingPolicy after the widget is on screen is only sent with the next change
#     of that root (they are plain vars, as in UEFN)
#   - MakeCanvasSlot is <transacts> (UEFN: <computes>; a struct made in Verse is not <computes> here)
#   - not provided (the game does not use them): slider_regular, TriggeringInputAction

# ---- enums and structs (/UnrealEngine.com/Temporary/UI) ----

# `widget` input consumption mode.
ui_input_mode<public> := enum:
    # `widget` does not consume any input.
    None
    # `widget` consumes all inputs
    All

# Used by `widget.SetVisibility` determine how a `widget` is shown in the user interface.
widget_visibility<public> := enum:
    Visible
    Collapsed
    Hidden

orientation<public> := enum:
    Horizontal
    Vertical

horizontal_alignment<public> := enum:
    Center
    Left
    Right
    Fill

vertical_alignment<public> := enum:
    Center
    Top
    Bottom
    Fill

text_justification<public> := enum:
    Left
    Center
    Right
    InvariantLeft
    InvariantRight

text_overflow_policy<public> := enum:
    Clip
    Ellipsis

text_wrapping_policy<public> := enum:
    LineBreak
    PerCharacter

image_tiling<public> := enum:
    Stretch
    Repeat

# Anchors range from (0.0, 0.0) (left, top) to (1.0, 1.0) (right, bottom).
anchors<public> := struct<concrete><computes>:
    Minimum<public>:vector2 = vector2{}
    Maximum<public>:vector2 = vector2{}

# Gap outside each edge, in 1080p pixels.
margin<public> := struct<concrete><computes>:
    Left<public>:float = 0.0
    Top<public>:float = 0.0
    Right<public>:float = 0.0
    Bottom<public>:float = 0.0

# Parameters for events signalled by a widget.
widget_message<public> := struct:
    Player<public>:player
    Source<public>:widget

# ---- widget ----

# Base class for all UI elements drawn on the player's screen.
widget<public> := class<abstract><unique>:
    var<private> Visibility:widget_visibility = widget_visibility.Visible
    var<private> Enabled:logic = true
    # Stable id (made on first use, unique in the session). The C++ side keys its UMG widgets by it
    var<private> UiIdValue:int = 0
    # The container this widget is in (set when it is added somewhere)
    var<internal> UiParent:?widget = false
    # The player_ui this widget is a root of
    var<internal> UiHost:?player_ui = false

    # Shows or hides the widget without removing it.
    SetVisibility<public>(InVisibility:widget_visibility)<transacts>:void =
        set Visibility = InVisibility
        UiMarkDirty()

    GetVisibility<public>()<transacts>:widget_visibility = Visibility

    # Enables or disables whether the player can interact with this widget.
    SetEnabled<public>(InIsEnabled:logic)<transacts>:void =
        set Enabled = InIsEnabled
        UiMarkDirty()

    IsEnabled<public>()<transacts>:logic = Enabled

    # The widget's parent widget. Fails if there is none (not on screen, or the root).
    GetParentWidget<public>()<transacts><decides>:widget =
        UiGetRoot[].UiHost?
        UiParent?

    # The root widget (the one added to player_ui). Fails if not on screen.
    GetRootWidget<public>()<transacts><decides>:widget =
        Root := UiGetRoot[]
        Root.UiHost?
        Root

    UiId<internal>()<transacts>:int =
        if (UiIdValue = 0):
            set UiIdValue = UiNewId()
        UiIdValue

    # The top of the chain of parents (fails on a cycle)
    UiGetRoot<internal>()<transacts><decides>:widget =
        var Top:widget = Self
        var Depth:int = 0
        loop:
            if (P := Top.UiParent?):
                set Top = P
                set Depth += 1
                if (Depth > 256):
                    break
            else:
                break
        Depth <= 256
        Top

    # Marks the root this widget is under for sending
    UiMarkDirty<internal>()<transacts>:void =
        if (Root := UiGetRoot[], Host := Root.UiHost?):
            Host.UiMarkRootDirty(Root)

    # The direct children (containers override)
    UiChildren<internal>()<transacts>:[]widget = array{}

    # Sets the parent links of the whole subtree
    UiLink<internal>(Parent:?widget)<transacts>:void =
        set UiParent = Parent
        for (Child : UiChildren()):
            Child.UiLink(option{Self})

    # The common fields of the JSON node (id, kind, visibility, enabled)
    UiHead<internal>(Kind:string)<transacts>:[]string =
        Vis := case (Visibility):
            widget_visibility.Visible => "visible"
            widget_visibility.Collapsed => "collapsed"
            widget_visibility.Hidden => "hidden"
        array{UiField("id", "{UiId()}"), UiField("k", UiQuote(Kind)), UiField("vis", UiQuote(Vis)), UiField("en", UiBool(Enabled))}

    # Turns an event the C++ side reported (1 click, 2 hover, 3 unhover) into this widget's event
    UiSignal<internal>(Kind:int, Player:player):void = {}

    # The JSON node of this widget and its subtree. Slot: the fields of the slot it sits in (empty for a root)
    UiWrite<internal>(Host:player_ui, SlotFields:[]string)<transacts>:string

# ---- button ----

# Slot for button widget.
button_slot<public> := struct:
    Widget<public>:widget
    HorizontalAlignment<public>:horizontal_alignment = horizontal_alignment.Center
    VerticalAlignment<public>:vertical_alignment = vertical_alignment.Center
    Padding<public>:margin = margin{}

# Container of a single child; fires OnClick when clicked.
button<public> := class<final>(widget):
    # The child widget. Used only during initialization (not modified by SetWidget).
    Slot<public>:button_slot
    var<private> Current:?button_slot = false
    ClickEventInternal<internal>:event(widget_message) = event(widget_message){}
    HighlightEventInternal<internal>:event(widget_message) = event(widget_message){}
    UnhighlightEventInternal<internal>:event(widget_message) = event(widget_message){}


    SetWidget<public>(InSlot:button_slot)<transacts>:void =
        OldChild := GetSlot().Widget
        set OldChild.UiParent = false
        set Current = option{InSlot}
        InSlot.Widget.UiLink(option{Self})
        UiMarkDirty()

    OnClick<public>()<transacts>:listenable(widget_message) = ClickEventInternal
    HighlightEvent<public>()<transacts>:listenable(widget_message) = HighlightEventInternal
    UnhighlightEvent<public>()<transacts>:listenable(widget_message) = UnhighlightEventInternal

    GetSlot<internal>()<transacts>:button_slot = if (S := Current?) then S else Slot

    UiChildren<override>()<transacts>:[]widget = array{GetSlot().Widget}

    UiWrite<override>(Host:player_ui, SlotFields:[]string)<transacts>:string =
        Host.UiRegister(Self)
        S := GetSlot()
        Child := S.Widget.UiWrite(Host, UiAlignSlot(S.HorizontalAlignment, S.VerticalAlignment, S.Padding))
        UiObj(UiHead("button") + SlotFields + array{UiField("c", "[{Child}]")})

    UiSignal<override>(Kind:int, Player:player):void =
        Message := widget_message{Player := Player, Source := Self}
        if (Kind = 1):
            ClickEventInternal.Signal(Message)
        else if (Kind = 2):
            HighlightEventInternal.Signal(Message)
        else if (Kind = 3):
            UnhighlightEventInternal.Signal(Message)

# ---- text buttons (/Fortnite.com/UI) ----

# Button with a text message (common base of button_loud / button_regular / button_quiet).
text_button_base<public> := class<abstract>(widget):
    # The text to display. Used only during initialization (not modified by SetText).
    DefaultText<public>:message = UiEmptyMessage
    var<private> Text:?message = false
    ClickEventInternal<internal>:event(widget_message) = event(widget_message){}


    OnClick<public>()<transacts>:listenable(widget_message) = ClickEventInternal

    SetText<public>(InText:message)<transacts>:void =
        set Text = option{InText}
        UiMarkDirty()

    GetText<public>()<transacts>:string =
        Localize(if (T := Text?) then T else DefaultText)

    # "button_loud" / "button_regular" / "button_quiet"
    UiKind<internal>()<transacts>:string

    UiWrite<override>(Host:player_ui, SlotFields:[]string)<transacts>:string =
        Host.UiRegister(Self)
        UiObj(UiHead(UiKind()) + SlotFields + array{UiField("text", UiQuote(GetText()))})

    UiSignal<override>(Kind:int, Player:player):void =
        if (Kind = 1):
            ClickEventInternal.Signal(widget_message{Player := Player, Source := Self})

# Text button with big and loud styling.
button_loud<public> := class<final>(text_button_base):
    UiKind<override>()<transacts>:string = "button_loud"

# Text button with normal styling.
button_regular<public> := class<final>(text_button_base):
    UiKind<override>()<transacts>:string = "button_regular"

# Text button with quiet styling.
button_quiet<public> := class<final>(text_button_base):
    UiKind<override>()<transacts>:string = "button_quiet"

# ---- canvas ----

# Slot for a canvas widget.
canvas_slot<public> := struct:
    Anchors<public>:anchors = anchors{}
    # With equal anchors: Left/Top = position, Right/Bottom = size. With spread anchors: distances from the anchors.
    Offsets<public>:margin = margin{}
    # When true the widget's desired size is used and the size from Offsets is ignored.
    SizeToContent<public>:logic = false
    # Pivot of the widget, (0, 0) top-left to (1, 1) bottom-right.
    Alignment<public>:vector2 = vector2{}
    ZOrder<public>:type{_X:int where 0 <= _X, _X <= 2147483647} = 0
    Widget<public>:widget

# Container that places its children freely.
canvas<public> := class<final>(widget):
    # The child widgets. Used only during initialization (not modified by Add/RemoveWidget).
    Slots<public>:[]canvas_slot = array{}
    var<private> Current:?[]canvas_slot = false

    GetSlots<internal>()<transacts>:[]canvas_slot = if (S := Current?) then S else Slots

    AddWidget<public>(Slot:canvas_slot)<transacts>:void =
        set Current = option{GetSlots() + array{Slot}}
        Slot.Widget.UiLink(option{Self})
        UiMarkDirty()

    RemoveWidget<public>(Widget:widget)<transacts>:void =
        set Current = option{for (S : GetSlots(), S.Widget <> Widget) { S }}
        set Widget.UiParent = false
        UiMarkDirty()

    UiChildren<override>()<transacts>:[]widget = for (S : GetSlots()) { S.Widget }

    UiWrite<override>(Host:player_ui, SlotFields:[]string)<transacts>:string =
        Host.UiRegister(Self)
        Children := for (S : GetSlots()):
            S.Widget.UiWrite(Host, array{UiField("s", UiObj(array{
                UiField("amin", UiVec2(S.Anchors.Minimum)),
                UiField("amax", UiVec2(S.Anchors.Maximum)),
                UiField("off", UiMargin(S.Offsets)),
                UiField("stc", UiBool(S.SizeToContent)),
                UiField("al", UiVec2(S.Alignment)),
                UiField("z", "{S.ZOrder}")}))})
        UiObj(UiHead("canvas") + SlotFields + array{UiField("c", UiList(Children))})

# Make a canvas slot for a fixed position widget (anchors zero). With Size, SizeToContent is false.
MakeCanvasSlot<public>(Widget:widget, Position:vector2, ?Size:vector2 = vector2{}, ?ZOrder:type{_X:int where 0 <= _X, _X <= 2147483647} = 0, ?Alignment:vector2 = vector2{})<transacts>:canvas_slot =
    Sized := if (Size.X <> 0.0 or Size.Y <> 0.0) then true else false
    canvas_slot:
        Widget := Widget
        Offsets := margin{Left := Position.X, Top := Position.Y, Right := Size.X, Bottom := Size.Y}
        SizeToContent := if (Sized?) then false else true
        ZOrder := ZOrder
        Alignment := Alignment

# ---- overlay ----

# Slot for an overlay widget
overlay_slot<public> := struct:
    Widget<public>:widget
    HorizontalAlignment<public>:horizontal_alignment = horizontal_alignment.Left
    VerticalAlignment<public>:vertical_alignment = vertical_alignment.Top
    Padding<public>:margin = margin{}

# Container whose children are stacked on top of each other.
overlay<public> := class<final>(widget):
    Slots<public>:[]overlay_slot = array{}
    var<private> Current:?[]overlay_slot = false

    GetSlots<internal>()<transacts>:[]overlay_slot = if (S := Current?) then S else Slots

    AddWidget<public>(Slot:overlay_slot)<transacts>:void =
        set Current = option{GetSlots() + array{Slot}}
        Slot.Widget.UiLink(option{Self})
        UiMarkDirty()

    RemoveWidget<public>(Widget:widget)<transacts>:void =
        set Current = option{for (S : GetSlots(), S.Widget <> Widget) { S }}
        set Widget.UiParent = false
        UiMarkDirty()

    UiChildren<override>()<transacts>:[]widget = for (S : GetSlots()) { S.Widget }

    UiWrite<override>(Host:player_ui, SlotFields:[]string)<transacts>:string =
        Host.UiRegister(Self)
        Children := for (S : GetSlots()):
            S.Widget.UiWrite(Host, UiAlignSlot(S.HorizontalAlignment, S.VerticalAlignment, S.Padding))
        UiObj(UiHead("overlay") + SlotFields + array{UiField("c", UiList(Children))})

# ---- stack_box ----

# Slot for a stack_box widget
stack_box_slot<public> := struct:
    Widget<public>:widget
    HorizontalAlignment<public>:horizontal_alignment = horizontal_alignment.Fill
    VerticalAlignment<public>:vertical_alignment = vertical_alignment.Fill
    Padding<public>:margin = margin{}
    # Share of the free space; false = the widget's desired size
    Distribution<public>:?float = false

# Container of widgets stacked vertically or horizontally.
stack_box<public> := class<final>(widget):
    Slots<public>:[]stack_box_slot = array{}
    Orientation<public>:orientation
    var<private> Current:?[]stack_box_slot = false

    GetSlots<internal>()<transacts>:[]stack_box_slot = if (S := Current?) then S else Slots

    AddWidget<public>(Slot:stack_box_slot)<transacts>:void =
        set Current = option{GetSlots() + array{Slot}}
        Slot.Widget.UiLink(option{Self})
        UiMarkDirty()

    RemoveWidget<public>(Widget:widget)<transacts>:void =
        set Current = option{for (S : GetSlots(), S.Widget <> Widget) { S }}
        set Widget.UiParent = false
        UiMarkDirty()

    UiChildren<override>()<transacts>:[]widget = for (S : GetSlots()) { S.Widget }

    UiWrite<override>(Host:player_ui, SlotFields:[]string)<transacts>:string =
        Host.UiRegister(Self)
        Children := for (S : GetSlots()):
            Dist := if (D := S.Distribution?) then "{D}" else "null"
            S.Widget.UiWrite(Host, UiAlignSlot(S.HorizontalAlignment, S.VerticalAlignment, S.Padding, ?Extra := array{UiField("dist", Dist)}))
        Orient := if (Orientation = orientation.Horizontal) then "h" else "v"
        UiObj(UiHead("stack") + SlotFields + array{UiField("orient", UiQuote(Orient)), UiField("c", UiList(Children))})

# ---- color_block ----

# A solid color widget.
color_block<public> := class<final>(widget):
    DefaultColor<public>:color = NamedColors.White
    DefaultOpacity<public>:type{_X:float where 0.0 <= _X, _X <= 1.0} = 1.0
    DefaultDesiredSize<public>:vector2 = vector2{X := 32.0, Y := 32.0}
    var<private> CurColor:?color = false
    var<private> CurOpacity:?type{_X:float where 0.0 <= _X, _X <= 1.0} = false
    var<private> CurSize:?vector2 = false

    SetColor<public>(InColor:color)<transacts>:void =
        set CurColor = option{InColor}
        UiMarkDirty()
    GetColor<public>()<transacts>:color = if (C := CurColor?) then C else DefaultColor

    SetOpacity<public>(InOpacity:type{_X:float where 0.0 <= _X, _X <= 1.0})<transacts>:void =
        set CurOpacity = option{InOpacity}
        UiMarkDirty()
    GetOpacity<public>()<transacts>:type{_X:float where 0.0 <= _X, _X <= 1.0} = if (O := CurOpacity?) then O else DefaultOpacity

    SetDesiredSize<public>(InDesiredSize:vector2)<transacts>:void =
        set CurSize = option{InDesiredSize}
        UiMarkDirty()
    GetDesiredSize<public>()<transacts>:vector2 = if (S := CurSize?) then S else DefaultDesiredSize

    UiWrite<override>(Host:player_ui, SlotFields:[]string)<transacts>:string =
        Host.UiRegister(Self)
        UiObj(UiHead("color") + SlotFields + array{UiField("color", UiColor(GetColor())), UiField("op", "{GetOpacity()}"), UiField("size", UiVec2(GetDesiredSize()))})

# ---- texture_block / material_block ----

# A widget to display a texture.
texture_block<public> := class(widget):
    DefaultImage<public>:texture
    DefaultTint<public>:color = NamedColors.White
    DefaultDesiredSize<public>:vector2 = vector2{X := 32.0, Y := 32.0}
    DefaultHorizontalTiling<public>:image_tiling = image_tiling.Stretch
    DefaultVerticalTiling<public>:image_tiling = image_tiling.Stretch
    var<private> CurImage:?texture = false
    var<private> CurTint:?color = false
    var<private> CurSize:?vector2 = false
    var<private> CurTiling:?tuple(image_tiling, image_tiling) = false

    SetImage<public>(InImage:texture)<transacts>:void =
        set CurImage = option{InImage}
        UiMarkDirty()
    GetImage<public>()<transacts>:texture = if (I := CurImage?) then I else DefaultImage

    SetTint<public>(InColor:color)<transacts>:void =
        set CurTint = option{InColor}
        UiMarkDirty()
    GetTint<public>()<transacts>:color = if (C := CurTint?) then C else DefaultTint

    SetDesiredSize<public>(InDesiredSize:vector2)<transacts>:void =
        set CurSize = option{InDesiredSize}
        UiMarkDirty()
    GetDesiredSize<public>()<transacts>:vector2 = if (S := CurSize?) then S else DefaultDesiredSize

    SetTiling<public>(InHorizontalTiling:image_tiling, InVerticalTiling:image_tiling)<transacts>:void =
        set CurTiling = option{(InHorizontalTiling, InVerticalTiling)}
        UiMarkDirty()
    GetTiling<public>()<transacts>:tuple(image_tiling, image_tiling) =
        if (T := CurTiling?) then T else (DefaultHorizontalTiling, DefaultVerticalTiling)

    UiWrite<override>(Host:player_ui, SlotFields:[]string)<transacts>:string =
        Host.UiRegister(Self)
        Image := Host.UiTextureKey(GetImage())
        Tiling := GetTiling()
        UiObj(UiHead("texture") + SlotFields + array{
            UiField("img", UiQuote(Image)),
            UiField("tint", UiColor(GetTint())),
            UiField("size", UiVec2(GetDesiredSize())),
            UiField("tileh", UiBool(if (Tiling(0) = image_tiling.Repeat) then true else false)),
            UiField("tilev", UiBool(if (Tiling(1) = image_tiling.Repeat) then true else false))})

# A widget to display a material.
material_block<public> := class(widget):
    DefaultImage<public>:material
    DefaultTint<public>:color = NamedColors.White
    DefaultDesiredSize<public>:vector2 = vector2{X := 32.0, Y := 32.0}
    var<private> CurImage:?material = false
    var<private> CurTint:?color = false
    var<private> CurSize:?vector2 = false

    SetImage<public>(InImage:material)<transacts>:void =
        set CurImage = option{InImage}
        UiMarkDirty()
    GetImage<public>()<transacts>:material = if (I := CurImage?) then I else DefaultImage

    SetTint<public>(InColor:color)<transacts>:void =
        set CurTint = option{InColor}
        UiMarkDirty()
    GetTint<public>()<transacts>:color = if (C := CurTint?) then C else DefaultTint

    SetDesiredSize<public>(InDesiredSize:vector2)<transacts>:void =
        set CurSize = option{InDesiredSize}
        UiMarkDirty()
    GetDesiredSize<public>()<transacts>:vector2 = if (S := CurSize?) then S else DefaultDesiredSize

    UiWrite<override>(Host:player_ui, SlotFields:[]string)<transacts>:string =
        Host.UiRegister(Self)
        Image := Host.UiMaterialKey(GetImage())
        UiObj(UiHead("material") + SlotFields + array{
            UiField("mat", UiQuote(Image)),
            UiField("tint", UiColor(GetTint())),
            UiField("size", UiVec2(GetDesiredSize()))})

# ---- text ----

# Base widget for text widgets.
text_base<public> := class<abstract>(widget):
    DefaultText<public>:message = UiEmptyMessage
    DefaultTextColor<public>:color = NamedColors.White
    # 0.0 = the C++ side's default size
    DefaultTextSize<public>:float = 0.0
    DefaultTextOpacity<public>:type{_X:float where 0.0 <= _X, _X <= 1.0} = 1.0
    DefaultJustification<public>:text_justification = text_justification.Left
    DefaultOverflowPolicy<public>:text_overflow_policy = text_overflow_policy.Clip
    var AutoWrap<public>:logic = false
    var WrapWidth<public>:float = 0.0
    var WrappingPolicy<public>:text_wrapping_policy = text_wrapping_policy.LineBreak
    var<private> CurText:?message = false
    var<private> CurJustification:?text_justification = false
    var<private> CurOverflow:?text_overflow_policy = false
    var<private> CurColor:?color = false
    var<private> CurSize:?float = false
    var<private> CurOpacity:?type{_X:float where 0.0 <= _X, _X <= 1.0} = false

    SetText<public>(InText:message)<transacts>:void =
        set CurText = option{InText}
        UiMarkDirty()
    GetText<public>()<transacts>:string = Localize(if (T := CurText?) then T else DefaultText)

    SetJustification<public>(InJustification:text_justification)<transacts>:void =
        set CurJustification = option{InJustification}
        UiMarkDirty()
    GetJustification<public>()<transacts>:text_justification = if (J := CurJustification?) then J else DefaultJustification

    SetOverflowPolicy<public>(InOverflowPolicy:text_overflow_policy)<transacts>:void =
        set CurOverflow = option{InOverflowPolicy}
        UiMarkDirty()
    GetOverflowPolicy<public>()<transacts>:text_overflow_policy = if (O := CurOverflow?) then O else DefaultOverflowPolicy

    SetTextColor<public>(InColor:color)<transacts>:void =
        set CurColor = option{InColor}
        UiMarkDirty()
    GetTextColor<public>()<transacts>:color = if (C := CurColor?) then C else DefaultTextColor

    SetTextSize<public>(InSize:float)<transacts>:void =
        set CurSize = option{InSize}
        UiMarkDirty()
    GetTextSize<public>()<transacts>:float = if (S := CurSize?) then S else DefaultTextSize

    SetTextOpacity<public>(InOpacity:type{_X:float where 0.0 <= _X, _X <= 1.0})<transacts>:void =
        set CurOpacity = option{InOpacity}
        UiMarkDirty()
    GetTextOpacity<public>()<transacts>:type{_X:float where 0.0 <= _X, _X <= 1.0} = if (O := CurOpacity?) then O else DefaultTextOpacity

    # The text fields of the JSON node
    UiTextFields<internal>()<transacts>:[]string =
        Just := case (GetJustification()):
            text_justification.Left => "left"
            text_justification.Center => "center"
            text_justification.Right => "right"
            text_justification.InvariantLeft => "left"
            text_justification.InvariantRight => "right"
        array{
            UiField("text", UiQuote(GetText())),
            UiField("color", UiColor(GetTextColor())),
            UiField("size", "{GetTextSize()}"),
            UiField("op", "{GetTextOpacity()}"),
            UiField("just", UiQuote(Just)),
            UiField("ovf", UiQuote(if (GetOverflowPolicy() = text_overflow_policy.Ellipsis) then "ellipsis" else "clip")),
            UiField("wrap", UiBool(AutoWrap)),
            UiField("wrapw", "{WrapWidth}"),
            UiField("wrapp", UiQuote(if (WrappingPolicy = text_wrapping_policy.PerCharacter) then "char" else "line"))}

# Text block widget.
text_block<public> := class<final>(text_base):
    # Shadow direction; false = no shadow
    DefaultShadowOffset<public>:?vector2 = false
    DefaultShadowColor<public>:color = NamedColors.Black
    DefaultShadowOpacity<public>:type{_X:float where 0.0 <= _X, _X <= 1.0} = 1.0
    var<private> CurShadowOffset:??vector2 = false
    var<private> CurShadowColor:?color = false
    var<private> CurShadowOpacity:?type{_X:float where 0.0 <= _X, _X <= 1.0} = false

    SetShadowOffset<public>(InShadowOffset:?vector2)<transacts>:void =
        set CurShadowOffset = option{InShadowOffset}
        UiMarkDirty()
    GetShadowOffset<public>()<transacts>:?vector2 = if (O := CurShadowOffset?) then O else DefaultShadowOffset

    SetShadowColor<public>(InColor:color)<transacts>:void =
        set CurShadowColor = option{InColor}
        UiMarkDirty()
    GetShadowColor<public>()<transacts>:color = if (C := CurShadowColor?) then C else DefaultShadowColor

    SetShadowOpacity<public>(InOpacity:type{_X:float where 0.0 <= _X, _X <= 1.0})<transacts>:void =
        set CurShadowOpacity = option{InOpacity}
        UiMarkDirty()
    GetShadowOpacity<public>()<transacts>:type{_X:float where 0.0 <= _X, _X <= 1.0} = if (O := CurShadowOpacity?) then O else DefaultShadowOpacity

    UiWrite<override>(Host:player_ui, SlotFields:[]string)<transacts>:string =
        Host.UiRegister(Self)
        Shadow := if (O := GetShadowOffset()?) then UiVec2(O) else "null"
        UiObj(UiHead("text") + SlotFields + UiTextFields() + array{
            UiField("shoff", Shadow),
            UiField("shcolor", UiColor(GetShadowColor())),
            UiField("shop", "{GetShadowOpacity()}")})

# ---- internals ----

UiEmptyMessage<localizes><internal>:message = ""

var UiIdCounter<internal>:weak_map(session, int) = map{}

UiNewId<internal>()<transacts>:int =
    Session := GetSession()
    Next := (if (N := UiIdCounter[Session]) then N else 0) + 1
    if (set UiIdCounter[Session] = Next) {}
    Next
