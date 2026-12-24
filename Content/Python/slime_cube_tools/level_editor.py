"""Slime Cube level editor (UE6 native): edits the map prefabs themselves.

- A map is a stage prefab /SlimeCube/VersePrefab/Map/PF_Map_<id>: its root entity holds one entity per block.
- A block kind is a prefab /SlimeCube/LevelKinds/PF_Kind_<kind>: one entity with the block's components and their
  default values. A placed block is an instance of its kind, so editing the kind prefab changes every block of that
  kind, and a block's own values are overrides edited in the Details panel.
- Positions are map cells (CELL cm): x forward, y right, z up; a block's position is its minimum corner, its size
  is in cells (the cube mesh is 1 cell at scale 1, its pivot at the bottom centre), rot is quarter turns.

Used by the Level Editor panel (C++, SlimeCubeEditor module) and the MCP toolset (toolsets/level_editor_tools.py).
Everything here is synchronous.
"""

import unreal

from slime_cube_tools.scene_graph import (
    children_of, components_of, get_values, identity, LevelEditorError, load_prefab, root_of, short_name, subsystem, transform_component_of, yaw_of)

CELL = 100.0
MAP_FOLDER = "/SlimeCube/VersePrefab/Map"
KIND_FOLDER = "/SlimeCube/LevelKinds"
MAP_PREFIX = "PF_Map_"
KIND_PREFIX = "PF_Kind_"

# Which component tells the kind of a block that is not an instance of a kind prefab (the maps made by the UEFN
# edition's tools). Checked in this order; a block with none of these is "solid".
KIND_BY_COMPONENT = [
    ("course_start_component", "start"), ("course_crystal_component", "crystal"),
    ("gimmick_checkpoint_component", "checkpoint"), ("gimmick_bounce_component", "bounce"),
    ("gimmick_ghost_component", "ghost"), ("gimmick_hazard_component", "hazard"), ("gimmick_crumble_component", "crumble"),
    ("gimmick_switch_component", "switch"), ("gimmick_reveal_component", "hidden"),
    ("gimmick_key_component", "key"), ("gimmick_lock_component", "lock"),
    ("gimmick_slime_block_component", "slime"), ("gimmick_gravity_zone_component", "gravity"),
    ("gimmick_wind_zone_component", "wind"), ("gimmick_light_reveal_component", "light"),
    ("mover_component", "mover"), ("orb_component", "orb"), ("pickup_component", "pickup"),
]


class _State:
    map_id = None
    cache = None   # block name -> block dict of the open map (read once, then kept in step by the edits here)
    entities = None  # block name -> entity of the open map


S = _State()


# ---------------------------------------------------------------- blocks <-> cells

def read_block(entity):
    t = get_values(transform_component_of(entity), ["localTransform"]).get("localTransform", {})
    tr, sc = t.get("translation", {}), t.get("scale", {})
    rot = int(round(yaw_of(t.get("rotation", {}).get("quaternion", {})) / 90.0)) % 4
    sx, sy, sz = (round(sc.get("forward", 1)), round(sc.get("left", 1)), round(sc.get("up", 1)))
    fx, fy = (sy, sx) if rot % 2 else (sx, sy)
    pos = [round(tr.get("forward", 0) / CELL - fx / 2.0), round(-tr.get("left", 0) / CELL - fy / 2.0),
           round(tr.get("up", 0) / CELL)]
    return {"pos": [int(p) for p in pos], "size": [int(sx), int(sy), int(sz)], "rot": rot}


def _write_block(entity, pos, size, rot):
    # Written through set_entity_transform (relative to the prefab root inside a prefab). Writing localTransform with
    # the object tools crashes the editor (the rotation it builds is not normalized).
    sx, sy, sz = size
    fx, fy = (sy, sx) if rot % 2 else (sx, sy)
    location = unreal.Vector((pos[0] + fx / 2.0) * CELL, (pos[1] + fy / 2.0) * CELL, pos[2] * CELL)
    rotation = unreal.Rotator(pitch=0.0, yaw=float((rot % 4) * 90), roll=0.0)
    subsystem().set_entity_transform(entity, unreal.Transform(location, rotation, unreal.Vector(float(sx), float(sy), float(sz))))

def kind_of(entity):
    cls = entity.get_class()
    name = cls.get_name()
    if name.startswith(KIND_PREFIX):
        return name[len(KIND_PREFIX):].removesuffix("_C")
    shorts = {short_name(c.get_class().get_name()) for c in components_of(entity)}
    for comp, kind in KIND_BY_COMPONENT:
        if comp in shorts:
            return kind
    return "solid"


# ---------------------------------------------------------------- maps

