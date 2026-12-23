"""Plays a course through the virtual input (the same keys and stick a person would use), steering by the player's
position as the game reports it. Used to film a stage played entirely through MCP.

A route is a list of legs in map cells (the level editor's cells: 100 cm, x forward, y right, relative to the map root):
    {"to": [x, y]}                 walk/run to the cell point
    {"to": [x, y], "jump_x": 7.6}  ...and press jump once when the body passes x = 7.6 (cells) going forward
    {"to": [x, y], "jump_y": 3.6}  ...or when it passes y = 3.6 going right
    {"to": [x, y], "hold": 0.4}    ...then stand still for that many seconds
Falling back (to a checkpoint) is noticed by the body jumping backwards; the route then resumes from the first leg
ahead of where the body is.
"""
import asyncio
import json
import math
import time

import unreal

CELL = 100.0
TOLERANCE_CM = 45.0


def _vi():
    return unreal.SlimeCubeVirtualInput


def _pos():
    r = _vi().get_player_position()   # Python gets (ok, position) or, depending on the binding, the position / None
    if isinstance(r, tuple):
        return r[1] if r[0] else None
    return r if r is not None and (r.x or r.y or r.z) else None


def _camera_yaw():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
    cam = unreal.GameplayStatics.get_player_camera_manager(world, 0) if world else None
    return cam.get_camera_rotation().yaw if cam else 0.0


async def play_route(route, origin, timeout_s=180.0, log=None):
    """Drives player 1 along route (legs in cells, relative to origin = the map root in UE cm). Returns a summary."""
    ox, oy, _oz = origin
    legs = route if isinstance(route, list) else json.loads(route)
    i = 0
    jumped = set()
    start = time.time()
    last_x = None
    last_z = 0.0
    leg_since = time.time()
    last_note = 0.0
    events = []

    def say(msg):
        events.append("%.1fs %s" % (time.time() - start, msg))
        if log:
            log(msg)

    while i < len(legs) and time.time() - start < timeout_s:
        await asyncio.sleep(0.03)
        p = _pos()
        if p is None:
            continue
        cx, cy = (p.x - ox) / CELL, (p.y - oy) / CELL
        # near the end, a jump far away (to the result stage) means the crystal was touched: the run is over
        if last_x is not None and i >= len(legs) - 3 and (abs(cx - last_x) > 20.0 or abs(cy) > 40.0):
            say("cleared (moved to the result stage from x=%.1f)" % last_x)
            i = len(legs)
            break
        # a respawn moves the body far back: resume from the first leg ahead of it
        if last_x is not None and cx < last_x - 3.0:
            i = next((k for k, leg in enumerate(legs) if leg["to"][0] > cx + 0.2), i)
            jumped = {k for k in jumped if k < i}
            say("respawned at x=%.1f, resuming at leg %d (last seen x=%.1f z=%.1f)" % (cx, i, last_x, last_z))
        last_x = cx
        if time.time() - leg_since > 4.0 and time.time() - last_note > 2.0:
            last_note = time.time()
            say("still on leg %d at (%.2f, %.2f, z %.2f)" % (i, cx, cy, (p.z - _oz) / CELL))
        last_z = (p.z - _oz) / CELL
        leg = legs[i]
        tx, ty = leg["to"]
        dx, dy = (tx - cx) * CELL, (ty - cy) * CELL
        dist = math.hypot(dx, dy)
        # jump trigger for this leg
        if i not in jumped:
            if ("jump_x" in leg and cx >= leg["jump_x"]) or ("jump_y" in leg and cy >= leg["jump_y"]):
                _vi().press_key("SpaceBar", 0.18)
                jumped.add(i)
                say("jump on leg %d at (%.1f, %.1f)" % (i, cx, cy))
        z = (p.z - _oz) / CELL
        # a landing leg ("land_z": the top of the block to land on) is done only once the body is down on it
        landing = "land_z" in leg and z > float(leg["land_z"]) + 0.6
        passed = not (leg.get("hold") or i == len(legs) - 1 or "land_z" in leg) and dist <= TOLERANCE_CM * 2.5
        if (dist <= TOLERANCE_CM or passed) and not landing:
            _vi().set_stick("Left", 0.0, 0.0, 0.05)
            if leg.get("hold"):
                await asyncio.sleep(float(leg["hold"]))
            leg_since = time.time()
            say("leg %d reached (%.1f, %.1f, z %.1f)" % (i, cx, cy, (p.z - _oz) / CELL))
            i += 1
            continue
        # stick in the camera's frame: forward = camera yaw, right = +90 degrees
        yaw = math.radians(_camera_yaw())
        fwd = (math.cos(yaw), math.sin(yaw))
        right = (-math.sin(yaw), math.cos(yaw))
        ux, uy = dx / dist, dy / dist
        sx = ux * right[0] + uy * right[1]
        sy = ux * fwd[0] + uy * fwd[1]
        # slow down only where the route stops (a hold, or the end); elsewhere run through the point at full speed
        stops = leg.get("hold") or i == len(legs) - 1 or "land_z" in leg
        scale = 1.0 if (dist > 120 or not stops) else max(0.35, dist / 120.0)
        _vi().set_stick("Left", sx * scale, sy * scale, 0.1)
    _vi().set_stick("Left", 0.0, 0.0, 0.05)
    return {"done": i >= len(legs), "legs_done": i, "legs": len(legs), "seconds": round(time.time() - start, 1),
            "events": events[:25] + ["..."] + events[-25:]}


# First Steps (m01): from the start pad over the gaps, up the steps, the bounce pad, onto the switch, over the bridge
# it raises, up to the crystal. Map root of m01 in the play level: UE (0, 60000, 3000)
ROUTES = {
    "m01": {
        "origin": (0.0, 60000.0, 3000.0),
        "legs": [
            {"to": [7.4, 2.0]},
            {"to": [12.0, 2.0], "jump_x": 7.3},
            {"to": [16.5, 2.0], "jump_x": 13.6},
            {"to": [20.5, 2.0], "jump_x": 17.6},
            {"to": [24.5, 2.5], "jump_x": 21.5},
            {"to": [31.0, 2.0], "jump_x": 25.5},
            {"to": [34.0, 2.0]},
            {"to": [38.5, 2.0], "land_z": 7},
            {"to": [42.0, 2.5]},
            {"to": [43.0, 4.0], "jump_x": 0.0, "land_z": 8, "hold": 0.8},
            {"to": [44.0, 2.0]},
            {"to": [52.5, 2.0]},
            {"to": [57.5, 2.0], "jump_x": 54.6, "land_z": 8},
            {"to": [61.0, 2.0], "jump_x": 58.6, "land_z": 9},
            {"to": [62.5, 2.5]},
        ],
    },
}
