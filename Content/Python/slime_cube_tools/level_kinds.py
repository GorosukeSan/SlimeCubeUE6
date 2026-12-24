"""Makes the kind prefabs (PF_Kind_<kind>) that the palette of the level editor offers, from blocks that are already in a map."""
import json

import unreal

from slime_cube_tools import level_editor
from slime_cube_tools.scene_graph import (
    children_of, components_of, get_values, LevelEditorError, load_prefab, object_tools, root_of, short_name, subsystem)


def register_kind(name, kind):
    """Makes a kind prefab PF_Kind_<kind> from a block of the open map: same components and values, at scale 1.
    Does not change the block itself."""
    if unreal.EditorAssetLibrary.does_asset_exist("%s/%s%s" % (level_editor.KIND_FOLDER, level_editor.KIND_PREFIX, kind)):
        raise LevelEditorError("kind %s exists" % kind)
    src = level_editor.block_entity(name)
    prefab = load_prefab(level_editor.KIND_FOLDER, level_editor.KIND_PREFIX, kind, create=True)
    root = root_of(prefab)
    have = {c.get_class().get_name() for c in components_of(root)}
    copied, failed = [], []
    for c in components_of(src):
        cname = c.get_class().get_name()
        if cname == "transform_component":
            continue
        if cname in have:
            target = next(x for x in components_of(root) if x.get_class().get_name() == cname)
        else:
            target = subsystem().add_component(root, c.get_class()).get_editor_property("component")
        names = [str(p).split(" ")[0] for p in (object_tools().call_method("ListProperties", (c,)) or [])]
        names = [p for p in names if "[" not in p and "." not in p]
        values = get_values(c, names) if names else {}
        if values and not object_tools().call_method("SetProperties", (target, json.dumps(values))):
            for k, v in values.items():
                if not object_tools().call_method("SetProperties", (target, json.dumps({k: v}))):
                    failed.append("%s.%s" % (short_name(cname), k))
        copied.append(short_name(cname))
    subsystem().apply_prefab_edits(prefab)
    unreal.EditorAssetLibrary.save_loaded_asset(prefab, False)
    return {"kind": kind, "components": copied, "values_not_copied": failed}


def seed_kinds():
    """Registers one kind per block kind found in the map prefabs (the first block of each kind), for kinds not registered yet."""
    done = set(level_editor.list_kinds())
    made = []
    keep = level_editor.S.map_id
    for m in level_editor.list_maps():
        level_editor.S.map_id = m
        for e in children_of(level_editor.map_root()):
            k = level_editor.kind_of(e)
            if k not in done:
                made.append(register_kind(e.get_name(), k))
                done.add(k)
    level_editor.S.map_id = keep
    return made