def list_maps():
    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    return sorted(str(a.asset_name)[len(MAP_PREFIX):] for a in ar.get_assets_by_path(MAP_FOLDER, False)
                  if str(a.asset_name).startswith(MAP_PREFIX))


def list_kinds():
    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    return sorted(str(a.asset_name)[len(KIND_PREFIX):] for a in ar.get_assets_by_path(KIND_FOLDER, False)
                  if str(a.asset_name).startswith(KIND_PREFIX))


def open_map(map_id, show=True):
    """Makes map_id the map being edited and (show) opens it in the prefab editor."""
    prefab = load_prefab(MAP_FOLDER, MAP_PREFIX, map_id)
    S.map_id = map_id
    S.cache = None
    S.entities = None
    if show:
        unreal.get_editor_subsystem(unreal.AssetEditorSubsystem).open_editor_for_assets([prefab])
    return summary()


def new_map(map_id):
    if unreal.EditorAssetLibrary.does_asset_exist("%s/%s%s" % (MAP_FOLDER, MAP_PREFIX, map_id)):
        raise LevelEditorError("map %s exists" % map_id)
    load_prefab(MAP_FOLDER, MAP_PREFIX, map_id, create=True)
    return open_map(map_id)


def map_prefab():
    if not S.map_id:
        raise LevelEditorError("no map is open")
    return load_prefab(MAP_FOLDER, MAP_PREFIX, S.map_id)


def map_root():
    return root_of(map_prefab())


def block_entity(name):
    if S.entities is None or name not in S.entities:
        S.entities = {e.get_name(): e for e in children_of(map_root())}
    if name in S.entities:
        return S.entities[name]
    raise LevelEditorError("no block %s in map %s" % (name, S.map_id))


def _block_info(e):
    b = read_block(e)
    b.update({"name": e.get_name(), "kind": kind_of(e)})
    return b


def _refresh(names):
    """Re-reads only these blocks into the cache (and drops the ones that are gone)."""
    S.entities = None
    if S.cache is None:
        return
    by_name = {e.get_name(): e for e in children_of(map_root())}
    S.entities = by_name
    for n in names:
        if n in by_name:
            S.cache[n] = _block_info(by_name[n])
        else:
            S.cache.pop(n, None)


def blocks():
    if S.cache is None:
        S.cache = {e.get_name(): _block_info(e) for e in children_of(map_root())}
    return [dict(b) for b in S.cache.values()]


def summary():
    return {"map": S.map_id, "blocks": len(children_of(map_root())) if S.map_id else 0}


def save():
    """Pushes the edits to placed instances of the map and saves the prefab."""
    prefab = map_prefab()
    subsystem().apply_prefab_edits(prefab)
    ok = unreal.EditorAssetLibrary.save_loaded_asset(prefab, False)
    # the map select card shows the map: queue a new thumbnail (taken in a play session, in the background)
    from slime_cube_tools import thumbnail_queue
    thumbnail_queue.enqueue(S.map_id)
    return {"map": S.map_id, "saved": bool(ok), "thumbnail": "queued"}


# ---------------------------------------------------------------- editing

def place(kind, pos, size=(1, 1, 1), rot=0):
    """Places an instance of the kind prefab at a cell position."""
    kind_prefab = load_prefab(KIND_FOLDER, KIND_PREFIX, kind)
    cls = subsystem().get_prefab(kind_prefab).get_editor_property("generated_class")
    e = subsystem().create_entity(cls, identity(), "B_%s" % kind, map_root()).get_editor_property("entity")
    _write_block(e, list(pos), list(size), int(rot))
    if S.entities is not None:
        S.entities[e.get_name()] = e
    if S.cache is not None:
        S.cache[e.get_name()] = {"pos": [int(p) for p in pos], "size": [int(v) for v in size], "rot": int(rot) % 4,
                                 "name": e.get_name(), "kind": kind}
    return e.get_name()


def move(names, delta):
    for n in names:
        e = block_entity(n)
        b = read_block(e)
        _write_block(e, [b["pos"][i] + int(delta[i]) for i in range(3)], b["size"], b["rot"])
    _refresh(names)
    return len(names)


def resize(name, size):
    e = block_entity(name)
    b = read_block(e)
    _write_block(e, b["pos"], [max(1, int(s)) for s in size], b["rot"])
    _refresh([name])
    return read_block(e)


def rotate(names, turns=1):
    for n in names:
        e = block_entity(n)
        b = read_block(e)
        _write_block(e, b["pos"], b["size"], (b["rot"] + int(turns)) % 4)
    _refresh(names)
    return len(names)


