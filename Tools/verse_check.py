"""Type-check the project's Verse (the game and the glue's native declarations) without opening the editor.

  python Tools/verse_check.py [--runtime <dir>]

--runtime (or the VERSE_RUNTIME environment variable) is a folder with packages.json and Engine/ that holds VerseCompilerCmd.exe
and the engine's .verse packages, as made by verse-standalone-kit (https://github.com/GorosukeSan/verse-standalone-kit).
Open the project in the editor once first: the editor writes the .vproject and the asset digests under Saved/VerseProject,
and this check uses them, so asset names (meshes, materials, prefabs) resolve too.

Exit code: 0 when everything compiles, 1 when there are errors.
"""
import argparse
import json
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# Test packages, and packages the public engine tree cannot build
SKIP_ENGINE = re.compile(r"Test|Benchmark|VerseCLR|VerseCmd|VerseInput|GridSampleGrass|PackedMesh", re.I)
# The editor's .vproject also lists the engine, as digests written for the language server, which do not compile.
# The project's own packages (code, native declarations, assets) are the ones with this role
OWN_ROLE = "Source"
MAX_LINES = 60


def load_engine_packages(runtime):
    """The engine's Verse packages in dependency order, as .vproject entries."""
    with open(os.path.join(runtime, "packages.json"), encoding="utf-8") as f:
        known = {p["name"]: p for p in json.load(f)}
    order = []

    def visit(name):
        if name in order or name not in known:
            return
        for dependency in known[name]["settings"].get("dependencyPackages", []):
            visit(dependency)
        order.append(name)

    for name in known:
        if not SKIP_ENGINE.search(name):
            visit(name)
    engine = os.path.join(runtime, "Engine")
    return [{"desc": {"name": n, "dirPath": os.path.join(engine, known[n]["dir"]), "settings": dict(known[n]["settings"])},
             "readOnly": True} for n in order]


def find_vproject():
    for folder, _, files in os.walk(os.path.join(ROOT, "Saved", "VerseProject")):
        for name in files:
            if name.endswith(".vproject"):
                return os.path.join(folder, name)
    sys.exit("No .vproject under Saved/VerseProject: open the project in the editor once (it writes one).")


def make_vproject(runtime, work):
    """The editor's .vproject with the engine digests replaced by the engine's real packages. Generated files go to work."""
    with open(find_vproject(), encoding="utf-8") as f:
        project = json.load(f)
    engine = load_engine_packages(runtime)
    engine_names = [p["desc"]["name"] for p in engine]
    own = [p for p in project["packages"] if p["desc"]["settings"].get("role") == OWN_ROLE]
    own_names = [p["desc"]["name"] for p in own]
    for package in own:
        settings = package["desc"]["settings"]
        dependencies = [d for d in settings.get("dependencyPackages", []) if d in own_names]
        settings["dependencyPackages"] = dependencies + engine_names
    for package in engine + own:
        settings = package["desc"]["settings"]
        if settings.get("vniDestDir"):
            settings["vniDestDir"] = os.path.join(work, "vni", package["desc"]["name"].replace("/", "_"))
    path = os.path.join(work, "check.vproject")
    with open(path, "w", encoding="utf-8") as f:
        json.dump({**project, "packages": engine + own}, f, indent=1)
    return path


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--runtime", default=os.environ.get("VERSE_RUNTIME", ""))
    runtime = parser.parse_args().runtime
    compiler = os.path.join(runtime, "Engine", "Binaries", "Win64", "VerseCompilerCmd.exe")
    if not (os.path.isfile(compiler) and os.path.isfile(os.path.join(runtime, "packages.json"))):
        sys.exit("Pass --runtime <dir> or set VERSE_RUNTIME (a folder with packages.json and Engine/Binaries/Win64/VerseCompilerCmd.exe)")
    with tempfile.TemporaryDirectory(prefix="scue6_") as work:
        run = subprocess.run([compiler, make_vproject(runtime, work)], capture_output=True, text=True, encoding="utf-8", errors="replace")
    text = run.stdout + run.stderr
    errors = [line for line in text.splitlines() if "Verse compiler error" in line]
    for line in errors[:MAX_LINES]:
        print(line[:400])
    if errors or run.returncode != 0:
        print(f"FAILED: {len(errors)} errors" if errors else "FAILED:\n" + text[-2000:])
        return 1
    print("OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
