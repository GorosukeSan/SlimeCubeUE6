"""Builds the play level (L_Play) with the same composition as the UEFN edition's level: the top-level entities Game,
Lobby, Result, Loadout, Map3D and one Course_Map_<id> root per map (course_map_component + card_info_component,
StagePrefabs = PF_Map_<id>), plus UE6Boot (ue6_boot_component: the UE6 stand-ins and the follow camera).

The values come from Saved/uefn_level_dump.json (read from the UEFN level's entity packages loaded in UE6) and, for the
array fields the dump leaves out (StagePrefabs, missions), from the UEFN level editor's pushed files.

Run from the editor:  from slime_cube_tools import compose_game; compose_game.run()
"""
import json
import os

import unreal

from slime_cube_tools import scene_graph

LEVEL = "/SlimeCube/Maps/L_Play"
UEFN_ROOT = "/4b044dc2-a31e-48ea-9b13-b56cdc277d5c/"
VERSE = "/SlimeCube/_Verse.VerseCode-"
PROJECT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))
DUMP = os.path.join(PROJECT, "Saved", "uefn_level_dump.json")
# The UEFN level editor's pushed files (<UEFN project>/LevelEditor/maps/.pushed): SLIMECUBE_UEFN_PUSHED, or found next
# to the UEFN VerseCode given by SLIMECUBE_UEFN_VERSECODE (<UEFN project>/Content/VerseCode)
PUSHED = os.environ.get("SLIMECUBE_UEFN_PUSHED") or os.path.join(
    os.path.dirname(os.path.dirname(os.path.normpath(os.environ.get("SLIMECUBE_UEFN_VERSECODE", ".")))),
    "LevelEditor", "maps", ".pushed")

# top-level prefab instances: entity name -> (prefab path, dump key prefix)
PREFABS = {
    "Game": "/SlimeCube/VersePrefab/Game/PF_Game",
    "Lobby": "/SlimeCube/VersePrefab/Game/PF_Lobby",
    "Result": "/SlimeCube/VersePrefab/Game/PF_Result",
    "Loadout": "/SlimeCube/VersePrefab/Game/PF_Loadout",
    "Map3D": "/SlimeCube/VersePrefab/Game/PF_Map3D",
}
# component fields copied from the dump onto the prefab instances (the rest keep the prefab's values)
COPY_FIELDS = {"Game", "Lobby", "Loadout", "Map3D"}
# values the UE6 edition sets differently from the UEFN level
UE6_VALUES = {
    "Game": {
        # load the saved records 0.1 s after a player joins (1 s let the map select open before them, showing "No Record")
        "/SlimeCube/_Verse.VerseCode-Impl-SaveSystem-save_record_sync_component": {"checkSeconds": 0.1},
    },
}
BOOT_COMPONENT ="/SlimeCube/_Verse.VerseCode-UE6Play-ue6_boot_component"
# top-level entities that are only an entity with one component (name -> component class)
PLAIN_ROOTS = {
    "Lighting": "/SlimeCube/_Verse.VerseCode-Impl-LightingSystem-lighting_component",
}


def _sg():
    return unreal.get_editor_subsystem(unreal.SceneGraphEditorSubsystem)


def _remap(value):
    if isinstance(value, dict):
        return {k: _remap(v) for k, v in value.items()}
    if isinstance(value, list):
        return [_remap(v) for v in value]
    if isinstance(value, str) and value.startswith(UEFN_ROOT):
        return "/SlimeCube/" + value[len(UEFN_ROOT):]
    return value


def _transform(t):
    tr = t["translation"]
    # Verse forward/left/up -> UE X / -Y / Z
    return unreal.Transform(unreal.Vector(float(tr["forward"]), -float(tr["left"]), float(tr["up"])),
                            unreal.Rotator(pitch=0.0, yaw=0.0, roll=0.0), unreal.Vector(1.0, 1.0, 1.0))


def _top_level():
    out = {}
    for i in _sg().list_entities(None, "", None, False, 500).get_editor_property("entities"):
        e = i.get_editor_property("entity")
        out[e.get_name()] = e
    return out


def _component(entity, class_path):
    for c in scene_graph.components_of(entity):
        if c.get_class().get_path_name() == class_path:
            return c
    cls = unreal.load_object(None, class_path)
    if cls is None:
        raise RuntimeError("class not found: %s" % class_path)
    return _sg().add_component(entity, cls).get_editor_property("component")


