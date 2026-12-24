"""Small helpers around the editor's Scene Graph tools: prefabs, their entities and the values of their components."""
import json
import math

import unreal


class LevelEditorError(RuntimeError):
    """Something the person using the level editor can read and act on."""


def subsystem():
    return unreal.get_editor_subsystem(unreal.SceneGraphEditorSubsystem)


def object_tools():
    return unreal.ObjectToolset.get_default_object()


def get_values(obj, names):
    return json.loads(object_tools().call_method("GetProperties", (obj, list(names))) or "{}")


def set_values(obj, values):
    if not object_tools().call_method("SetProperties", (obj, json.dumps(values))):
        raise LevelEditorError("could not set %s on %s" % (list(values), obj.get_name()))


def identity():
    # unreal.Transform() from Python is not a valid rotation (the engine asserts IsRotationNormalized)
    return unreal.Transform(unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator(pitch=0.0, yaw=0.0, roll=0.0), unreal.Vector(1.0, 1.0, 1.0))


def components_of(entity):
    return [c.get_editor_property("component") for c in subsystem().get_components(entity)]


def short_name(cls_name):
    return cls_name.split("-")[-1]


def transform_component_of(entity):
    for c in components_of(entity):
        if c.get_class().get_name() == "transform_component":
            return c
    raise LevelEditorError("%s has no transform_component" % entity.get_name())


def children_of(root):
    lst = subsystem().list_entities(root, "", None, False, 5000)
    return [i.get_editor_property("entity") for i in lst.get_editor_property("entities")]


def load_prefab(folder, prefix, name, create=False):
    package = "%s/%s%s" % (folder, prefix, name)
    if unreal.EditorAssetLibrary.does_asset_exist(package):
        return unreal.load_asset(package)
    if not create:
        raise LevelEditorError("no prefab %s" % package)
    return subsystem().create_prefab(folder, prefix + name, None).get_editor_property("prefab")


def root_of(prefab):
    return subsystem().get_prefab(prefab).get_editor_property("root_entity")


def yaw_of(quat):
    x, y, z, w = quat.get("x", 0), quat.get("y", 0), quat.get("z", 0), quat.get("w", 1)
    return math.degrees(math.atan2(2 * (w * z + x * y), 1 - 2 * (y * y + z * z)))
