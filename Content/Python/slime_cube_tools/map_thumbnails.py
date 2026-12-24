"""Renders the picture of a map into the texture its card in the map select shows."""
import json
import os

import unreal

from slime_cube_tools import level_editor
from slime_cube_tools.scene_graph import (
    children_of, components_of, get_values, load_prefab, root_of, subsystem)

THUMB_FOLDER = "/SlimeCube/VerseAsset/Texture/Thumbnail"
DEFAULT_ACCENT = (0.37, 0.85, 1.0)


def _accent(map_id):
    """The card's accent color for map_id: from the Course_Map root in the open level, else the UEFN level dump."""
    try:
        for i in subsystem().list_entities(None, "", None, False, 500).get_editor_property("entities"):
            e = i.get_editor_property("entity")
            for c in components_of(e):
                if c.get_class().get_name().endswith("course_map_component") and get_values(c, ["mapId"]).get("mapId") == map_id:
                    for k in components_of(e):
                        if k.get_class().get_name().endswith("card_info_component"):
                            a = get_values(k, ["accentColor"]).get("accentColor") or {}
                            return (a.get("r", 1), a.get("g", 1), a.get("b", 1))
    except Exception:
        pass
    dump = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "uefn_level_dump.json")
    if os.path.isfile(dump):
        for key, entry in json.load(open(dump, encoding="utf-8")).items():
            if key.startswith("Course_Map_%s_" % map_id) or key.startswith("Course_Map_%s__" % map_id):
                for cpath, values in entry.get("components", {}).items():
                    if cpath.endswith("card_info_component") and "accentColor" in values:
                        a = values["accentColor"]
                        return (a.get("r", 1), a.get("g", 1), a.get("b", 1))
    return DEFAULT_ACCENT


def render_thumbnail(map_id, width=480, height=270):
    """Renders map_id's thumbnail with the engine (C++ SlimeCubeEditorLibrary.render_map_thumbnail: the real meshes and
    lights, the UEFN edition's view) into T_Map_<id>, the texture its card already points to. Returns the texture path,
    or the reason it failed."""
    prefab = load_prefab(level_editor.MAP_FOLDER, level_editor.MAP_PREFIX, map_id)
    cls = subsystem().get_prefab(prefab).get_editor_property("generated_class")
    path = "%s/T_Map_%s.T_Map_%s" % (THUMB_FOLDER, map_id, map_id)
    # (preview world: the level_editor.blocks stay uncolored; thumbnail_queue takes the real thing in a play session)
    r, g, b = _accent(map_id)
    lo, hi = _map_bounds(prefab)
    err = unreal.SlimeCubeEditorLibrary.render_map_thumbnail(cls, path, unreal.LinearColor(r, g, b, 1.0), lo, hi, width, height)
    return err or path


def _map_bounds(prefab):
    """The extent (cm, relative to the map root) of the map's level_editor.blocks, from their cell positions and sizes."""
    lo = [1e18, 1e18, 1e18]
    hi = [-1e18, -1e18, -1e18]
    for e in children_of(root_of(prefab)):
        try:
            b = level_editor.read_block(e)
        except Exception:
            continue
        sx, sy, sz = b["size"]
        fx, fy = (sy, sx) if b["rot"] % 2 else (sx, sy)
        x0, y0, z0 = b["pos"]
        for i, (a, n) in enumerate(((x0, fx), (y0, fy), (z0, sz))):
            lo[i] = min(lo[i], a * level_editor.CELL)
            hi[i] = max(hi[i], (a + n) * level_editor.CELL)
    if lo[0] > hi[0]:
        return unreal.Vector(0, 0, 0), unreal.Vector(0, 0, 0)
    return unreal.Vector(*lo), unreal.Vector(*hi)


def render_all_thumbnails():
    """Renders the thumbnail of every map prefab (PF_Map_<id>). Returns {map_id: texture path or reason}."""
    out = {}
    for a in unreal.EditorAssetLibrary.list_assets(level_editor.MAP_FOLDER, False, False):
        name = a.split(".")[-1]
        if name.startswith(level_editor.MAP_PREFIX):
            map_id = name[len(level_editor.MAP_PREFIX):]
            try:
                out[map_id] = render_thumbnail(map_id)
            except Exception as ex:
                out[map_id] = str(ex)
    return out
