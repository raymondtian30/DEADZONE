"""Compile-check every GLSL shader embedded in the sources (no display needed).

usage: python3 tools/check_shaders.py        (needs glslangValidator: brew install glslang)

Finds `const char* kNameVs/kNameFs = R"(...)";` blocks in src/gfx/*.cpp, and `const std::string kName = ...;` shaders
assembled from string pieces (literals, raw strings, std::to_string(...), tonemap::glsl() and other raw-string
constants), writes them out as .vert/.frag and runs glslangValidator on each. Exit status 1 if any fails.
"""
import glob
import os
import re
import subprocess
import sys
import tempfile

pat = re.compile(r'const char\*\s+(?:const\s+)?(k\w+)\s*=\s*R"\((.*?)\)";', re.S)
# A shader assembled at start-up: `const std::string kName = <piece> + <piece> ...;`
composed = re.compile(r'const std::string\s+(k\w+)\s*=\s*(.*?\)");', re.S)
piece = re.compile(r'\s*(?:\+\s*)?(R"\((.*?)\)"|std::string\("((?:[^"\\]|\\.)*)"\)|"((?:[^"\\]|\\.)*)"|std::to_string\([^)]*\)|tonemap::glsl\(\)|(k\w+))', re.S)


def tonemap_glsl():
    t = open("src/core/ToneMap.h").read()
    body = re.search(r'inline std::string glsl\(\) \{.*?R"\((.*?)\)";', t, re.S).group(1)
    return "#define TONE_KNEE 0.8" + body


def assemble(expr, raws):
    out, pos = [], 0
    while pos < len(expr):
        m = piece.match(expr, pos)
        if not m or m.end() == pos:
            if expr[pos:].strip():
                raise ValueError("cannot read shader piece: " + expr[pos:pos + 60])
            break
        tok = m.group(1)
        if m.group(2) is not None:
            out.append(m.group(2))
        elif m.group(3) is not None or m.group(4) is not None:
            out.append(bytes(m.group(3) if m.group(3) is not None else m.group(4), "utf-8").decode("unicode_escape"))
        elif tok.startswith("std::to_string"):
            out.append("16")   # (a count or size: any positive whole number compiles the same)
        elif tok == "tonemap::glsl()":
            out.append(tonemap_glsl())
        else:
            out.append(raws[m.group(5)])
        pos = m.end()
    return "".join(out)


failed = 0
with tempfile.TemporaryDirectory() as d:
    for src in sorted(glob.glob("src/gfx/*.cpp")):
        text = open(src).read()
        raws = dict(pat.findall(text))
        shaders = list(raws.items())
        for name, expr in composed.findall(text):
            try:
                shaders.append((name, assemble(expr, raws)))
            except (ValueError, KeyError) as e:
                failed += 1
                print("FAIL  " + src + ": " + name + " (" + str(e) + ")")
        for name, body in shaders:
            if "#version" not in body:
                continue
            stage = "vert" if name.endswith("Vs") else "frag"
            variants = [(name, body)]
            if "LEAF_PASS" in body:   # the leaf cards' program is the same source with LEAF_PASS defined
                nl = body.index("\n") + 1
                variants.append((name + "+LEAF_PASS", body[:nl] + "#define LEAF_PASS\n" + body[nl:]))
            for vname, vbody in variants:
                path = os.path.join(d, vname.replace("+", "_") + "." + stage)
                open(path, "w").write(vbody)
                r = subprocess.run(["glslangValidator", path], capture_output=True, text=True)
                ok = r.returncode == 0
                failed += not ok
                print(("ok    " if ok else "FAIL  ") + src + ": " + vname)
                if not ok:
                    print(r.stdout + r.stderr)
sys.exit(1 if failed else 0)
