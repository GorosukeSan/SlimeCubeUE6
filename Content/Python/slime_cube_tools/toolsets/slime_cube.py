"""Slime Cube editor tools: set up the level, and play the game in PIE to check it.

Everything here runs inside the editor. Long checks are `async` tools: they await PlayCheck tools and the
world clock, so the editor keeps ticking while they run.
"""
import asyncio
import json
import os
import shutil
import time

import unreal

import toolset_registry
from toolset_registry import execute_tool

GAME_COMPONENT = "/SlimeCube/_Verse.demo_game_component"
ENTITY_CLASS = "/EntityFramework/_Verse/VNI/Entity.entity"
GAME_ENTITY_NAME = "SC_Game"
SG = "EntityEditor.SceneGraphEditorSubsystem"
PC_SESSION = "PlayCheckToolset.PlayCheckSessionToolset"
PC_DRIVE = "PlayCheckToolset.PlayCheckDriveToolset"
PC_CAPTURE = "PlayCheckToolset.PlayCheckCaptureToolset"
LOG_CATEGORY = "LogSlimeCubeVerse"


def _log_path() -> str:
    return os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_log_dir()),
                        unreal.Paths.get_base_filename(unreal.Paths.get_project_file_path()) + ".log")


def _log_size() -> int:
    try:
        return os.path.getsize(_log_path())
    except OSError:
        return 0


def _log_text(since: int) -> str:
    """This editor's log after an offset (empty when it cannot be read)."""
    try:
        with open(_log_path(), encoding="utf-8", errors="replace") as f:
            f.seek(since)
            return f.read()
    except OSError:
        return ""


def _game_lines(since: int) -> list[str]:
    """The game's own log lines (`SC|...`, written through the Verse Print handler) after a log offset."""
    return [l[l.find("SC|"):] for l in _log_text(since).splitlines() if LOG_CATEGORY in l and "SC|" in l]


def _verse_errors(since: int) -> list[str]:
    keys = ("Runtime error", "Script error", "LogVerse: Error")
    return [l.strip()[:300] for l in _log_text(since).splitlines() if any(k in l for k in keys)]


def _value(result):
    return result.get("returnValue", result) if isinstance(result, dict) else result


def _game_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


# ---- run_script's steps. Each gets the step and returns the line to report ("" = nothing to report)

async def _step_wait(step) -> str:
    await asyncio.sleep(float(step["wait"]))
    return ""


async def _step_press(step) -> str:
    await execute_tool(PC_DRIVE, "PressInput", {"action": step["press"]})
    return ""


async def _step_hold(step) -> str:
    await execute_tool(PC_DRIVE, "HoldInput", {"action": step["hold"],
                                               "value": step.get("value", {"x": 0, "y": 1, "z": 0}),
                                               "frames": int(step.get("frames", 60))})
    return ""


async def _step_move(step) -> str:
    x, y = step["move"][0], step["move"][1]
    mouse = unreal.SlimeCubeVirtualInput
    ok = mouse.mouse_glide_to(x, y, float(step["over"])) if step.get("over") else mouse.mouse_move_to(x, y)
    return f"move {step['move']}: {ok}"


async def _step_route(step) -> str:
    from slime_cube_tools import autopilot
    route = autopilot.ROUTES[step["route"]]
    result = await autopilot.play_route(route["legs"], route["origin"], float(step.get("timeout", 120)))
    return f"route {step['route']}: {json.dumps(result)}"


async def _step_debug(step) -> str:
    unreal.SlimeCubeVirtualInput.send_debug_command(step["debug"])
    return f"debug {step['debug']}"


async def _step_mouse_down(step) -> str:
    return f"mdown: {unreal.SlimeCubeVirtualInput.mouse_button(step['mdown'] or 'Left', True)}"


async def _step_mouse_up(step) -> str:
    return f"mup: {unreal.SlimeCubeVirtualInput.mouse_button(step['mup'] or 'Left', False)}"


async def _step_mouse_click(step) -> str:
    return f"mclick: {unreal.SlimeCubeVirtualInput.mouse_click(step['mclick'] or 'Left')}"


async def _step_key(step) -> str:
    return f"key {step['key']}: {unreal.SlimeCubeVirtualInput.press_key(step['key'], float(step.get('secs', 0.0)))}"


async def _step_stick(step) -> str:
    x, y = step["stick"][0], step["stick"][1]
    return f"stick: {unreal.SlimeCubeVirtualInput.set_stick(step.get('side', 'Left'), x, y, float(step.get('secs', 0.5)))}"


