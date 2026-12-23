"""Camera tools: look at the game and the level from where you choose, without a person moving the view.

In UEFN the viewport camera and the play camera are things the person at the editor moves. In UE6 the editor and the
game are ours to drive, so these tools let an MCP client place the editor viewport, read where the play camera is,
put the play camera somewhere for a while, and take a picture. Positions are UE world coordinates (X forward,
Y right, Z up, cm) and rotations are degrees.
"""
import json
import os

import unreal

import toolset_registry

SHOT_DIR = "Saved/Screenshots/Camera"


def _game_world():
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
    if not w:
        raise RuntimeError("no play session is running (start one with PlayCheck StartSession)")
    return w


def _player_controller():
    pc = unreal.GameplayStatics.get_player_controller(_game_world(), 0)
    if not pc or not hasattr(pc, "show_fixed_view"):
        raise RuntimeError("player 1's controller is not a SlimeCubePlayerController")
    return pc


def _vec(v) -> dict:
    return {"x": round(v.x, 2), "y": round(v.y, 2), "z": round(v.z, 2)}


def _rot(r) -> dict:
    return {"pitch": round(r.pitch, 2), "yaw": round(r.yaw, 2), "roll": round(r.roll, 2)}


def _shot_path(name: str) -> str:
    folder = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), SHOT_DIR)
    os.makedirs(folder, exist_ok=True)
    return os.path.join(folder, (name or "shot") + ".png")


@unreal.uclass()
class CameraTools(unreal.ToolsetDefinition):
    """Cameras of the editor viewport and of the running game: read them, place them, and take pictures."""

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.READ)
    @staticmethod
    def get_play_camera() -> str:
        """Where the running game's camera is for player 1, and what it is looking through.

        Returns:
            JSON: camera location and rotation, the view target's name and class, the possessed pawn's class.
        """
        world = _game_world()
        pc = unreal.GameplayStatics.get_player_controller(world, 0)
        if not pc:
            raise RuntimeError("no player controller in the play world")
        cam = pc.player_camera_manager
        target = pc.get_view_target()
        pawn = pc.get_controlled_pawn()
        return json.dumps({
            "location": _vec(cam.get_camera_location()), "rotation": _rot(cam.get_camera_rotation()),
            "view_target": target.get_name() if target else None,
            "view_target_class": target.get_class().get_name() if target else None,
            "pawn_class": pawn.get_class().get_name() if pawn else None})

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.EXECUTE)
    @staticmethod
    def set_play_camera(x: float, y: float, z: float, pitch: float, yaw: float, blend_seconds: float | None = None) -> str:
        """Looks through a fixed camera in the running game (player 1) until release_play_camera.

        The game keeps running and its own camera rig keeps following; only what player 1 sees changes.

        Args:
            x: Camera location X (cm).
            y: Camera location Y (cm).
            z: Camera location Z (cm).
            pitch: Degrees, negative looks down.
            yaw: Degrees.
            blend_seconds: Blend time from the current view. Empty means a cut.

        Returns:
            JSON: the camera as set.
        """
        pc = _player_controller()
        pc.show_fixed_view(unreal.Vector(x, y, z), unreal.Rotator(pitch=pitch, yaw=yaw, roll=0.0), float(blend_seconds or 0.0))
        cam = pc.player_camera_manager
        return json.dumps({"fixed": pc.is_showing_fixed_view(), "location": _vec(unreal.Vector(x, y, z)),
                           "rotation": _rot(unreal.Rotator(pitch=pitch, yaw=yaw, roll=0.0))})

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.EXECUTE)
    @staticmethod
    def release_play_camera(blend_seconds: float | None = None) -> str:
        """Gives player 1's view back to the game's own camera (undoes set_play_camera).

        Args:
            blend_seconds: Blend time. Empty means a cut.

        Returns:
            JSON: whether a fixed view is still shown.
        """
        pc = _player_controller()
        pc.clear_fixed_view(float(blend_seconds or 0.0))
        return json.dumps({"fixed": pc.is_showing_fixed_view()})
    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.EXECUTE)
    @staticmethod
    def set_editor_camera(x: float, y: float, z: float, pitch: float, yaw: float) -> str:
        """Moves the level editor's viewport camera.

        Args:
            x: Location X (cm).
            y: Location Y (cm).
            z: Location Z (cm).
            pitch: Degrees, negative looks down.
            yaw: Degrees.

        Returns:
            JSON: the camera as set.
        """
        ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
        ues.set_level_viewport_camera_info(unreal.Vector(x, y, z), unreal.Rotator(pitch=pitch, yaw=yaw, roll=0.0))
        loc, rot = ues.get_level_viewport_camera_info()
        return json.dumps({"location": _vec(loc), "rotation": _rot(rot)})

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.EXECUTE)
    @staticmethod
    def take_picture(name: str | None = None, width: int | None = None, height: int | None = None) -> str:
        """Takes a picture of the active viewport (the game's view while playing, else the editor viewport).

        The file is written a frame or two later.

        Args:
            name: File name without extension. Empty means "shot".
            width: Pixels. Empty means 1280.
            height: Pixels. Empty means 720.

        Returns:
            JSON: the file path.
        """
        path = _shot_path(name)
        w, h = int(width or 1280), int(height or 720)
        game = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
        if game:
            # the editor's screenshot call grabs the level viewport even while playing; HighResShot in the game world grabs the game
            unreal.SystemLibrary.execute_console_command(game, f'HighResShot {w}x{h} filename="{path}"')
        else:
            unreal.AutomationLibrary.take_high_res_screenshot(w, h, path)
        return json.dumps({"path": path, "of": "game" if game else "editor"})
