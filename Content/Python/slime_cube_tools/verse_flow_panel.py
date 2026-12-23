"""Bridge between the Verse Flow tab (C++ Slate, SlimeCubeEditor module) and verse_flow (read-only analysis of the
project's Verse code). Results go back as JSON through SlimeCubeEditorLibrary.set_panel_result."""
import json
import os
import traceback

import unreal

from slime_cube_tools import verse_flow as vf


_ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "Plugins", "SlimeCube", "Content"))


def _absolute(value):
    """verse_flow reports files relative to the content folder; the tab opens them, so make them full paths."""
    if isinstance(value, dict):
        return {k: (os.path.join(_ROOT, v) if k == "file" and isinstance(v, str) and v else _absolute(v)) for k, v in value.items()}
    if isinstance(value, list):
        return [_absolute(v) for v in value]
    return value


def _op(op, a):
    if op == "classes":
        items = vf.list_classes(a.get("filter", ""))
        if a.get("components_only"):
            items = [c for c in items if c.get("is_component")]
        return {"classes": items}
    if op == "functions":
        return {"functions": vf.list_functions(a["class"])}
    if op == "flow":
        out = {"flow": vf.flow(a["class"], a["function"], int(a.get("depth", 2)))}
        if hasattr(vf, "dependencies"):
            out["deps"] = vf.dependencies(a["class"], a["function"])
        return out
    raise ValueError("unknown action %s" % op)


def call(op, args_json):
    try:
        out = _absolute(_op(op, json.loads(args_json or "{}")))
    except Exception:
        unreal.log_error(traceback.format_exc())
        out = {"error": traceback.format_exc().strip().splitlines()[-1]}
    unreal.SlimeCubeEditorLibrary.set_panel_result(json.dumps(out, ensure_ascii=False))
    return out
