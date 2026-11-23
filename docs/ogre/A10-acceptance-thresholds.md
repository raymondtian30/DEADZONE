# A10 · Proposed acceptance thresholds

**Status: accepted with changes at S26 (November 18, 2026).** See the [S26 record](S26-decision.md#recorded-decisions): numbers are rebased on the A12 fixed-step recapture; P1 is +5 % or +1 ms, whichever is larger; P6 is a first frame of 1 s or less with an empty shader cache; M4 stays report-only until W-phase. V07 checks the accepted budgets. The original proposal follows unchanged. **A12 baseline (November 19, 2026):** the fixed-step recapture is in [A12-fixed-step-baseline.md](A12-fixed-step-baseline.md); its per-case medians replace the numbers below for V07.

**S25 note (November 18, 2026).** The baseline numbers below come from A06/A08 runs without `--fixed-step`, in which the governor can lower the world resolution (A06 dropped to 1200 × 800 at frame 43). The S17 and S25 legacy comparisons used `--fixed-step` with the world held at 2×, and measured 19.7–20.7 ms median for the A06 case against A06's 17.3 ms. Plan block A12 recaptures the 108 cases with `--fixed-step` before V07 applies any budget. Rule 1 also needs Low Power Mode off and an idle interval between runs on this fanless host: in S25, legacy medians of 34–64 ms for the same case coincided with back-to-back runs, Low Power Mode and heavy background load. [S25 dispositions](S25-dispositions.md)

Sources: the [A06 capture](A06-capture.md), the [A08 per-case timings](A08/cases.jsonl)
and nine extra runs made for this block (below). Every run used the native
binary from `e423eba` on the Apple M3 [A01 host](A01-environment.md), with a
2400 × 1600 Retina output, seed 1, center placement, yaw 0.6, pitch 0 and 240
frames. Only the first 30 frames are excluded as warm-up.

## What the baseline shows

### Frame time across the 108 cases

Each value is one case's section mean over its 210 measured frames. The
percentiles are taken across cases. They are **not** per-frame percentiles: the
profiler prints only means.

| Section | Min | Median | p90 | p95 | Max |
| --- | ---: | ---: | ---: | ---: | ---: |
| `frame (wall)` | 15.446 | 20.829 | 25.224 | 27.494 | 31.505 |
| `render` (CPU) | 13.140 | 19.412 | 23.537 | 24.800 | 27.181 |
| `renderWorldPixels` | 10.219 | 16.089 | 19.887 | 20.678 | 22.021 |
| `prepare viewmodel` | 5.165 | 7.481 | 10.485 | 11.025 | 13.224 |
| `gpu wait+readback` | 3.807 | 7.223 | 10.654 | 11.810 | 13.739 |
| `gpu-side world pass (GPU ms)` | 0.479 | 1.760 | 3.506 | 3.907 | 5.921 |
| `EndDrawing (GPU+swap)` | 0.412 | 1.763 | 2.727 | 3.077 | 10.268 |

All values are in ms per frame. The GPU world pass is small. Most of the frame
goes to CPU work: building world pixels, drawing the held weapon on the CPU, and
waiting for and reading back the GPU frame. Those are the costs an OGRE frame
path would remove. Only 7 of 108 cases fit a 60 Hz frame (16.67 ms).

The game sets `FLAG_VSYNC_HINT` ([main.cpp](../../src/main.cpp)). Seven cases
average under 16.67 ms, so vsync does not set a hard minimum here. It may still
add waiting to some frames, which is a further reason to report CPU and GPU
sections next to the wall time.

### Run-to-run spread

Three cases were run three more times each. Logs are in
`build/ogre-baseline/e423eba/a10/` in the baseline workspace.

| Case | A08 or A06 run | Repeat 1 | Repeat 2 | Repeat 3 |
| --- | ---: | ---: | ---: | ---: |
| `layout1-warehouse-dusk-clear` (A08 fastest) | 15.446 | 22.329 | 16.748 | 21.028 |
| `layout0-compound-day-clear` (A06 reference) | 17.287 | 17.380 | 16.650 | 17.858 |
| `layout8-complex-day-storm` (A08 slowest) | 31.505 | 16.667 | 17.525 | 19.328 |

`frame (wall)` in ms per frame. The A08 fastest and slowest cases swapped places
on re-run. **A single run per case cannot rank cases or detect a regression
smaller than about 2×.** The A08 extremes come from noise, not from the
scenes. Treat the A08 table as a picture of the spread, not as per-case targets.

### Memory

Measured with `/usr/bin/time -l` on the nine runs above:

| Measure | Min | Max |
| --- | ---: | ---: |
| Maximum resident set size | 659 MB | 1,042 MB |
| Peak memory footprint | 1,545 MB | 2,045 MB |

MB = 2^20 bytes. On Apple Silicon the GPU shares system memory, and the
footprint probably includes Metal allocations made for the process; this was not
confirmed. GPU memory was not measured separately. Memory was not measured over
a long session or across level changes.

### Brightness

[A10-luma.jsonl](A10-luma.jsonl) records the mean luma (0–255, Pillow `L`
conversion of a 600 × 400 downscale) of every A08 capture. Range: 24.8 to 142.2.
The baseline does **not** always get darker from day to dusk to night: in six
wet or foggy cases (Compound rain, storm and fog; Town rain and storm; Estate
storm) dusk is brighter than day because of lit windows, lamp halos and bright
fog. A rule such as "night is darker than day" would fail on the current game,
so the checks below compare each case with its own baseline.

## Proposed performance budgets

Measure on the A01 host at 2400 × 1600, with the same 108 cases and arguments.

**Measurement rules (required before any budget applies)**

1. Run every case at least 5 times. Alternate baseline and candidate runs in one
   session, on mains power, with no other heavy process running.
2. Report the median and range of the runs for each case.
3. Record each frame's time, not only section means, so per-frame tails are
   real. The current profiler cannot do this. A small change to `--perf` output
   is a prerequisite and needs its own block before S-phase measurements.
4. Report first-launch shader compile time separately from the warmed frames.
   OGRE-Next compiles shaders on demand, and the current game has no equivalent
   cost.

**Budgets**

| ID | Measure | Proposal | Reason |
| --- | --- | --- | --- |
| P1 | Per case: median `frame (wall)` | No worse than the baseline median for that case + 5 % | Do not regress any scene |
| P2 | Across 108 cases: median of case medians | ≤ 16.7 ms (60 Hz) | Baseline 20.8 ms. The OGRE path removes the CPU raster and readback that dominate the frame |
| P3 | Across 108 cases: p95 of case medians | ≤ 20.0 ms | Baseline p95 27.5 ms, from single runs |
| P4 | Per case, warmed frames: p99 frame time | ≤ 33.3 ms | No sustained drop below 30 fps |
| P5 | Per case, warmed frames: worst frame | ≤ 50 ms, excluding first-time shader compiles reported under rule 4 | No visible hitch |
| P6 | First launch with an empty shader cache | Report only; owner decides a limit at S26 | No baseline equivalent |

P2 and P3 are goals that justify the migration. P1, P4 and P5 protect against
regressions. If P1 holds but P2 does not, the spike report should say so plainly:
the migration would then not deliver its main performance benefit.

## Proposed memory limits

| ID | Measure | Proposal |
| --- | --- | --- |
| M1 | Peak memory footprint, any case | ≤ 2.5 GB (baseline max 2.0 GB + 25 %) |
| M2 | Maximum resident set size, any case | ≤ 1.3 GB (baseline max 1.04 GB + 25 %) |
| M3 | Footprint after 10 level rebuilds (W03) | ≤ 5 % above the footprint after the first level |
| M4 | GPU memory reported by OGRE | Report only during S-phase; set a limit at S26 |

The 25 % allows for OGRE-Next's own pools and shader caches. The baseline
footprint of the Warehouse case varied by about 30 % between its runs (1,545 to 2,045 MB), so measure M1 and
M2 as the median of the five runs.

## Intended and protected visual changes

**Intended changes (allowed to differ from the baseline):**

- Sprites, pickups, doors, tracers, particles and decals become GPU geometry
  with real depth testing in place of CPU clipping (E-phase). Edges against
  walls and floors may change.
- Materials move to OGRE PBS datablocks (W04): highlights, roughness and normal
  detail will differ.
- Shadows move to cascades (W09); lighting moves to linear space with HDR
  exposure (F04). Overall brightness may shift.
- Anti-aliasing and texture filtering may differ.
- Known baseline defects may be fixed: the horizontal fog band in the Refinery
  fog column (A08), rocks that look like tan boxes at a distance, and the
  iron-sight picture when aiming ([PROGRESS.md](../../PROGRESS.md)).

**Must stay the same:**

| ID | Check | How |
| --- | --- | --- |
| V1 | Same map, landmarks and actors in every A08 case | Side-by-side comparison sheets, inspected by eye |
| V2 | Camera position, field of view and weapon framing at hip and when aiming | Landmark positions in the frame; A09 W2 |
| V3 | Exposure does not drift far | Per case, mean luma within ±20 % of [A10-luma.jsonl](A10-luma.jsonl), or the difference listed with a reason |
| V4 | Time of day and weather stay recognisable | Each A08 sheet still reads as day, dusk and night, and clear, rain, storm and fog |
| V5 | Behavior fixtures | Every [A09 fixture](A09-behavior-fixtures.md) is observed with its expected result, or the difference is accepted by the owner |
| V6 | HUD and menus | Same layout and text; pointer hit areas unchanged (A09 U1) |

Pixel-difference gates are not proposed: the intended changes above would fail
them. V3's ±20 % is a first guess that the S-phase captures should refine.

## Gaps to close

- **Camera coverage.** Town, Harbor and Complex face a near wall from the center
  placement (A08). Add a second camera per layout that shows distance, sky and
  fog before S-phase comparisons.
- **Per-frame timing** (rule 3) needs a small profiler change in the game.
- **Repeat runs** of all 108 baseline cases (rule 1) have not been made. Only
  three cases were repeated here.
- **GPU memory** and long-session memory were not measured.
- Only one host was measured. Linux was not measured.
