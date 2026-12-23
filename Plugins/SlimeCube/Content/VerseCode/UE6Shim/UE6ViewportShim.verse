using { /Verse.org/Simulation }
using { /Verse.org/SpatialMath }
using { /SlimeCubeUE6.com/SlimeCubeGlue }

# UE6 stand-in for the viewport functions of UEFN's /Verse.org/Input (DeprojectViewportToWorld, ProjectWorldToViewport).
# They are <reads> in UEFN, so they cannot call the C++ glue; instead the shim's pump (PumpShim) stores each player's
# camera (GetViewTransform) and viewport (UiGetViewInfo) once per frame, and these do the math on that copy
# (one frame behind; before the first pump: a camera at the origin looking along Forward, 1920 x 1080, 90 degrees).
# Viewport coordinates: Left = pixels right of the viewport's left edge, Up = minus the pixels below its top edge
# (the same axes as UEFN; UEFN calls the unit centimeters, here it is the viewport's pixels). Forward is ignored.

# The world-space ray of a viewport point.
deproject_results<public> := struct<computes>:
    # Camera eye position
    Origin<public>:vector3 = vector3{}
    # Unit direction from the eye through the viewport point
    Direction<public>:vector3 = vector3{Forward := 1.0}

# The world ray through viewport point ViewportPosition (Left, Up; Forward ignored).
(Player:player).DeprojectViewportToWorld<public>(ViewportPosition:vector3)<reads>:deproject_results =
    View := ShimGetView(Player)
    TanH := Tan(Clamp(View.FovDegrees, 1.0, 179.0) * PiFloat / 360.0)
    TanV := TanH * View.Height / Max(View.Width, 1.0)
    X := ViewportPosition.Left / Max(View.Width, 1.0) * 2.0 - 1.0
    Y := 1.0 + ViewportPosition.Up / Max(View.Height, 1.0) * 2.0
    Rotation := View.Camera.Rotation
    Ray := Rotation.GetForwardAxis() - Rotation.GetLeftAxis() * (X * TanH) + Rotation.GetUpAxis() * (Y * TanV)
    Length := Ray.Length()
    deproject_results:
        Origin := View.Camera.Translation
        Direction := if (Length > 0.000001) then Ray * (1.0 / Length) else Rotation.GetForwardAxis()

# The viewport point (Left, Up; Forward 0) where WorldPosition is seen. Fails if it is behind the camera.
(Player:player).ProjectWorldToViewport<public>(WorldPosition:vector3)<decides><reads>:vector3 =
    View := ShimGetView(Player)
    TanH := Tan(Clamp(View.FovDegrees, 1.0, 179.0) * PiFloat / 360.0)
    TanV := TanH * View.Height / Max(View.Width, 1.0)
    Rotation := View.Camera.Rotation
    Offset := WorldPosition - View.Camera.Translation
    Depth := DotProduct(Offset, Rotation.GetForwardAxis())
    Depth > 0.01
    X := -DotProduct(Offset, Rotation.GetLeftAxis()) / Depth / TanH
    Y := DotProduct(Offset, Rotation.GetUpAxis()) / Depth / TanV
    vector3{Left := (X + 1.0) * 0.5 * View.Width, Up := (Y - 1.0) * 0.5 * View.Height}

# ---- internals ----

shim_view<internal> := struct<computes>:
    Camera<public>:transform = transform{}
    Width<public>:float = 1920.0
    Height<public>:float = 1080.0
    FovDegrees<public>:float = 90.0

var ShimViews<internal>:weak_map(session, [player]shim_view) = map{}

ShimGetView<internal>(Player:player)<reads>:shim_view =
    if (Views := ShimViews[GetSession()], View := Views[Player]) then View else shim_view{}

# Called by the pump every frame: copies each player's camera and viewport from the C++ glue
UpdateShimViews<internal>(Players:[]player):void =
    var Views:[player]shim_view = map{}
    for (Player : Players):
        Camera := GetViewTransform(Player)
        Info := UiGetViewInfo(Player)
        var View:shim_view = shim_view{Camera := Camera}
        if (Info.Length >= 3, W := Info[0], H := Info[1], F := Info[2], W > 0.0, H > 0.0, F > 0.0):
            set View = shim_view{Camera := Camera, Width := W, Height := H, FovDegrees := F}
        set Views = ConcatenateMaps(Views, map{Player => View})
    if (set ShimViews[GetSession()] = Views) {}
