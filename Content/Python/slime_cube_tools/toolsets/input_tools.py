"""Input tools: play the running game like a person, with a virtual mouse, keyboard and gamepad.

UEFN has no way for a tool to press a button in a play session; here the game is ours, so the C++ side
(USlimeCubeVirtualInput) takes the input and these tools are its MCP face:
  - the mouse is a virtual cursor drawn on the game viewport with a small "M" badge (so it is never mistaken for the
    real one). Moves, clicks and the wheel go to the game window only (UMG hover / press / click work); the editor
    and the real mouse are not touched
  - keys and gamepad go straight to player 1's controller (Enhanced Input sees them whatever window has focus)
Positions are 0..1 across the game viewport (0,0 top left). Keys are Unreal key names: SpaceBar, W, A, S, D, Escape,
Enter, LeftShift, Gamepad_FaceButton_Bottom (A / Cross), Gamepad_FaceButton_Right, Gamepad_DPad_Up, Gamepad_Special_Right ...
A play session must be running (PlayCheck StartSession, or SlimeCubeTools run_script).
"""
import json

import unreal

import toolset_registry


def _vi():
    return unreal.SlimeCubeVirtualInput


def _ok(done: bool, what: str) -> str:
    if not done:
        raise RuntimeError("%s: no play session is running, or the input was not valid" % what)
    return _vi().get_state()


@unreal.uclass()
class InputTools(unreal.ToolsetDefinition):
    """Virtual mouse (an "M" badged cursor), keyboard and gamepad for the running game."""

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.EXECUTE)
    @staticmethod
    def mouse_move(x: float, y: float, seconds: float | None = None) -> str:
        """Moves the virtual cursor to (x, y), 0..1 across the game view. With seconds, glides there over that time.

        Args:
            x: 0 (left) .. 1 (right).
            y: 0 (top) .. 1 (bottom).
            seconds: Time to glide there. Empty means jump at once.

        Returns:
            JSON state (cursor position, buttons and keys held).
        """
        if seconds:
            return _ok(_vi().mouse_glide_to(x, y, float(seconds)), "mouse_move")
        return _ok(_vi().mouse_move_to(x, y), "mouse_move")

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.EXECUTE)
    @staticmethod
    def mouse_click(button: str | None = None, x: float | None = None, y: float | None = None) -> str:
        """Clicks a mouse button at the virtual cursor (moving it to (x, y) first when given).

        Args:
            button: Left (default), Right or Middle.
            x: Optional position to move to first, 0..1.
            y: Optional position to move to first, 0..1.

        Returns:
            JSON state.
        """
        if x is not None and y is not None:
            _vi().mouse_move_to(x, y)
        return _ok(_vi().mouse_click(button or "Left"), "mouse_click")

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.EXECUTE)
    @staticmethod
    def mouse_button(button: str, down: bool) -> str:
        """Presses or releases a mouse button at the virtual cursor (for drags: press, move, release).

        Args:
            button: Left, Right or Middle.
            down: True to press, false to release.

        Returns:
            JSON state.
        """
        return _ok(_vi().mouse_button(button, bool(down)), "mouse_button")

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.EXECUTE)
    @staticmethod
    def mouse_wheel(delta: float) -> str:
        """Turns the mouse wheel at the virtual cursor.

        Args:
            delta: Notches; positive turns away from the user (scroll up).

        Returns:
            JSON state.
        """
        return _ok(_vi().mouse_wheel(float(delta)), "mouse_wheel")

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.EXECUTE)
    @staticmethod
    def mouse_look(dx: float, dy: float, seconds: float) -> str:
        """Moves the mouse as camera look input (mouse X / Y axes) for a while.

        Args:
            dx: Mouse X units per second.
            dy: Mouse Y units per second.
            seconds: How long.

        Returns:
            JSON state.
        """
        return _ok(_vi().mouse_look(float(dx), float(dy), float(seconds)), "mouse_look")

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.EXECUTE)
    @staticmethod
    def key_press(key: str, hold_seconds: float | None = None) -> str:
        """Presses a keyboard key or gamepad button, holds it, and lets go.

        Args:
            key: Unreal key name (SpaceBar, W, Escape, Gamepad_FaceButton_Bottom ...).
            hold_seconds: How long to hold. Empty means one frame (a tap).

        Returns:
            JSON state.
        """
        return _ok(_vi().press_key(key, float(hold_seconds or 0.0)), "key_press")

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.EXECUTE)
    @staticmethod
    def gamepad_stick(stick: str, x: float, y: float, seconds: float) -> str:
        """Tilts a gamepad stick for a while.

        Args:
            stick: Left or Right.
            x: -1 (left) .. 1 (right).
            y: -1 (down) .. 1 (up).
            seconds: How long to hold the tilt.

        Returns:
            JSON state.
        """
        return _ok(_vi().set_stick(stick, float(x), float(y), float(seconds)), "gamepad_stick")

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.EXECUTE)
    @staticmethod
    def gamepad_axis(key: str, value: float, seconds: float) -> str:
        """Holds any analog axis (a trigger: Gamepad_LeftTriggerAxis, Gamepad_RightTriggerAxis ...) at a value.

        Args:
            key: Unreal axis key name.
            value: The value to hold.
            seconds: How long.

        Returns:
            JSON state.
        """
        return _ok(_vi().set_axis(key, float(value), float(seconds)), "gamepad_axis")

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.EXECUTE)
    @staticmethod
    def release_all() -> str:
        """Lets go of every key, button, stick and mouse button the tools are holding.

        Returns:
            JSON state.
        """
        return _ok(_vi().release_all(), "release_all")

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.EXECUTE)
    @staticmethod
    def end_operation() -> str:
        """Ends the MCP operation now: lets go of everything, hides the "M" cursor and the "operated by MCP" sign, and gives the
        game back to the person's own input (it also ends by itself a few quiet seconds after the last input; see
        Project Settings > Plugins > Slime Cube MCP Input).

        Returns:
            JSON state.
        """
        return _ok(_vi().end_operation(), "end_operation")

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.READ)
    @staticmethod
    def input_state() -> str:
        """Returns whether a game is running, where the virtual cursor is and what is being held.

        Returns:
            JSON state.
        """
        return _vi().get_state()

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.EXECUTE)
    @staticmethod
    def hide_cursor() -> str:
        """Hides the "M" cursor (it shows again on the next mouse move).

        Returns:
            JSON state.
        """
        return _ok(_vi().hide_cursor(), "hide_cursor")
