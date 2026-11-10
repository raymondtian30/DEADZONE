"""Compile-check every GLSL shader embedded in the sources (no display needed).

usage: python3 tools/check_shaders.py        (needs glslangValidator: brew install glslang)

Finds `const char* kNameVs/kNameFs = R"(...)";` blocks in src/gfx/*.cpp, writes them out as .vert/.frag and runs
glslangValidator on each. Exit status 1 if any fails.
"""
import glob
import os
import re
import subprocess
import sys
import tempfile

pat = re.compile(r'const char\*\s+(k\w+)\s*=\s*R"\((.*?)\)";', re.S)
failed = 0
with tempfile.TemporaryDirectory() as d:
    for src in sorted(glob.glob("src/gfx/*.cpp")):
        text = open(src).read()
        for name, body in pat.findall(text):
            if "#version" not in body:
                continue
            stage = "vert" if name.endswith("Vs") else "frag"
            path = os.path.join(d, name + "." + stage)
            open(path, "w").write(body)
            r = subprocess.run(["glslangValidator", path], capture_output=True, text=True)
            ok = r.returncode == 0
            failed += not ok
            print(("ok    " if ok else "FAIL  ") + src + ": " + name)
            if not ok:
                print(r.stdout + r.stderr)
sys.exit(1 if failed else 0)
