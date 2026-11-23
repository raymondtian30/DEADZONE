# V05 · Full headless tests on the split target

The split target is `build/tests` (`TEST_TARGET` in the `Makefile`): the simulation, the mesh code and the miniaudio
objects (`HEADLESS_OBJS`) plus `tests/test_main.cpp`, linked without raylib or OGRE (R-phase split). It was rebuilt
from clean and run in full once.

## Commands

```sh
make -B -j10 build/tests > build/v05/build.log 2>&1
/usr/bin/time -l build/tests > build/v05/tests.log 2> build/v05/tests-time.txt
```

## Result

- Build: 42 objects compiled and linked, 0 errors, 37.6 s wall. 10 warnings, none new to the OGRE work (unused
  parameters in `GameWorld.cpp` and `SoldierModel.cpp`, unused variables and a C++20-extension capture in
  `tests/test_main.cpp`, one in the vendored `stb_vorbis.c`). [Build log](V05-build.log).
- Tests: **483 tests, 4610545 checks, 0 failures**, exit code 0. [Test log](V05-tests.log) (a copy of
  `build/v05/tests.log`).
- Time and memory: 785.0 s wall, 698.7 s user, 10.2 s system; maximum resident set 1.95 GB, peak memory footprint
  2.56 GB.

## Environment

| | |
| --- | --- |
| Revision | `c400ad769c185634eedd1b34015ffa8c8549d831` (branch `ogre-migration`) |
| Date | 2026-11-23 18:39 UTC |
| OS | macOS 26.6.2 (25G83) |
| Machine | Apple M3, 8 GiB |
| Compiler | Apple clang 21.0.0 (clang-2100.1.1.101) |
| Make | GNU Make 3.81 |
| Flags | `CXXFLAGS = -O2 -std=c++17 -Wall -Wextra -MMD -MP`, `CPPFLAGS = -Isrc` |
| Linked frameworks | CoreAudio, AudioToolbox, CoreFoundation, libc++, libSystem (`otool -L`) |

V06 inspects these results and the target's dependencies.
