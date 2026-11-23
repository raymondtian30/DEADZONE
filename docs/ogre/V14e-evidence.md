# V14e · Evidence the release reviews asked for

## Test targets not run in V05

| Target | Result |
| --- | --- |
| `make ogre-ui-test` | 2 tests, 11 checks, 0 failures |
| `make ogre-input-test` | mouse capture, delta, buttons, shift overlap and focus reset passed |
| `make ogre-images-test` | RGBA corners, alpha, row order, asset decode and failure paths passed |
| `make ogre-audio-test` | ran to the end (the production simulation on the hardware device; not listened to) |
| `make ogre-canvas-test` | **failed first, then passed after updating the check for V04a**: its translucent-triangle pixel expected the old linear-light blend (196, 77, 87); the Canvas now gives legacy's display-space blend (172, 54, 60, computed from the background in the check). Its text check had undone an sRGB encode to compare glyph coverage; without it the native and 1x text now match the legacy reference raster exactly (0.000 % coverage difference). `tests/check_ogre_canvas.py` updated. |

## Canvas evidence after V04a

Re-captured on both renderers with `--fixed-step` (layout 0, seed 1, A06 camera): the flashbang mid-fade
(150 frames) 0.993 of legacy's luma (F05d had 1.029 with the linear Canvas) and late (300) 0.969; hurt (`--hurt 60`)
0.969; night 0.988; none flagged, edges 0.975–0.981. [Side by side](V14e-canvas-evidence.jpg). `--hud` and
`--hud-recovery` exit 0.

## P6: first launch with an empty cache

The packaged app, started from `/tmp` with `--screenshot --frames 1` (whole process: OGRE start-up, level
generation, the first frame, exit), after deleting its Metal shader cache
(`$(getconf DARWIN_USER_CACHE_DIR)/com.deadzone.fpsgame`) and `~/Library/Caches/DEADZONE`: **3.58 s cold**, 1.54 s
and 1.55 s warm. The cold launch spends about 2 s compiling shaders. S26's P6 (first frame within 1 s with an empty
cache) is **not met**; even warm the whole run takes 1.5 s, most of it level generation. Options for the owner:
accept, or add OGRE's HLMS disk cache and a Metal binary archive (follow-up).

## A combat case

Layout 7 at night in a storm, an enemy in frame, an explosion, a 250-unit smoke cloud and firing (`--frame-enemy
--blast --smoke 250 --fire`), 240 frames, `--perf --fixed-step`, warmed frames without the capture frame:

| | median | p99 | worst |
| --- | ---: | ---: | ---: |
| OGRE (3 runs) | 20.53–20.55 ms | 21.97–23.47 ms | 23.0–37.5 ms |
| Legacy (2 runs) | 24.79–24.83 ms | 26.89–31.65 ms | 37.9–38.7 ms |

OGRE is faster than legacy (A10 P1 passes) but leaves 60 Hz under this load. Its "GPU frame ms" reads 41 ms
(median; 13–14 ms in the idle V07 cases), but that figure is the span from GPUStartTime to GPUEndTime of each
frame's command buffer, and Apple GPUs overlap successive frames, so it is not the frame's exclusive GPU cost (V14f:
it exceeds the 20.5 ms frame interval). It does show the GPU working much longer under smoke and effects; which side
limits the frame is not established. A release risk for the owner (A10 P2/P3 hold on the idle cases only).
