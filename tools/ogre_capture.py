#!/usr/bin/env python3
"""V01: capture runner for the OGRE validation phase.

Runs game screenshot cases on the legacy build (build/fpsgame), the OGRE build (build/fpsgame-ogre) or both, with the
game's own command-line flags passed through unchanged (A03). Writes a manifest (manifest.json and manifest.md) that
links every image and log, and exits 1 if any case failed.

Cases come from the A07 manifest (docs/ogre/A07-capture-manifest.md, 108 cases: layout x time x weather, seed 1,
centre placement, yaw 0.6, pitch 0, 240 frames, --perf) or from a JSON file:

    [{"id": "hurt-day", "flags": ["--layout", "0", "--hurt", "60"]}, ...]

Every flag is checked before anything runs: it must be one the game accepts (read from src/platform/GameLaunch.cpp,
with the number of values it takes), so a typo fails the run instead of silently capturing the wrong scene.

A case fails when the process exits non-zero, times out, prints no "saved" line, leaves no PNG, or leaves a PNG of the
wrong size (--size, default 2400x1600: the A06 Retina target).

Examples:
    tools/ogre_capture.py --out build/v01 --cases layout0-compound-day-clear --backend both
    tools/ogre_capture.py --out build/v03 --match 'layout1-*' --backend ogre --fixed-step
    tools/ogre_capture.py --list
    tools/ogre_capture.py --self-test
"""
import argparse
import fnmatch
import hashlib
import json
import pathlib
import re
import struct
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
LAUNCH = ROOT / "src" / "platform" / "GameLaunch.cpp"
A07 = ROOT / "docs" / "ogre" / "A07-capture-manifest.md"
BINARIES = {"legacy": ROOT / "build" / "fpsgame", "ogre": ROOT / "build" / "fpsgame-ogre"}
# Flags the runner sets itself: a case may not.
RESERVED = {"--screenshot"}
# A07's fixed camera and timing (A06).
A07_FLAGS = ["--seed", "1", "--center", "--yaw", "0.6", "--pitch", "0", "--frames", "240", "--perf"]


def game_flags(source=LAUNCH):
    """{flag: number of values} as GameLaunch::parse reads them."""
    text = source.read_text()
    flags = {}
    for m in re.finditer(r'std::strcmp\(argv\[i\], "(--[a-z0-9-]+)"\) == 0(?: && i \+ (\d+) < argc)?', text):
        flags[m.group(1)] = int(m.group(2) or 0)
    return flags


def check_flags(flags, known):
    """Raises ValueError for an unknown flag, a reserved one, or a flag short of values."""
    i = 0
    while i < len(flags):
        flag = flags[i]
        if not flag.startswith("--"):
            raise ValueError(f"expected a flag, got {flag!r}")
        if flag in RESERVED:
            raise ValueError(f"{flag} is set by the runner")
        if flag not in known:
            raise ValueError(f"unknown game flag {flag}")
        n = known[flag]
        values = flags[i + 1:i + 1 + n]
        if len(values) < n or any(v.startswith("--") and not re.match(r"--?\d", v) for v in values):
            raise ValueError(f"{flag} takes {n} value(s)")
        i += 1 + n


def a07_cases(path=A07):
    cases = []
    for m in re.finditer(r"^\| `([^`]+)` \| (\d+) \| (\d+) \| (\d+) \|", path.read_text(), re.M):
        case_id, layout, time_id, weather = m.groups()
        cases.append({"id": case_id,
                      "flags": ["--layout", layout] + A07_FLAGS[:2] + A07_FLAGS[2:] + ["--time", time_id,
                                                                                       "--weather", weather]})
    return cases


