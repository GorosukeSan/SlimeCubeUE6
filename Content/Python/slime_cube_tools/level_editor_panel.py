"""Bridge between the Level Editor panel (C++ Slate, SlimeCubeEditor module) and level_editor.

The panel calls call(op, args_json); the result goes back as JSON through SlimeCubeEditorLibrary.set_panel_result.
The selection is the one in the map's prefab editor.
"""
import json
import traceback

import unreal

from slime_cube_tools import level_editor as le, scene_graph


def _lib():
    return unreal.SlimeCubeEditorLibrary


_ARGS = {}


def _selected():
    """Block names the panel's viewport has selected (else the selection of the map's prefab editor)."""
    if _ARGS.get("names"):
        names = [e.get_name() for e in scene_graph.children_of(le.map_root())]
        out = [n for n in _ARGS["names"] if n in names]
        if out:
            return out
        raise le.LevelEditorError("the selected blocks are gone; select again")
    prefab = le.map_prefab()
    picked = [str(n) for n in _lib().get_selected_prefab_entity_names(prefab)]
    names = [e.get_name() for e in scene_graph.children_of(le.map_root())]
    out = []
    for p in picked:
        for n in names:
            if p == n or p.startswith(n + "_") or n.startswith(p + "_"):
                out.append(n)
                break
    if not out:
        raise le.LevelEditorError("select blocks first (click them in the view; shift-click adds)")
    return out


def _after_edit(select=None):
    prefab = le.map_prefab()
    unreal.get_editor_subsystem(unreal.SceneGraphEditorSubsystem).apply_prefab_edits(prefab)
    _lib().refresh_prefab_editor(prefab)


def _op(op, a):
    if op == "lists":
        return {"maps": le.list_maps(), "kinds": le.list_kinds()}
    if op == "open":
        le.open_map(a["map"], show=False)
        return {"message": "opened %s (%d blocks)" % (a["map"], len(le.blocks()))}
    if op == "new":
        le.new_map(a["map"])
        return {"message": "made map %s" % a["map"]}
    if op == "save":
        r = le.save()
        return {"message": "saved %s" % r["map"] if r["saved"] else "could not save %s" % r["map"]}
    if op == "selection":
        b = next(x for x in le.blocks() if x["name"] == _selected()[0])
        return {"message": "%s at %s size %s" % (b["kind"], b["pos"], b["size"]), "next_cell": b["pos"], "size": b["size"]}
    if op == "place":
        cell = list(a["cell"])
        if a.get("after_selection"):
            b = next(x for x in le.blocks() if x["name"] == _selected()[0])
            fx = b["size"][1] if b["rot"] % 2 else b["size"][0]
            cell = [b["pos"][0] + fx, b["pos"][1], b["pos"][2]]
        name = le.place(a["kind"], cell, a["size"], int(a.get("rot", 0)))
        _after_edit([name])
        fx = a["size"][1] if int(a.get("rot", 0)) % 2 else a["size"][0]
        return {"message": "placed %s at %s" % (a["kind"], cell), "next_cell": [cell[0] + fx, cell[1], cell[2]], "select": [name]}
    if op == "place_many":
        made, skipped = [], 0
        for it in a.get("items", []):
            name = le.place_checked(a["kind"], it["cell"], it["size"], int(a.get("rot", 0)), a.get("overlap", "skip"))
            if name:
                made.append(name)
            else:
                skipped += 1
        if made:
            _after_edit()
        msg = "placed %d %s" % (len(made), a["kind"]) + (" (%d skipped: occupied)" % skipped if skipped else "")
        return {"message": msg, "select": made}
    if op == "move":
        sel = _selected()
        le.move(sel, a["delta"])
        _after_edit(sel)
        return {"message": "moved %d by %s" % (len(sel), a["delta"])}
    if op == "rotate":
        sel = _selected()
        le.rotate(sel, 1)
        _after_edit(sel)
        return {"message": "turned %d" % len(sel)}
    if op == "resize":
        sel = _selected()
        for n in sel:
            le.resize(n, a["size"])
        _after_edit(sel)
        return {"message": "resized %d to %s" % (len(sel), a["size"])}
    if op == "duplicate":
        sel = _selected()
        made = []
        for n in sel:
            b = next(x for x in le.blocks() if x["name"] == n)
            fx = b["size"][1] if b["rot"] % 2 else b["size"][0]
            made += le.duplicate([n], [fx, 0, 0])
        _after_edit(made)
        return {"message": "duplicated %d" % len(made), "select": made}
    if op == "delete":
        sel = _selected()
        le.delete(sel)
        _after_edit()
        return {"message": "deleted %d" % len(sel), "select": []}
    if op == "layer":
        lay = le.layer(int(a["z"]))
        return {"z": lay["z"], "cells": [[c[0], c[1], c[2]] for c in lay["cells"]]}
    if op == "paint":
        r = le.paint_layer(int(a["z"]), a.get("paint", []), a.get("erase", []))
        _after_edit()
        lay = le.layer(int(a["z"]))
        return {"message": "layer %d: %d blocks rebuilt, %d made" % (int(a["z"]), r["removed"], len(r["made"])),
                "z": lay["z"], "cells": [[c[0], c[1], c[2]] for c in lay["cells"]]}
    raise le.LevelEditorError("unknown action %s" % op)


def _with_view(out):
    """Every answer carries what the panel's view needs: the blocks and the map prefab's class."""
    if le.S.map_id and isinstance(out, dict) and "error" not in out:
        out["blocks"] = le.blocks()
        out["map_class"] = scene_graph.subsystem().get_prefab(le.map_prefab()).get_editor_property("generated_class").get_path_name()
    return out


def call(op, args_json):
    global _ARGS
    try:
        _ARGS = json.loads(args_json or "{}")
        out = _with_view(_op(op, _ARGS))
    except le.LevelEditorError as e:
        out = {"error": str(e)}
    except Exception:
        unreal.log_error(traceback.format_exc())
        out = {"error": traceback.format_exc().strip().splitlines()[-1]}
    _lib().set_panel_result(json.dumps(out, ensure_ascii=False))
    return out
