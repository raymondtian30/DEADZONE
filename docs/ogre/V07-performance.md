# V07 · Performance against the accepted budgets

A10's budgets as accepted at S26 and rebased on A12's fixed-step baseline ([A12](A12-fixed-step-baseline.md)),
checked on the OGRE build with A12's method.

## Method

- **Host:** the A01/A12 Mac (Apple M3, 8 GiB, macOS 26.6.2), mains power, Low Power Mode off (`pmset -g`:
  `lowpowermode 0`), display kept awake (`caffeinate -d -i -s`).
- **Binary:** one frozen copy, `build/v07/fpsgame-ogre` (sha256 `30b0a175000537e9…`), built from `2b67c8f`.
- **Cases:** ten representative ones: the slowest A12 case of each layout and the fastest case overall.
- **Runs:** five interleaved rounds (odd rounds in order, even reversed), 3 s idle before each launch, the thermal
  state read before each (nominal every time), `/usr/bin/time -l` for memory. A12's arguments: seed 1, centre,
  yaw 0.6, 240 frames, `--perf --fixed-step`; 210 measured frames per run after 30 warm-up frames.
  [Script](V07-capture.sh), [per-case results](V07-cases.json).
- **Statistics as A12:** a case's frame time is the median of its five run medians; p99 and worst pool all 1,050
  frames. Every run had 210 samples and stayed at 2x world scale (`frames_at_1` 0).
- **The capture frame.** Frame 240 is the one the screenshot is read back from the GPU and written out: 39.7–52.9 ms
  on every run. It is a test-harness cost, not a play frame, so P4 and P5 are given without it as well.

## Budgets

| Budget | Limit (rebased) | Result | |
| --- | --- | --- | --- |
| P1 per case | A12 median + 5 % or + 1 ms | every case 16.59–16.63 ms, at or below its A12 median (16.56–23.38 ms) except the fastest, `layout1-warehouse-dusk-clear`, 16.63 vs 16.56 (limit 17.56) | pass |
| P2 median of case medians | ≤ 16.7 ms | 16.61 ms (the ten cases; vsync holds every case at the 60 Hz frame) | pass |
| P3 p95 of case medians | ≤ 20.0 ms | 16.63 ms | pass |
| P4 p99 per case | ≤ 33.3 ms | 17.5–18.7 ms (17.5–18.2 without the capture frame) | pass |
| P5 worst frame | ≤ 50 ms | 34.1 ms without the capture frame (`layout2-office-day-storm`, one frame); with it 52.9 ms (`layout5-estate-night-storm`) and 51.3 ms (`layout3-town-night-storm`) | pass, capture frame excluded |
| M1 peak footprint | ≤ 2.5 GB | 800–1,017 MB (A12 1,322–1,958 MB) | pass |
| M2 maximum resident set | ≤ 1.3 GB | 291–368 MB (A12 536–1,023 MB) | pass |
| M3 footprint after ten rebuilds | ≤ 5 % | median +3.8 % over five `--rebuild-check` runs (−7.7, −1.0, +3.8, +4.7, +8.6 %) | pass, noisy |

The OGRE frame is held at the display's 16.6 ms by vsync, so wall time no longer shows the work. GPU time per frame
(the OGRE build's own timer, median of five runs) is 12.9–14.3 ms, inside S26's measured 9.4–14.7 ms for the full
feature set.

M3: Items, Meshes, textures and GPU buffer pools come back exactly after ten rebuilds on every run; only the
process footprint moves, by up to ±8 % between runs and by ±50 MB between consecutive levels (Metal driver heaps).
No growth trend, so no leak; one run of five was over 5 %. P6 (first frame with an empty shader cache) is not part
of V07 (V12 covers clean startup).

## V07a · Repair: `--rebuild-check` counted the world without its sky

`--rebuild-check` failed every level with "Item/Mesh count mismatch". The F02a sky sphere (one Item, one Mesh, kept
for the world's life) was never added to the check's expected counts. The check now adds it and prints the expected
counts on a mismatch; all levels match. Its footprint limit is the M3 row above.

## Per case (V07b–k)

| Block | Case | OGRE median (run medians) | A12 median | P1 limit | p99 / without capture | worst play frame | capture frame | GPU | RSS / peak MB (A12) |
| --- | --- | --- | ---: | ---: | --- | ---: | --- | ---: | --- |
| V07b | `layout0-compound-night-storm` | 16.595 (16.602, 16.588, 16.595, 16.593, 16.597) | 21.732 | 22.819 | 17.751 / 17.636 | 18.469 | 43.3–48.9 | 13.2 | 310 / 858 (536 / 1322) |
| V07c | `layout1-warehouse-night-storm` | 16.623 (16.602, 16.623, 16.629, 16.644, 16.6) | 17.783 | 18.783 | 17.875 / 17.688 | 19.456 | 40.9–41.0 | 13.9 | 291 / 826 (743 / 1671) |
| V07d | `layout2-office-day-storm` | 16.617 (16.617, 16.612, 16.584, 16.644, 16.657) | 19.849 | 20.849 | 18.074 / 17.795 | 34.096 | 44.0–44.5 | 13.86 | 312 / 839 (762 / 1716) |
| V07e | `layout3-town-night-storm` | 16.603 (16.603, 16.588, 16.578, 16.637, 16.629) | 18.487 | 19.487 | 17.963 / 17.708 | 19.585 | 47.6–51.3 | 13.1 | 304 / 964 (840 / 1839) |
| V07f | `layout4-harbor-night-rain` | 16.596 (16.586, 16.621, 16.576, 16.598, 16.596) | 17.234 | 18.234 | 18.168 / 17.722 | 18.896 | 46.3–48.8 | 13.38 | 297 / 964 (573 / 1338) |
| V07g | `layout5-estate-night-storm` | 16.594 (16.57, 16.632, 16.594, 16.579, 16.614) | 18.86 | 19.86 | 18.73 / 18.249 | 19.226 | 52.9–52.9 | 12.92 | 327 / 992 (636 / 1399) |
| V07h | `layout6-refinery-night-storm` | 16.619 (16.597, 16.623, 16.619, 16.65, 16.601) | 17.803 | 18.803 | 17.672 / 17.587 | 18.168 | 39.7–42.5 | 14.27 | 314 / 945 (1023 / 1958) |
| V07i | `layout7-border-night-storm` | 16.612 (16.618, 16.597, 16.612, 16.627, 16.602) | 23.376 | 24.545 | 17.688 / 17.554 | 19.388 | 45.6–49.4 | 12.97 | 368 / 1017 (594 / 1415) |
| V07j | `layout8-complex-day-storm` | 16.609 (16.609, 16.607, 16.629, 16.612, 16.595) | 16.931 | 17.931 | 17.906 / 17.768 | 19.666 | 42.1–45.4 | 13.12 | 294 / 811 (782 / 1707) |
| V07k | `layout1-warehouse-dusk-clear` | 16.628 (16.667, 16.628, 16.652, 16.597, 16.612) | 16.562 | 17.562 | 17.709 / 17.527 | 21.936 | 41.0–42.0 | 14.03 | 301 / 800 (759 / 1678) |
