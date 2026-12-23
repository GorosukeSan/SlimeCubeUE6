# The C++ contract of the Verse UI stand-in (UE6Shim/UI and SlimeCubeGlue)

UE6 has no Verse UI (UEFN's widgets under `/UnrealEngine.com/Temporary/UI` and `/Fortnite.com/UI`).
The shared code still builds its widget trees with the same names, and the stand-in in `VerseCode/UE6Shim/UI/` keeps those trees on the Verse side.
The shim's per-frame pump (`PumpShim`) sends every changed root (a widget added to a `player_ui`) to C++ as one JSON string, **at most once per frame**.
C++ (UMG) builds or updates the screen from it and hands clicks and hovers back to Verse.

- Verse side: `Plugins/SlimeCube/Content/VerseCode/UE6Shim/`: `UI/UE6UIWidgets.verse` (widgets, JSON), `UI/UE6UIPlayer.verse` (`player_ui`, pump), `UI/UE6UIHud.verse` (the Fortnite HUD; does nothing), `UE6ViewportShim.verse` (`DeprojectViewportToWorld` / `ProjectWorldToViewport`)
- Native declarations: the "Verse UI stand-in" section at the end of `Plugins/SlimeCubeGlue/Source/SlimeCubeGlue/Verse/SlimeCubeGlue.native.verse`
- In the shared code, `using { /Fortnite.com/UI }` is replaced by `UE6Shim/UI`. `using { /UnrealEngine.com/Temporary/UI }` stays (in UE6 it only has vector2 / vector2i) and `UE6Shim/UI` is added next to it.

## 1. Natives

All are `<transacts>` and are called only from the pump, outside any failure context. Verse does not use the returned ints, but they must mean what is written here.

| Function | Meaning |
|---|---|
| `UiSetRoot(Player:player, RootId:int, ZOrder:int, InputMode:int, Tree:string):int` | Creates or replaces root RootId on Player's screen. `Tree` is the JSON of section 3. Larger `ZOrder` is in front (0 or more). `InputMode` 0 = takes no input (HUD), 1 = takes all input (menu). Returns 1 when shown |
| `UiRemoveRoot(Player:player, RootId:int):int` | Removes root RootId from the screen. Returns 1 if it was there |
| `UiSetFocus(Player:player, WidgetId:int):int` | Moves keyboard / gamepad focus to WidgetId (a widget in a tree already sent). Returns 1 on success |
| `UiPollEvents(Player:player):[]int` | Takes the UI events queued since the last call (the queue is emptied), as pairs `[Kind, WidgetId, Kind, WidgetId, ...]`. See section 4 |
| `UiTexturePath(Image:texture):string` | The key (object path) that names a texture in a tree. C++ resolves it when it builds the tree |
| `UiMaterialPath(Image:material):string` | The key that names a material in a tree: the object path for an asset, or any key C++ remembers for a material (instance) made by Verse at run time |
| `UiGetViewInfo(Player:player):[]float` | `[viewport width px, height px, horizontal FOV in degrees]`, or an empty array when unknown. Used by the `DeprojectViewportToWorld` stand-ins (the camera's position and direction come from `GetViewTransform`) |

### Order of calls in one frame (`PumpShim`)

1. Read the input.
2. For every player in the playspace, call `GetViewTransform` and `UiGetViewInfo` (Verse keeps the results for one frame).
3. For every player that has a `player_ui`:
   1. `UiPollEvents`, then signal each event on the Verse side (`OnClick` and so on)
   2. `UiRemoveRoot` for each removed root
   3. `UiSetRoot` for each changed root (`UiTexturePath` / `UiMaterialPath` are called while the tree is written)
   4. `UiSetFocus` if focus was requested (after the roots are sent)

When the same root is removed and added again within one frame, `UiSetRoot` follows `UiRemoveRoot` with the same RootId.

## 2. Ids and roots

- A widget id is a positive int: unique within the session (round), never reused, and the same for as long as the widget lives. **C++ must reuse UMG widgets by id and update only what differs** (a root that changes every frame, such as a timer, arrives as a whole tree every frame).
- `RootId` is the root widget's own id (equal to `id` of the top node).
- An id appears once in a tree. It can move to another parent in a later tree. The kind (`k`) of an id never changes.
- Verse does not send `UiRemoveRoot` when a player leaves or play ends. C++ cleans up by itself.

## 3. Tree format (JSON)

One node is one object with short keys. Numbers are Verse floats / ints written as strings of digits (they can be long, like `1.000000`; NaN / Inf should not appear, but the reader must survive them). Strings escape only `\"` `\\` `\n` `\r` `\t`; other control characters and UTF-8 are passed as they are.

### 3.1 Every node

| Key | Type | Meaning |
|---|---|---|
| `id` | int | Widget id |
| `k` | string | Kind (table below) |
| `vis` | `"visible"` / `"collapsed"` / `"hidden"` | `SetVisibility`. collapsed takes no space, hidden takes space but is not seen |
| `en` | bool | `SetEnabled`. false = cannot be pressed (and looks disabled) |
| `s` | object | The slot in the parent (child nodes only). Its contents depend on the parent's kind (section 3.3) |
| `c` | array | Child nodes (containers only) |

### 3.2 Keys per kind

| `k` | UEFN type | Keys |
|---|---|---|
| `canvas` | `canvas` | `c` (children have canvas slots) |
| `overlay` | `overlay` | `c` (children have alignment slots). Earlier children are further back |
| `stack` | `stack_box` | `orient`: `"h"` (left to right) / `"v"` (top to bottom), `c` (children have alignment slots with `dist`) |
| `button` | `button` | `c`: exactly one child (alignment slot). Reports clicks and hovers |
| `button_loud` / `button_regular` / `button_quiet` | same names (`text_button_base`) | `text`: the label. loud = large and prominent, regular = normal, quiet = subdued (C++ decides the style). Reports clicks |
| `text` | `text_block` | Section 3.4 |
| `color` | `color_block` | `color`, `op` (opacity 0-1), `size` ([width, height] desired size) |
| `texture` | `texture_block` | `img` (key from `UiTexturePath`), `tint`, `size`, `tileh` / `tilev` (bool; true = repeat, false = stretch) |
| `material` | `material_block` | `mat` (key from `UiMaterialPath`), `tint`, `size` |

### 3.3 Slots (`s` of a child)

Children of a canvas:

| Key | Type | Meaning (same as UMG's `UCanvasPanelSlot`) |
|---|---|---|
| `amin` | [x, y] | Anchor minimum (0-1, top left is 0,0) |
| `amax` | [x, y] | Anchor maximum |
| `off` | [l, t, r, b] | Offsets (`FMargin`). On an axis where the anchors are equal, l / t = position and r / b = size; where they spread, the distance from each side |
| `stc` | bool | SizeToContent (true = use the desired size and ignore r / b as a size) |
| `al` | [x, y] | Alignment (pivot, top left 0,0 to bottom right 1,1) |
| `z` | int | ZOrder within the canvas (larger is in front) |

Children of an overlay, stack or button (alignment slot):

| Key | Type | Meaning |
|---|---|---|
| `h` | `"left"` / `"center"` / `"right"` / `"fill"` | Horizontal alignment |
| `v` | `"top"` / `"center"` / `"bottom"` / `"fill"` | Vertical alignment |
| `pad` | [l, t, r, b] | Padding |
| `dist` | float or `null` (children of a stack only) | Share of the remaining width (height). `null` = the child's desired size (`ESlateSizeRule::Automatic`), a number = Fill with that ratio |

Defaults on the Verse side when the code gives nothing: overlay = left / top, stack = fill / fill, button = center / center, padding 0 (the defaults of the UMG slots). Canvas: anchors 0, offsets 0, SizeToContent false, alignment 0.

### 3.4 `text` (`text_block`)

| Key | Type | Meaning |
|---|---|---|
| `text` | string | The text (already localized) |
| `color` | [r, g, b] | Text color |
| `size` | float | Text size (px at 1080p). **0 = the default size on the C++ side** |
| `op` | float | Text opacity 0-1 |
| `just` | `"left"` / `"center"` / `"right"` | Justification |
| `ovf` | `"clip"` / `"ellipsis"` | When it overflows |
| `wrap` | bool | AutoWrap (wrap at the container's width) |
| `wrapw` | float | Wrap at this width (0 or less = no). `WrapTextAt` |
| `wrapp` | `"line"` / `"char"` | Where to wrap (word boundary / any character) |
| `shoff` | [x, y] or `null` | Shadow offset. `null` = no shadow |
| `shcolor` | [r, g, b] | Shadow color |
| `shop` | float | Shadow opacity 0-1 |

### 3.5 Units and colors

- Lengths (`size`, `off`, `pad`, `wrapw`, text size) are all **pixels at 1080p** (as in UEFN: 1 = 1 px when the screen is 1080 high). With UMG's default DPI curve (1.0 at a short side of 1080) they can be used as Slate units directly.
- Colors `[r, g, b]` are **sRGB (gamma encoded) 0-1**: Verse's `color` (ACES, linear) converted with `MakeSRGBFromColor`. C++ converts sRGB to linear to make an `FLinearColor` (for example `FLinearColor::FromSRGBColor(FColor(r*255, g*255, b*255))`). Opacity comes separately in `op` / `shop`; `tint` has no alpha.
- Vectors `[x, y]`: x = right, y = down.

### 3.6 Example

```json
{"id":5,"k":"canvas","vis":"visible","en":true,"c":[
  {"id":6,"k":"stack","vis":"visible","en":true,
   "s":{"amin":[0.5,0.1],"amax":[0.5,0.1],"off":[0.0,0.0,0.0,0.0],"stc":true,"al":[0.5,0.5],"z":0},
   "orient":"v","c":[
     {"id":7,"k":"text","vis":"visible","en":true,"s":{"h":"center","v":"fill","pad":[0.0,0.0,0.0,0.0],"dist":null},
      "text":"01:23.45","color":[1.0,1.0,1.0],"size":32.0,"op":1.0,"just":"center","ovf":"clip","wrap":false,"wrapw":0.0,"wrapp":"line",
      "shoff":null,"shcolor":[0.0,0.0,0.0],"shop":1.0},
     {"id":8,"k":"button_quiet","vis":"visible","en":true,"s":{"h":"fill","v":"fill","pad":[4.0,4.0,4.0,4.0],"dist":null},"text":"Retry"}]}]}
```

## 4. Events (`UiPollEvents`)

An int array of `[Kind, WidgetId]` pairs in the order they happened.

| Kind | Meaning | What fires in Verse |
|---|---|---|
| 1 | Clicked (`UButton::OnClicked`, including the gamepad's accept) | `button.OnClick()`, `button_*.OnClick()` |
| 2 | Hover / focus arrived | `button.HighlightEvent()` |
| 3 | Hover / focus left | `button.UnhighlightEvent()` |

- Verse only looks at ids in the tree it sent last; unknown ids and ids that are not buttons are dropped. Text buttons (`button_*`) use only 1.
- Do not send events from a button whose `en` is false.
- Events are handled in the next pump (the next frame).

## 5. Input mode and layering

- `ZOrder` is the order in which roots are layered on the player's screen (`AddToPlayerScreen` / the viewport's ZOrder).
- While at least one root has `InputMode` 1, show the mouse cursor and give input to the UI (GameAndUI / UIOnly). When none is left, return to game input.
- Roots with `InputMode` 0 (HUD) must not take clicks (no hit test), so that camera and movement keep working over the HUD, as in UEFN.

## 6. What the stand-in covers (Verse side)

- Works: `GetPlayerUI` / `player_ui` (both `AddWidget`s, `RemoveWidget`, `SetFocus`), `widget` (`SetVisibility` / `GetVisibility` / `SetEnabled` / `IsEnabled` / `GetParentWidget` / `GetRootWidget`), `canvas` / `canvas_slot` / `MakeCanvasSlot` / `anchors`, `overlay` / `overlay_slot`, `stack_box` / `stack_box_slot` / `orientation`, `button` / `button_slot` (`OnClick` / `HighlightEvent` / `UnhighlightEvent` / `SetWidget`), `text_button_base` / `button_loud` / `button_regular` / `button_quiet` (`OnClick` / `SetText` / `GetText`), `text_base` / `text_block` (every Set / Get, shadow), `color_block`, `texture_block`, `material_block`, `margin`, `horizontal_alignment` / `vertical_alignment`, `text_justification` / `text_overflow_policy` / `text_wrapping_policy`, `image_tiling`, `ui_input_mode`, `widget_visibility`, `widget_message`, `player_ui_slot`
- Does nothing: every method of the `fort_hud_controller` from `fort_playspace.GetHUDController()`, `player_ui.ShowHUDElements` / `HideHUDElements` / `ResetHUDElementVisibility`, `hud_element_identifier` and `creative_hud_identifier_*` / `player_hud_identifier_all` / `hud_identifier_*` (they can only be created)
- Missing: `slider_regular` and `TriggeringInputAction` (the shared code does not use them)
- Different from UEFN: `AutoWrap` / `WrapWidth` / `WrappingPolicy` are plain vars, so writing them while the text is shown is not sent until the root changes next. `MakeCanvasSlot` is `<transacts>` (`<computes>` in UEFN). Unlike in UEFN the widget classes can be derived from; do not.

## 7. Viewport (`UiGetViewInfo` and the `/Verse.org/Input` stand-in)

`(Player:player).DeprojectViewportToWorld(ViewportPosition)` and `ProjectWorldToViewport(WorldPosition)` are `<reads>` in UEFN, so they cannot call a native. The pump stores the results of `GetViewTransform` and `UiGetViewInfo` every frame and they calculate from that copy (one frame late; before the first pump: the origin, facing Forward, 1920x1080, 90 degrees).
In viewport coordinates Left is px from the left edge and Up is minus the px measured down from the top edge (the same axes as UEFN; UEFN documents the unit as cm, here it is real viewport px).
The width and height from `UiGetViewInfo` are the px of that player's viewport; the FOV is the horizontal FOV of `PlayerCameraManager` in degrees.