def png_size(path):
    with open(path, "rb") as f:
        head = f.read(24)
    if len(head) < 24 or head[:8] != b"\x89PNG\r\n\x1a\n":
        return None
    return struct.unpack(">II", head[16:24])


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def run_case(case, backend, out, size, timeout, extra):
    folder = out / case["id"] / backend
    folder.mkdir(parents=True, exist_ok=True)
    image, log = folder / "frame.png", folder / "run.log"
    if image.exists():
        image.unlink()
    cmd = [str(BINARIES[backend]), "--screenshot", str(image)] + case["flags"] + extra
    started = time.monotonic()
    result = {"case": case["id"], "backend": backend, "command": cmd, "image": str(image.relative_to(out)),
              "log": str(log.relative_to(out)), "ok": False}
    try:
        with open(log, "w") as f:
            proc = subprocess.run(cmd, cwd=ROOT, stdout=f, stderr=subprocess.STDOUT, timeout=timeout)
        result["exit"] = proc.returncode
    except subprocess.TimeoutExpired:
        result["exit"] = None
        result["error"] = f"timed out after {timeout} s"
    except OSError as e:
        result["exit"] = None
        result["error"] = str(e)
    result["seconds"] = round(time.monotonic() - started, 1)
    text = log.read_text(errors="replace") if log.exists() else ""
    saved = re.search(r"saved|Saved", text) is not None
    perf = re.search(r"GPU frame ms: median ([0-9.]+)", text)
    if perf:
        result["gpu_median_ms"] = float(perf.group(1))
    if "error" in result:
        pass
    elif result["exit"] != 0:
        result["error"] = f"exit status {result['exit']}"
    elif not image.exists():
        result["error"] = "no image written"
    elif not saved:
        result["error"] = "the game did not report a saved frame"
    else:
        got = png_size(image)
        if got is None:
            result["error"] = "not a PNG"
        elif size and got != size:
            result["error"] = f"image is {got[0]}x{got[1]}, expected {size[0]}x{size[1]}"
        else:
            result["ok"] = True
            result["size"] = list(got)
            result["sha256"] = sha256(image)
    return result


def write_manifest(out, results, meta):
    (out / "manifest.json").write_text(json.dumps({"meta": meta, "results": results}, indent=2) + "\n")
    lines = [f"# Capture run · {meta['started']}", "",
             f"Revision `{meta['revision']}`, backends {', '.join(meta['backends'])}, {len(results)} runs, "
             f"{sum(not r['ok'] for r in results)} failed.", "",
             "| Case | Backend | Result | Image | Log | Size | GPU median ms | Seconds |",
             "| --- | --- | --- | --- | --- | --- | ---: | ---: |"]
    for r in results:
        status = "ok" if r["ok"] else "FAIL: " + r.get("error", "?")
        img = f"[frame.png]({r['image']})" if r["ok"] else "—"
        size = "x".join(map(str, r.get("size", []))) or "—"
        lines.append(f"| `{r['case']}` | {r['backend']} | {status} | {img} | [run.log]({r['log']}) | {size} | "
                     f"{r.get('gpu_median_ms', '—')} | {r['seconds']} |")
    (out / "manifest.md").write_text("\n".join(lines) + "\n")