def _set(component, values, failed):
    values = {k: v for k, v in values.items() if v is not None}
    if not values:
        return
    if scene_graph.object_tools().call_method("SetProperties", (component, json.dumps(values))):
        return
    for k, v in values.items():
        if not scene_graph.object_tools().call_method("SetProperties", (component, json.dumps({k: v}))):
            failed.append("%s.%s" % (component.get_class().get_name().split("-")[-1], k))


def _dump_entry(dump, prefix):
    for k, v in dump.items():
        if k.split("_fikj")[0].rstrip("_") == prefix:
            return v
    return None


def _create(name, cls, transform):
    made = _sg().create_entity(cls, transform, name, None).get_editor_property("entity")
    return made


def run(clear=True):
    dump = _remap(json.load(open(DUMP, encoding="utf-8")))
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(LEVEL)
    report = {"made": [], "failed": [], "removed": []}
    existing = _top_level()
    if clear:
        for n, e in existing.items():
            _sg().delete_entity(e)
            report["removed"].append(n)

    # UE6 boot (stand-ins + follow camera)
    boot = _create("UE6Boot", unreal.load_object(None, "/EntityFramework/_Verse/VNI/Entity.entity"),
                   unreal.Transform(unreal.Vector(-2000.0, 1500.0, 0.0), unreal.Rotator(0.0, 0.0, 0.0), unreal.Vector(1.0, 1.0, 1.0)))
    _component(boot, BOOT_COMPONENT)
    report["made"].append("UE6Boot")

    # Game / Lobby / Result / Loadout / Map3D
    for name, prefab_path in PREFABS.items():
        entry = _dump_entry(dump, name)
        prefab = unreal.load_asset(prefab_path)
        cls = _sg().get_prefab(prefab).get_editor_property("generated_class")
        tc = next(v for k, v in entry["components"].items() if k.endswith("transform_component"))
        e = _create(name, cls, _transform(tc["localTransform"]))
        if name in COPY_FIELDS:
            for cpath, values in entry["components"].items():
                if cpath.endswith("transform_component"):
                    continue
                _set(_component(e, cpath), values, report["failed"])
        for cpath, values in UE6_VALUES.get(name, {}).items():
            _set(_component(e, cpath), values, report["failed"])
        report["made"].append(name)

    # plain top-level entities with one component (UEFN: Lighting drove the Day Sequence devices; UE6: the glue's lighting)
    for name, cpath in PLAIN_ROOTS.items():
        entry = _dump_entry(dump, name)
        tc = next(v for k, v in entry["components"].items() if k.endswith("transform_component")) if entry else None
        e = _create(name, unreal.load_object(None, "/EntityFramework/_Verse/VNI/Entity.entity"),
                    _transform(tc["localTransform"]) if tc else unreal.Transform(unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator(0.0, 0.0, 0.0), unreal.Vector(1.0, 1.0, 1.0)))
        _component(e, cpath)
        report["made"].append(name)

    # Course_Map_<id> roots
    entity_cls = unreal.load_object(None, "/EntityFramework/_Verse/VNI/Entity.entity")
    for key, entry in sorted(dump.items()):
        if not key.startswith("Course_Map_"):
            continue
        map_id = key[len("Course_Map_"):].split("__")[0]
        tc = next(v for k, v in entry["components"].items() if k.endswith("transform_component"))
        root = _create("Course_Map_" + map_id, entity_cls, _transform(tc["localTransform"]))
        pushed = os.path.join(PUSHED, map_id + ".json")
        arrays = {}
        if os.path.isfile(pushed):
            comps = json.load(open(pushed, encoding="utf-8"))["entities"]["Course_Map_" + map_id]["components"]
            for cpath, values in comps.items():
                if cpath.endswith("course_map_component"):
                    arrays = {"stagePrefabs": _remap(values.get("StagePrefabs", [])),
                              "missionIds": values.get("MissionIds", []),
                              "missionKinds": values.get("MissionKinds", []),
                              "missionValues": [float(x) for x in values.get("MissionValues", [])],
                              "defaultEffects": _remap(values.get("DefaultEffects", []))}
        if not arrays.get("stagePrefabs"):
            arrays["stagePrefabs"] = [{"refPath": "/SlimeCube/VersePrefab/Map/PF_Map_%s.PF_Map_%s_C" % (map_id, map_id)}]
        for cpath, values in entry["components"].items():
            if cpath.endswith("transform_component"):
                continue
            c = _component(root, cpath)
            vals = dict(values)
            if cpath.endswith("course_map_component"):
                vals.update(arrays)
            _set(c, vals, report["failed"])
        report["made"].append(root.get_name())

    report["saved"] = bool(unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level())
    return report
