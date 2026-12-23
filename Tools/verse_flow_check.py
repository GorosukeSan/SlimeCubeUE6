"""Offline check for Content/Python/slime_cube_tools/verse_flow.py (plain Python, no Unreal).

    python Tools/verse_flow_check.py [ClassName.Method ...]

Loads the module by path, lists all classes/functions, builds the flow of every
method (depth 2) to make sure nothing raises, verifies that nesting follows the
source indentation, and prints a few sample trees.
"""

import importlib.util
import json
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
MODULE = os.path.join(HERE, "..", "Content", "Python", "slime_cube_tools", "verse_flow.py")

spec = importlib.util.spec_from_file_location("verse_flow", MODULE)
vf = importlib.util.module_from_spec(spec)
spec.loader.exec_module(vf)

_lines = {}


def indent_of(rel, line):
    path = os.path.join(vf.DEFAULT_ROOT, rel)
    if path not in _lines:
        with open(path, encoding="utf-8-sig", errors="replace") as fh:
            _lines[path] = fh.read().replace("\t", "    ").split("\n")
    raw = _lines[path][line - 1]
    return len(raw) - len(raw.lstrip(" "))


def check_nesting(node, problems, path=""):
    """Children of a block (same file, not an expanded call) must sit deeper than their parent."""
    expanded = node["kind"] in ("call", "await") or "target" in node
    for child in node.get("children") or []:
        if not expanded and child["file"] == node["file"] and child["line"] != node["line"] \
                and node["kind"] != "function":
            if indent_of(child["file"], child["line"]) <= indent_of(node["file"], node["line"]):
                problems.append("%s L%d under L%d" % (child["file"], child["line"], node["line"]))
        check_nesting(child, problems)


def count(node, kinds):
    kinds[node["kind"]] = kinds.get(node["kind"], 0) + 1
    for child in node.get("children") or []:
        count(child, kinds)


def main(argv):
    quick = "--quick" in argv  # skip dependencies() over every method (it scans all callers)
    argv = [a for a in argv if a != "--quick"]
    t0 = time.time()
    classes = vf.list_classes()
    t1 = time.time()
    comps = [c for c in classes if c["is_component"]]
    print("classes: %d (components %d) in %.2fs" % (len(classes), len(comps), t1 - t0))
    total, kinds, problems = 0, {}, []
    for c in classes:
        for f in vf.list_functions(c["name"]):
            root = vf.flow(c["name"], f["name"], depth=2)
            json.dumps(root)
            if root.get("error"):
                problems.append("error %s.%s: %s" % (c["name"], f["name"], root["error"]))
            count(root, kinds)
            check_nesting(root, problems)
            total += 1
            if not quick and total % 10 == 0:  # every 10th method (called_by scans everything)
                deps = vf.dependencies(c["name"], f["name"])
                json.dumps(deps)
                if deps.get("error"):
                    problems.append("deps error %s.%s: %s" % (c["name"], f["name"], deps["error"]))
    print("functions: %d flows built in %.2fs (cached list_classes: %.3fs)" % (
        total, time.time() - t1, (lambda s: (vf.list_classes(), time.time() - s)[1])(time.time())))
    print("node kinds:", json.dumps(kinds, sort_keys=True))
    print("problems: %d" % len(problems))
    for p in problems[:20]:
        print("  ", p)
    print("search('race:') hits: %d" % len(vf.search("race:")))

    picks = argv or ["flow_game_component.RunPlayer", "flow_item_use_component.?case",
                     "flow_sound_component.?case", "character_swing_component.Shoot",
                     "?race", "?sync"]
    shown = set()
    for pick in picks:
        cls, _, fn = pick.partition(".") if "." in pick else ("", "", pick)
        if fn.startswith("?"):  # first method (in this class, or anywhere) using that construct
            word = fn[1:]
            hits = [h for h in vf.search(word + " (" if word == "case" else word + ":")
                    if (h["class"] == cls if cls else "%s.%s" % (h["class"], h["function"]) not in shown)]
            if not hits:
                print("\n(no method with %s)" % word)
                continue
            cls, fn = hits[0]["class"], hits[0]["function"]
        shown.add("%s.%s" % (cls, fn))
        print("\n=== %s.%s ===" % (cls, fn))
        print(vf.format_tree(vf.flow(cls, fn, depth=1), data=True))
    print("\n=== dependencies(flow_game_component, StartFlow) ===")
    print(json.dumps(vf.dependencies("flow_game_component", "StartFlow"), indent=1))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