def self_test():
    known = game_flags()
    a03 = ["--screenshot", "--frames", "--perf", "--layout", "--seed", "--time", "--weather", "--classic", "--menu",
           "--tab", "--rail-menu", "--settings", "--pack", "--stairs", "--floor", "--outside", "--car", "--truck",
           "--center", "--pos", "--yaw", "--pitch", "--frame-enemy", "--third-person", "--orbit", "--crouch",
           "--air", "--darken", "--shatter", "--primary", "--secondary", "--weapon", "--utils", "--throw",
           "--grenade", "--smoke", "--fit-suppressor", "--attach", "--skin", "--mount", "--uniform", "--helmet",
           "--gloves", "--nvg", "--money", "--nvg-on", "--lens", "--holster", "--aim", "--fire", "--reload",
           "--inspect", "--melee", "--melee-ready", "--kill", "--blast", "--heli"]
    missing = [f for f in a03 if f not in known]
    assert not missing, f"A03 flags the game no longer reads: {missing}"
    assert known["--attach"] == 7 and known["--pos"] == 2 and known["--mount"] == 3 and known["--aim"] == 0
    check_flags(["--layout", "3", "--pos", "100", "-20", "--aim", "--yaw", "-0.5"], known)
    for bad, why in ((["--layuot", "3"], "unknown"), (["--pos", "100"], "value"), (["--screenshot", "x"], "runner"),
                     (["--attach", "1", "2"], "value")):
        try:
            check_flags(bad, known)
        except ValueError as e:
            assert why in str(e), (bad, e)
        else:
            raise AssertionError(f"accepted {bad}")
    cases = a07_cases()
    assert len(cases) == 108 and len({c["id"] for c in cases}) == 108
    for c in cases:
        check_flags(c["flags"], known)
    assert cases[0]["flags"][:2] == ["--layout", "0"] and "--perf" in cases[0]["flags"]
    print(f"self-test passed: {len(known)} game flags, all A03 flags present, 108 A07 cases valid")
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", type=pathlib.Path, help="output folder (images, logs, manifest)")
    ap.add_argument("--cases", help="comma-separated case ids")
    ap.add_argument("--match", help="glob over case ids, e.g. 'layout1-*'")
    ap.add_argument("--case-file", type=pathlib.Path, help="JSON list of {id, flags} instead of A07's cases")
    ap.add_argument("--backend", choices=["legacy", "ogre", "both"], default="ogre")
    ap.add_argument("--size", default="2400x1600", help="expected PNG size, or 'any'")
    ap.add_argument("--timeout", type=float, default=300)
    ap.add_argument("--fixed-step", action="store_true", help="add --fixed-step to every case (A12)")
    ap.add_argument("--list", action="store_true", help="print the selected cases and their commands, run nothing")
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args()
    if args.self_test:
        return self_test()
    known = game_flags()
    cases = json.loads(args.case_file.read_text()) if args.case_file else a07_cases()
    if args.cases:
        wanted = args.cases.split(",")
        unknown = [w for w in wanted if w not in {c["id"] for c in cases}]
        if unknown:
            print(f"unknown case id(s): {', '.join(unknown)}", file=sys.stderr)
            return 2
        cases = [c for c in cases if c["id"] in wanted]
    if args.match:
        cases = [c for c in cases if fnmatch.fnmatch(c["id"], args.match)]
    extra = ["--fixed-step"] if args.fixed_step else []
    for c in cases:
        try:
            check_flags(c["flags"] + extra, known)
        except ValueError as e:
            print(f"case {c['id']}: {e}", file=sys.stderr)
            return 2
    backends = ["legacy", "ogre"] if args.backend == "both" else [args.backend]
    if args.list:
        for c in cases:
            for b in backends:
                print(c["id"], b, " ".join([str(BINARIES[b].relative_to(ROOT)), "--screenshot", "<out>"] + c["flags"] + extra))
        return 0
    if not args.out:
        print("--out is required", file=sys.stderr)
        return 2
    if not cases:
        print("no cases selected", file=sys.stderr)
        return 2
    for b in backends:
        if not BINARIES[b].exists():
            print(f"missing {BINARIES[b]} (build it first)", file=sys.stderr)
            return 2
    size = None if args.size == "any" else tuple(int(v) for v in args.size.split("x"))
    # Game subprocesses run from the repository even when the caller is elsewhere.
    args.out = args.out.resolve()
    args.out.mkdir(parents=True, exist_ok=True)
    rev = subprocess.run(["git", "rev-parse", "--short", "HEAD"], cwd=ROOT, capture_output=True, text=True).stdout.strip()
    dirty = subprocess.run(["git", "status", "--porcelain", "--untracked-files=no"], cwd=ROOT, capture_output=True,
                           text=True).stdout.strip()
    meta = {"started": time.strftime("%Y-%m-%d %H:%M:%S"), "revision": rev + ("+dirty" if dirty else ""),
            "backends": backends, "size": args.size, "extra_flags": extra}
    results = []
    for c in cases:
        for b in backends:
            r = run_case(c, b, args.out, size, args.timeout, extra)
            results.append(r)
            print(f"{'ok  ' if r['ok'] else 'FAIL'} {c['id']} [{b}] {r.get('error', '')}".rstrip(), flush=True)
            write_manifest(args.out, results, meta)
    failed = sum(not r["ok"] for r in results)
    print(f"{len(results) - failed} of {len(results)} runs ok; manifest {args.out / 'manifest.md'}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
