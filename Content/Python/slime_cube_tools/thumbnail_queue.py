"""Map thumbnails, rendered in the running game and kept up to date by themselves.

The blocks get their colors from Verse at run time, so a thumbnail is taken in a play session: the map prefab is
spawned far from everything in the play world (C++ SlimeCubeEditorLibrary.begin_game_thumbnail), given a moment for
its components to start, captured with the game's lights and written into T_Map_<id> (finish_game_thumbnail).

enqueue(map_id) is all a caller does (the level editor's save does it). A small state machine on the editor's tick
starts Play In Editor when there is work and no play session, takes the queued maps one by one, and stops the session
it started. The editor stays usable meanwhile; nothing waits.
"""
import time

import unreal

from slime_cube_tools import level_editor as le, scene_graph, map_thumbnails

SPAWN_AT = unreal.Vector(-200000.0, -200000.0, 50000.0)   # far from the courses, the lobby and the result stage
SETTLE_SECONDS = 1.2        # time for the map's Verse components to start and color the blocks
START_SECONDS = 4.0         # time for a play session to come up before the first map

_queue = []          # [(map_id, generated class, bounds lo, bounds hi, accent)]
_done = {}
_state = {"phase": "idle", "since": 0.0, "map": None, "started_pie": False, "handle": None}


def _play_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def _set(phase, **kw):
    _state.update(kw)
    _state["phase"] = phase
    _state["since"] = time.time()


def _tick(_dt):
    try:
        _step()
    except Exception as ex:   # never leave the tick callback broken
        unreal.log_error("[thumbnails] %s" % ex)
        unreal.SlimeCubeEditorLibrary.end_game_thumbnail()
        if _state["map"]:
            m = _state["map"]
            _done[m["name"] if isinstance(m, dict) else m[0]] = str(ex)
        if _state["started_pie"] and _play_world():
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
        _set("idle", map=None, started_pie=False)


def _step():
    phase, elapsed = _state["phase"], time.time() - _state["since"]
    if phase == "idle":
        if not _queue:
            return _stop_ticking()
        if _play_world():
            _set("next", started_pie=False)
        else:
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            _set("starting", started_pie=True)
    elif phase == "starting":
        if _play_world() and elapsed >= START_SECONDS:
            _set("next")
        elif elapsed > 60:
            raise RuntimeError("the play session did not start")
    elif phase == "next":
        if not _queue:
            if _state["started_pie"]:
                unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
            return _set("idle", map=None)
        item = _queue.pop(0)
        cls = item["cls"] if isinstance(item, dict) else item[1]
        name = item["name"] if isinstance(item, dict) else item[0]
        err = unreal.SlimeCubeEditorLibrary.begin_game_thumbnail(cls, SPAWN_AT)
        if err:
            _done[name] = err
            return _set("next")
        _set("settling", map=item)
    elif phase == "settling" and elapsed >= SETTLE_SECONDS and isinstance(_state["map"], dict):
        job = _state["map"]
        err = unreal.SlimeCubeEditorLibrary.finish_game_promo_png(job["png"], job["size"], job["yaw"], job["pitch"], job["min_width"], job["contrast"], job["saturation"])
        _done[job["name"]] = err or job["png"]
        unreal.log("[thumbnails] %s: %s" % (job["name"], _done[job["name"]]))
        _set("next", map=None)
    elif phase == "settling" and elapsed >= SETTLE_SECONDS:
        map_id, _cls, lo, hi, (r, g, b) = _state["map"]
        path = "%s/T_Map_%s.T_Map_%s" % (le.THUMB_FOLDER, map_id, map_id)
        err = unreal.SlimeCubeEditorLibrary.finish_game_thumbnail(path, unreal.LinearColor(r, g, b, 1.0), lo, hi, 480, 270)
        _done[map_id] = err or path
        unreal.log("[thumbnails] %s: %s" % (map_id, _done[map_id]))
        _set("next", map=None)


def _start_ticking():
    if _state["handle"] is None:
        _state["handle"] = unreal.register_slate_post_tick_callback(_tick)


def _stop_ticking():
    if _state["handle"] is not None:
        unreal.unregister_slate_post_tick_callback(_state["handle"])
        _state["handle"] = None


def enqueue(*map_ids):
    """Queues maps for a new thumbnail (taken in a play session, started and stopped here if none is running).
    What the capture needs from the editor (the prefab class, the bounds, the accent) is read now: the editor asset
    functions do not work while a play session runs."""
    if _play_world() is None:
        sg = unreal.get_editor_subsystem(unreal.SceneGraphEditorSubsystem)
        for m in map_ids:
            if not m or any(q[0] == m for q in _queue):
                continue
            prefab = scene_graph.load_prefab(le.MAP_FOLDER, le.MAP_PREFIX, m)
            cls = sg.get_prefab(prefab).get_editor_property("generated_class")
            lo, hi = map_thumbnails._map_bounds(prefab)
            _queue.append((m, cls, lo, hi, map_thumbnails._accent(m)))
    else:
        raise RuntimeError("stop the play session first (the map data is read in the editor)")
    _start_ticking()
    return status()


def enqueue_all():
    ids = []
    for a in unreal.EditorAssetLibrary.list_assets(le.MAP_FOLDER, False, False):
        name = a.split(".")[-1]
        if name.startswith(le.MAP_PREFIX):
            ids.append(name[len(le.MAP_PREFIX):])
    return enqueue(*ids)


def status():
    cur = _state["map"]
    name = lambda q: q["name"] if isinstance(q, dict) else q[0]
    return {"phase": _state["phase"], "current": name(cur) if cur else None,
            "queued": [name(q) for q in _queue], "done": dict(_done)}


def enqueue_promo(prefab_paths, folder, size=1024, yaw=45.0, pitch=-30.0, min_width=160.0, contrast=1.3, saturation=1.15):
    """Queues promo renders: each prefab (asset path) spawned in a play session, framed automatically and written as a
    square PNG with a transparent background to folder/<prefab name>.png (C++ finish_game_promo_png)."""
    if _play_world() is not None:
        raise RuntimeError("stop the play session first (the prefab classes are read in the editor)")
    sg = unreal.get_editor_subsystem(unreal.SceneGraphEditorSubsystem)
    for path in prefab_paths:
        name = path.split("/")[-1].split(".")[0]
        cls = sg.get_prefab(unreal.load_asset(path)).get_editor_property("generated_class")
        _queue.append({"name": name, "cls": cls, "png": "%s/%s.png" % (folder.replace("\\", "/"), name),
                       "size": int(size), "yaw": float(yaw), "pitch": float(pitch), "min_width": float(min_width), "contrast": float(contrast), "saturation": float(saturation)})
    _start_ticking()
    return status()
