using { /Verse.org/SceneGraph }
using { /Verse.org/Simulation }
using { /Verse.org/SpatialMath }
using { /SlimeCubeUE6.com/SlimeCubeGlue }

# UE6 edition of the UEFN result_camera_component (CameraExperimentalKit).
# What it does: shows the result stage's fixed view to whoever is watching the result screen. On result_started_event the
#   player's view goes to a fixed camera at the stage camera's place, looking the stage camera's way, with the stage's
#   field of view (the glue's ShowFixedView: a camera actor and the player controller's view target); on
#   result_ended_event it goes back to the player's own camera (ClearFixedView).
# UE6 difference: UEFN has to go through the @experimental camera API (and pushes an override on the character's camera,
#   because a camera handed to the director could take seconds to blend in). UE6 sets the view target directly: it cuts
#   on the same frame, and nothing is @experimental.
# Placement: the result stage entity (Result; same entity as result_stage_component), as in UEFN.
result_camera_component<public> := class<final_super>(component):

    # Kept for the UEFN edition's placed values (UE6 has one view per player, so there is nothing to rank). Default 100
    @editable
    Priority<public>:int = 100

    var<private> Watching:[]player = array{}

    OnEndSimulation<override>():void =
        for (P : Watching):
            ClearFixedView(P)
        set Watching = array{}
        (super:)OnEndSimulation()

    OnReceive<override>(SceneEvent:scene_event):logic =
        if (Started := result_started_event[SceneEvent], P := player[Started.Agent]):
            View := Started.Stage.GetCameraTransform()
            From := View.Translation
            To := From + vector3{Forward := 100.0} * View.Rotation
            ShowFixedView(P, From.Forward, From.Left, From.Up, To.Forward, To.Left, To.Up, Started.Stage.CameraFieldOfViewDegrees)
            if (not Watching.Find[P]):
                set Watching += array{P}
        else if (Ended := result_ended_event[SceneEvent], P := player[Ended.Agent]):
            ClearFixedView(P)
            set Watching = for (W : Watching, W <> P) { W }
        false
