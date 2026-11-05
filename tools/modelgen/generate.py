#!/usr/bin/env python3
"""Builds game models from the scripts in tools/modelgen/assets/<group>/<name>.py.

    tools/modelgen/run.sh                 every asset
    tools/modelgen/run.sh m4a1 acog       only these (by script name)
    tools/modelgen/run.sh --list          what exists

Each script defines build() -> mg.Asset. Output goes where the asset says (assets/models/...), relative to the repo.
"""

import importlib.util
import os
import sys
import time
import traceback

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)


def scripts():
    out = []
    root = os.path.join(HERE, "assets")
    for group in sorted(os.listdir(root)):
        gdir = os.path.join(root, group)
        if not os.path.isdir(gdir):
            continue
        for f in sorted(os.listdir(gdir)):
            if f.endswith(".py") and not f.startswith("_"):
                out.append((group, f[:-3], os.path.join(gdir, f)))
    return out


def main(argv):
    all_scripts = scripts()
    if "--list" in argv:
        for g, n, _ in all_scripts:
            print(f"{g}/{n}")
        return 0
    want = [a for a in argv if not a.startswith("-")]
    chosen = [s for s in all_scripts if not want or s[1] in want or f"{s[0]}/{s[1]}" in want or s[0] in want]
    if want and not chosen:
        print("no such asset:", " ".join(want))
        return 1
    os.chdir(REPO)
    failed = 0
    for group, name, path in chosen:
        t0 = time.time()
        try:
            spec = importlib.util.spec_from_file_location(f"asset_{group}_{name}", path)
            mod = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(mod)
            asset = mod.build()
            rep = asset.write()
            parts = ", ".join(f"{k} {v}" for k, v in rep["parts"].items())
            print(f"{group}/{name}: {asset.out_dir}  [{parts}]  {time.time() - t0:.1f}s")
        except Exception:
            failed += 1
            print(f"{group}/{name}: FAILED")
            traceback.print_exc()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