def duplicate(names, delta=(0, 0, 1)):
    made = []
    for n in names:
        e = block_entity(n)
        b = read_block(e)
        copy = subsystem().create_entity(e.get_class(), identity(), "B_%s" % kind_of(e), map_root()).get_editor_property("entity") \
            if e.get_class().get_name().startswith(KIND_PREFIX) else None
        if copy is None:
            raise LevelEditorError("%s is not a kind instance; register its kind first (register_kind)" % n)
        _write_block(copy, [b["pos"][i] + int(delta[i]) for i in range(3)], b["size"], b["rot"])
        made.append(copy.get_name())
    _refresh(made)
    return made


def delete(names):
    for n in names:
        subsystem().delete_entity(block_entity(n))
    _refresh(names)
    return len(names)


# ---------------------------------------------------------------- 2D (pixel) editing of one layer

def _footprint(b):
    sx, sy = b["size"][0], b["size"][1]
    return (sy, sx) if b["rot"] % 2 else (sx, sy)


def layer(z):
    """Blocks that occupy layer z, as cells: {"cells": [[x, y, kind, name], ...], "blocks": [...]} (every cell of each block)."""
    cells, hit = [], []
    for b in blocks():
        z0, z1 = b["pos"][2], b["pos"][2] + b["size"][2]
        if not (z0 <= z < z1):
            continue
        fx, fy = _footprint(b)
        hit.append(b)
        for x in range(b["pos"][0], b["pos"][0] + fx):
            for y in range(b["pos"][1], b["pos"][1] + fy):
                cells.append([x, y, b["kind"], b["name"]])
    return {"z": z, "cells": cells, "blocks": hit}


def _rectangles(cells):
    """Greedy merge of a set of (x, y) cells into rectangles [x, y, w, h] (rows first, then grown down)."""
    left = set(cells)
    out = []
    for (x, y) in sorted(cells, key=lambda c: (c[1], c[0])):
        if (x, y) not in left:
            continue
        w = 1
        while (x + w, y) in left:
            w += 1
        h = 1
        while all((x + i, y + h) in left for i in range(w)):
            h += 1
        for i in range(w):
            for j in range(h):
                left.discard((x + i, y + j))
        out.append([x, y, w, h])
    return out


def paint_layer(z, paint=(), erase=()):
    """Applies a 2D stroke on layer z. paint: [[x, y, kind], ...]; erase: [[x, y], ...].
    Cells painted with a kind become blocks of that kind (1 cell high), merged into as few rectangles as possible.
    A block that loses cells (erased or painted over) is rebuilt from its remaining cells (its own values are lost;
    only 1-high blocks are rebuilt, taller ones are left alone)."""
    touched = {(int(c[0]), int(c[1])) for c in list(paint) + list(erase)}
    lay = layer(z)
    by_name = {b["name"]: b for b in lay["blocks"]}
    rebuild = {}   # kind -> cells kept from removed blocks
    removed = 0
    for x, y, kind, name in lay["cells"]:
        if (x, y) in touched and name in by_name and by_name[name]["size"][2] == 1:
            b = by_name.pop(name)
            delete([name])
            removed += 1
            fx, fy = _footprint(b)
            keep = [(cx, cy) for cx in range(b["pos"][0], b["pos"][0] + fx) for cy in range(b["pos"][1], b["pos"][1] + fy)
                    if (cx, cy) not in touched]
            rebuild.setdefault(b["kind"], set()).update(keep)
    for x, y, kind in paint:
        rebuild.setdefault(kind, set()).add((int(x), int(y)))
    made = []
    for kind, cells in rebuild.items():
        for x, y, w, h in _rectangles(cells):
            made.append(place(kind, [x, y, z], [w, h, 1], 0))
    return {"removed": removed, "made": made}


def _box(pos, size, rot):
    sx, sy = (size[1], size[0]) if rot % 2 else (size[0], size[1])
    return (pos[0], pos[1], pos[2], pos[0] + sx, pos[1] + sy, pos[2] + size[2])


def _overlaps(a, b):
    return a[0] < b[3] and b[0] < a[3] and a[1] < b[4] and b[1] < a[4] and a[2] < b[5] and b[2] < a[5]


def place_checked(kind, pos, size, rot=0, overlap="skip"):
    """place(), but a block already in the way is kept (overlap="skip": nothing placed, returns None) or removed
    first (overlap="replace")."""
    new = _box(pos, size, rot)
    hit = [b["name"] for b in blocks() if _overlaps(new, _box(b["pos"], b["size"], b["rot"]))]
    if hit:
        if overlap != "replace":
            return None
        delete(hit)
    return place(kind, pos, size, rot)