async def _step_click(step) -> str:
    ui = unreal.get_world_subsystem(_game_world(), unreal.SlimeCubeUiSubsystem)
    ok = bool(ui and ui.click_button_with_text(step["click"], int(step.get("nth", 0))))
    return f"click {step['click']}: {ok}"


async def _step_buttons(step) -> str:
    ui = unreal.get_world_subsystem(_game_world(), unreal.SlimeCubeUiSubsystem)
    return f"buttons: {list(ui.list_button_labels()) if ui else None}"


# Looked up in this order, by the first of these keys a step has
STEPS = {
    "wait": _step_wait, "press": _step_press, "hold": _step_hold, "move": _step_move, "route": _step_route,
    "debug": _step_debug, "mdown": _step_mouse_down, "mup": _step_mouse_up, "mclick": _step_mouse_click,
    "key": _step_key, "stick": _step_stick, "click": _step_click, "buttons": _step_buttons,
}


async def _run_step(step) -> str:
    for key, run in STEPS.items():
        if key in step:
            return await run(step)
    return ""


async def _take_shot(name: str) -> str:
    """Saves a picture of the game with its UMG screens as Saved/Shots/<name>.png. Returns its path, or "" when none was made."""
    folder = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "Shots")
    os.makedirs(folder, exist_ok=True)
    path = os.path.join(folder, name + ".png").replace("\\", "/")
    if os.path.exists(path):
        os.remove(path)
    # "shot showui" keeps the UMG screens in the picture (HighResShot leaves them out); it writes
    # under Saved/Screenshots, so take the newest file from there
    shot_dir = unreal.Paths.convert_relative_path_to_full(unreal.Paths.screen_shot_dir())
    before = time.time()
    unreal.SystemLibrary.execute_console_command(_game_world(), "shot showui")
    for _ in range(30):
        await asyncio.sleep(0.2)
        new = [os.path.join(r, f) for r, _d, fs in os.walk(shot_dir) for f in fs
               if f.endswith(".png") and os.path.getmtime(os.path.join(r, f)) >= before - 0.5]
        if new:
            await asyncio.sleep(0.3)
            shutil.copyfile(max(new, key=os.path.getmtime), path)
            return path
    return ""


