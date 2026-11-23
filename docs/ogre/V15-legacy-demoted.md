# V15 · Legacy rendering demoted, not removed

The plan's V15 removes legacy rendering. The owner chose (2026-11-23) a reversible step instead: **OGRE is the
default game on macOS; the legacy renderer stays buildable behind `--renderer legacy`** (and as the Linux renderer)
until the Linux OGRE build (#238) and the owner's play session (V14g) are done. Reasons: removing it now would leave
Linux without a playable renderer, drop `--classic`, and remove the baseline that every V-phase comparison uses.

## What changed

- `RendererSelection.h`: `prefersOgre` — on macOS an interactive launch of `build/fpsgame` with no renderer chosen
  hands over to `build/fpsgame-ogre` when it is built next to it. `--renderer`, `--classic`, `--screenshot` (captures,
  baselines, `tools/ogre_capture.py --backend legacy`) and `DEADZONE_RENDERER=legacy` stay on legacy, which also
  prevents the `--classic` hand-back from bouncing. Linux: always legacy. Headless test
  `legacy_launch_prefers_the_metal_build_on_macos`.
- `run.sh`: on macOS with `OGRE_SOURCE` and `OGRE_BUILD` set, runs the Metal build; `--renderer legacy` sets
  `DEADZONE_RENDERER=legacy`.
- `README.md`: the renderer paragraph.

## What still needs legacy code (inventory for the full removal later)

From the V13 architecture review: the legacy executable (`src/main.cpp`, `RENDER_SRCS`: `World3D.cpp`,
`Canvas.cpp`, `LensPass.cpp`, the CPU raycaster in `Game`), `build/uitests` and `build/soundtests` (link raylib,
part of `make test`), `ogre-canvas-test` (legacy Canvas as reference), the mesh-manifest gate's flags, the three
legacy viewers (their OGRE ports exist, V08), `--classic`. Before a full removal: split `GameScene.cpp` (the OGRE
link relies on `-dead_strip`), move the seam types out of `World3D.h`, drop the dual `Canvas` layout, freeze
reference PNGs for the Canvas test, and move the menu/sound tests off raylib.

## Checks

`make` and `make ogre` build; legacy `--screenshot` still runs the legacy renderer; the new headless test passes
(6 checks). `make test` passed 485 game, 14 UI and 3 sound tests with zero failures. The forward/reverse and pinned mesh manifests matched.
