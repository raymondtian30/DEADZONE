# A01 native baseline environment

Snapshot taken 2026-11-17 at 16:51 Pacific on `ogre-migration`, starting commit
`02eff78f9762f06ce42ca52edb1f551cd0ac56c9`. The sole local edit at the
start was in `CLAUDE.md`.

| Item | Observed value |
| --- | --- |
| Host | Mac15,12, Apple M3, arm64, 8 logical CPUs, 8 GiB memory |
| OS | macOS 26.6.2 (25G83) |
| GPU | Apple M3, 8 GPU cores, Metal 4 support reported by System Profiler |
| Display access | CoreGraphics returned success and one active, online main display. The built-in panel is 2560 × 1664 Retina with a 1470 × 956 display mode at 60 Hz. |
| Toolchain | Apple Command Line Tools, macOS SDK 26.5, GNU Make 3.81 |
| Native C++ compiler | `c++` resolves to Apple clang 21.0.0 (clang-2100.1.1.101), target `arm64-apple-darwin25.6.0` |
| Native libraries | Homebrew raylib 6.2, static `libraylib.a`. Linked frameworks are OpenGL, Cocoa, IOKit, CoreVideo, QuartzCore, CoreAudio and AudioToolbox. |
| Effective compile flags | `-Isrc -I<RAYLIB_PREFIX>/include -O2 -std=c++17 -Wall -Wextra -MMD -MP`, where `<RAYLIB_PREFIX>` is the output of `brew --prefix raylib`. |

## Reproduce the observations

Run these from the repository root on the baseline Mac. The Make dry runs print
the native compile and link commands. The display checks describe the current
session and should be repeated when collecting game captures.

```sh
git rev-parse HEAD
git status --short --branch
sw_vers
uname -sm
sysctl -n machdep.cpu.brand_string hw.memsize hw.logicalcpu hw.model
system_profiler SPDisplaysDataType
xcode-select -p
xcrun --show-sdk-version
c++ --version
make --version
brew list --versions raylib
brew --prefix raylib
make -Bn build/obj/main.o | tail -1
make -Bn build/fpsgame | tail -1
```

Query active displays from the process that will run future captures:

```sh
python3 - <<'PY'
import ctypes as c
cg = c.CDLL('/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics')
ids = (c.c_uint32 * 16)()
count = c.c_uint32()
result = cg.CGGetActiveDisplayList(len(ids), ids, c.byref(count))
print("result", result, "active displays", count.value)
for display in ids[:count.value]:
    print("online", bool(cg.CGDisplayIsOnline(display)),
          "main", bool(cg.CGDisplayIsMain(display)))
PY
```

A01 verified environment discovery. Game-window rendering, screenshot capture,
frame times and OGRE runtime support require their own plan blocks.