@unreal.uclass()
class SlimeCubeTools(unreal.ToolsetDefinition):
    """Slime Cube Demo: put the game in the level and play it in PIE to check that it works (walk, jump, reach the crystal)."""

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.EXECUTE)
    @staticmethod
    async def build_verse() -> str:
        """Compiles the project's Verse code in this editor and returns the result.

        Starts the editor's own Verse build (SlimeCubeEditorLibrary.start_verse_build, the Build Verse button) and reads
        the result from this editor's log. It does not use the Verse Workflow Server's port: that port is fixed (1962),
        and with a second editor running the request can reach the other editor. Refuses when this session already
        rolled back a failed build, because building again after a rollback can crash the editor: restart it first.

        Returns:
            JSON: message (the build lines and diagnostics), numErrors, numWarnings.
        """
        path = _log_path()
        try:
            with open(path, encoding="utf-8", errors="replace") as f:
                if any("Rollback complete." in line for line in f):
                    raise RuntimeError("this editor session rolled back a failed Verse build: restart the editor first")
        except OSError:
            pass
        start = os.path.getsize(path) if os.path.isfile(path) else 0
        if not unreal.SlimeCubeEditorLibrary.start_verse_build():
            raise RuntimeError("a Verse build cannot start now (one may be running)")
        lines, errors, warnings, last_new = [], 0, 0, time.time()
        deadline = time.time() + 600
        while time.time() < deadline:
            await asyncio.sleep(0.5)
            with open(path, encoding="utf-8", errors="replace") as f:
                f.seek(start)
                chunk = f.read()
            new = [l for l in chunk.splitlines() if "VerseBuild" in l or "Script error" in l or "Script warning" in l]
            if len(new) != len(lines):
                lines, last_new = new, time.time()
            text = "\n".join(lines)
            errors = sum("Script error" in l for l in lines)
            warnings = sum("Script warning" in l for l in lines)
            if "Build complete." in text or "Rollback complete." in text:
                break
            if errors and time.time() - last_new > 5:
                break
        message = "\n".join(l.split("]", 2)[-1].strip() for l in lines)
        return json.dumps({"message": message, "numErrors": errors, "numWarnings": warnings})

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.WRITE)
    @staticmethod
    async def place_game_entity() -> str:
        """Makes sure the open level has one entity with the game component, then saves the level.

        Returns:
            JSON: whether the entity was already there, its path, and whether the level was saved.
        """
        listed = _value(await execute_tool(SG, "ListEntities", {}))
        path = ""
        for item in (listed or {}).get("entities", []):
            comps = _value(await execute_tool(SG, "GetComponents", {"entity": item["entity"]}))
            if "demo_game_component" in json.dumps(comps):
                path = item["entity"]["refPath"]
                break
        already = bool(path)
        if not already:
            already = False
            tf = {"translation": {"x": 0, "y": 0, "z": 300}, "rotation": {"pitch": 0, "yaw": 0, "roll": 0},
                  "scale3D": {"x": 1, "y": 1, "z": 1}}
            made = _value(await execute_tool(SG, "CreateEntity", {"entityClass": {"refPath": ENTITY_CLASS},
                                                                  "transform": tf, "name": GAME_ENTITY_NAME}))
            entity = made["entity"]
            path = entity["refPath"]
            await execute_tool(SG, "AddComponent", {"entity": entity, "componentClass": {"refPath": GAME_COMPONENT}})
        saved = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
        return json.dumps({"already_there": already, "entity": path, "saved": bool(saved)})

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.EXECUTE)
    @staticmethod
    async def run_clear_test(jump_after_seconds: float | None = None, film: bool | None = None) -> str:
        """Plays the level in PIE the way a player would and checks that the course can be cleared.

        Holds forward on the move input, presses jump after the given world time, and waits for the game's
        `SC|goal` log line. Stops PIE afterwards.

        Args:
            jump_after_seconds: World seconds between starting to walk and pressing jump. Empty means 0.62.
            film: Also film the run with PlayCheck (manifest, contact sheets, mp4 under Saved/Capture/clear_run).

        Returns:
            JSON: pass (bool), the goal line, the game's log lines, Verse errors, and the capture folder when filmed.
        """
        jump_at = 0.62 if jump_after_seconds is None else float(jump_after_seconds)
        start = _log_size()
        capture = None
        await execute_tool(PC_SESSION, "StartSession", {"options": {
            "numClients": 1, "netMode": "Standalone", "warmupSeconds": 2.0, "timeoutSeconds": 120.0}})
        try:
            await execute_tool(PC_DRIVE, "WaitWorldSeconds", {"seconds": 1.0})
            token = None
            if film:
                token = _value(await execute_tool(PC_CAPTURE, "StartCapture", {
                    "tag": "clear_run", "seconds": 4.0, "settings": {"timing": "Fixed", "label": "clear"}}))
            hold = _value(await execute_tool(PC_DRIVE, "HoldInput", {
                "action": "IA_Move", "value": {"x": 0.0, "y": 1.0, "z": 0.0}, "frames": 300}))
            await execute_tool(PC_DRIVE, "WaitWorldSeconds", {"seconds": jump_at})
            await execute_tool(PC_DRIVE, "PressInput", {"action": "IA_Jump"})
            if isinstance(hold, dict) and hold.get("driveId") is not None:
                await execute_tool(PC_DRIVE, "WaitForDrive", {"driveId": hold["driveId"]})
            if token is not None:
                cap = _value(await execute_tool(PC_CAPTURE, "WaitForCapture", {"runToken": token}))
                if isinstance(cap, dict):
                    capture = cap.get("runDirectory")
            await asyncio.sleep(0.5)
        finally:
            await execute_tool(PC_SESSION, "StopSession", {})
        lines = _game_lines(start)
        goal = next((l for l in lines if l.startswith("SC|goal")), "")
        return json.dumps({"pass": bool(goal), "goal": goal, "lines": lines[-30:],
                           "verse_errors": _verse_errors(start), "capture": capture})

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.EXECUTE)
    @staticmethod
    async def run_smoke_test(seconds: float | None = None) -> str:
        """Starts PIE without any input, waits, and returns what the game logged (stage built, avatar landed).

        Args:
            seconds: Wall seconds to keep PIE running. Empty means 5.

        Returns:
            JSON: ok (stage and landing lines seen), the game's log lines and Verse errors.
        """
        wait = 5.0 if seconds is None else float(seconds)
        start = _log_size()
        await execute_tool(PC_SESSION, "StartSession", {"options": {
            "numClients": 1, "netMode": "Standalone", "warmupSeconds": 2.0, "timeoutSeconds": 120.0}})
        try:
            await asyncio.sleep(wait)
        finally:
            await execute_tool(PC_SESSION, "StopSession", {})
        lines = _game_lines(start)
        ok = any(l.startswith("SC|stage") for l in lines) and any(l.startswith("SC|land") for l in lines)
        return json.dumps({"ok": ok, "lines": lines[-30:], "verse_errors": _verse_errors(start)})

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.READ)
    @staticmethod
    def check_shared_assets(folder: str | None = None) -> str:
        """Loads every asset under a folder and reports the ones that fail or that reference missing packages.

        The meshes, materials, textures and sounds are the same .uasset files as the UEFN edition (copied as they
        are, references remapped with CoreRedirects), so the two editions can be compared visually.

        Args:
            folder: Content folder. Empty means /SlimeCube/VerseAsset.

        Returns:
            JSON: counts per class, failed loads, and missing dependencies.
        """
        root = folder or "/SlimeCube/VerseAsset"
        ar = unreal.AssetRegistryHelpers.get_asset_registry()
        ar.scan_paths_synchronous([root], True)
        paths = unreal.EditorAssetLibrary.list_assets(root, True, False)
        by_class: dict[str, int] = {}
        failed, missing = [], set()
        opts = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True,
                                                     include_hard_package_references=True)
        for p in paths:
            pkg = p.split(".")[0]
            a = unreal.load_asset(pkg)
            if not a:
                failed.append(pkg)
                continue
            cls = a.get_class().get_name()
            by_class[cls] = by_class.get(cls, 0) + 1
            for dep in ar.get_dependencies(pkg, opts) or []:
                d = str(dep)
                if d.startswith("/Script/") or d.startswith("/Engine/"):
                    continue
                if not unreal.EditorAssetLibrary.does_asset_exist(d):
                    missing.add(f"{pkg} -> {d}")
        return json.dumps({"assets": len(paths), "by_class": by_class, "failed": failed,
                           "missing_dependencies": sorted(missing)[:50]})

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.EXECUTE)
    @staticmethod
    async def run_script(steps: str) -> str:
        """Plays the level in PIE and runs a list of steps: waits, input presses and holds, and screenshots.

        Args:
            steps: JSON list. Each item is one of {"wait": seconds}, {"press": "IA_Jump"},
                {"hold": "IA_Move", "value": {"x":0,"y":1,"z":0}, "frames": 60}, {"shot": "name"},
                {"click": "button text", "nth": 0} (clicks a UI button by its label), {"buttons": true} (lists them),
                {"move": [x, y], "over": seconds} (the "M" virtual cursor, 0..1), {"mclick": "Left"},
                {"mdown": "Left"}, {"mup": "Left"}, {"route": "name"} (an autopilot route), {"debug": "command"},
                {"key": "SpaceBar", "secs": seconds}, {"stick": [x, y], "side": "Left", "secs": seconds}.
                Screenshots go to Saved/Shots/<name>.png.

        Returns:
            JSON: the game's log lines ([SlimeCube] and SC| lines), Verse errors and the screenshot files.
        """
        start = _log_size()
        shots, events = [], []
        await execute_tool(PC_SESSION, "StartSession", {"options": {
            "numClients": 1, "netMode": "Standalone", "warmupSeconds": 2.0, "timeoutSeconds": 300.0}})
        try:
            for step in json.loads(steps or "[]"):
                if "shot" in step:
                    path = await _take_shot(step["shot"])
                    if path:
                        shots.append(path)
                else:
                    event = await _run_step(step)
                    if event:
                        events.append(event)
        finally:
            await execute_tool(PC_SESSION, "StopSession", {})
        lines = [l[l.find(": ", l.find(LOG_CATEGORY)) + 2:] for l in _log_text(start).splitlines() if LOG_CATEGORY in l]
        return json.dumps({"lines": lines[-80:], "verse_errors": _verse_errors(start), "shots": shots,
                           "steps": events})

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.READ)
    @staticmethod
    def game_log(last: int | None = None) -> str:
        """Returns the game's latest log lines (`SC|...`) from this editor session.

        Args:
            last: How many lines from the end. Empty means 40.

        Returns:
            The lines, one per line.
        """
        n = 40 if last is None else int(last)
        return "\n".join(_game_lines(0)[-n:])