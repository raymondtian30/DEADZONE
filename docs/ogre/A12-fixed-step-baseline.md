# A12 · Fixed-step native baseline

The 108 A08 cases recaptured with `--fixed-step`, five runs each, for the A10 budgets (rebased at S26) and as the parity references. Per-case results: [A12-cases.jsonl](A12-cases.jsonl). Scripts: [A12/](A12/) (`capture.sh`, `analyse.py`, `thermal.m`, `cases.tsv`).

## Method

- **Host and conditions:** the A01 Mac (Apple M3, fanless). It was on mains power throughout, with Low Power Mode off and nothing else heavy running. The display was kept awake with `caffeinate -d -i -s`.
- **Binary:** one frozen copy (`build/ogre-baseline/A12/fpsgame`, sha256 `8cde8a36…`), built from the sources of the A12 commit.
- **Arguments:** each case's A08 arguments plus `--fixed-step`: seed 1, center placement, yaw 0.6, pitch 0, 240 frames, `--perf`. That gives 210 measured frames per run after 30 warm-up frames.
- **Run order:** five interleaved rounds. Odd rounds run in manifest order, even rounds in reverse.
- **Idle before each launch:** 3 s (owner's choice). The script reads macOS's thermal state before every launch. A serious or critical state would raise the idle to 10 s and pause until the state falls to fair or nominal. Before the 538 launches it logged, the state was nominal 296 times and fair 242 times, never serious, so the idle stayed at 3 s throughout. The two other runs ended as the script was being stopped, so it logged no thermal line for them.
- **Memory:** each run went through `/usr/bin/time -l`.
- **Session breaks:** the series ran in three sessions: 19:06–19:10, 22:26–22:28 and 22:28–00:06 on 2026-11-18/19. Each case's five runs are complete and every run was taken the same way.
- **Discarded 10 s runs:** the first 30 runs, taken at 10 s idle, were set aside (`build/ogre-baseline/A12/idle10/`) and recaptured at 3 s. For those 30 cases the 3 s run's median differed from the 10 s run's by −0.42 % (median), with a range of −3.9 % to +8.5 %. The shorter idle left no measurable thermal penalty.
- **Statistics:** a case's frame time is the median of its five per-run median wall times. p99 and the worst frame pool all 1,050 frames of the case.

## Results

- **All 540 runs are valid.** Each has 210 wall samples, and the world stayed at 2× scale on every measured frame (`frames_at_1` = 0 across all runs), so the governor never dropped the resolution.
- **Run-to-run spread:** across each case's five run medians the spread is 2.3 % (median over cases) and 4.8 % at p90. One run, `layout7-border-dusk-rain` run 5, sat at a 30 Hz pacing lock (33.4 ms). Its case median, 23.12 ms, comes from the other four runs.

| Layout | Min | Median | Max | Slowest case | Worst p99 | A08 median (variable step) |
|---|---:|---:|---:|---|---:|---:|
| Compound | 19.780 | 20.404 | 21.732 | `layout0-compound-night-storm` | 26.781 | 18.203 |
| Warehouse | 16.562 | 16.736 | 17.783 | `layout1-warehouse-night-storm` | 28.250 | 17.697 |
| Office | 19.027 | 19.363 | 19.849 | `layout2-office-day-storm` | 25.903 | 17.153 |
| Town | 17.569 | 18.125 | 18.487 | `layout3-town-night-storm` | 25.193 | 23.301 |
| Harbor | 16.705 | 16.829 | 17.234 | `layout4-harbor-night-rain` | 28.553 | 22.922 |
| Estate | 16.663 | 17.466 | 18.860 | `layout5-estate-night-storm` | 28.243 | 21.669 |
| Refinery | 16.924 | 17.412 | 17.803 | `layout6-refinery-night-storm` | 24.356 | 23.230 |
| Border | 22.479 | 22.980 | 23.376 | `layout7-border-night-storm` | 33.997 | 25.067 |
| Complex | 16.650 | 16.766 | 16.931 | `layout8-complex-day-storm` | 27.961 | 20.990 |

| Measure | A12 (fixed step) | A08/A10 (variable step, one run) |
|---|---:|---:|
| Median of case medians | 17.745 ms | 20.829 ms |
| p95 of case medians | 23.027 ms | 27.5 ms |
| Fastest / slowest case | 16.562 / 23.376 ms | — |
| Worst per-case p99 | 33.997 ms | — |
| Worst frame | 39.738 ms | — |
| Peak memory footprint (max of case medians) | 1964 MB | 2,045 MB |
| Max resident set (max of case medians) | 1023 MB | 1,040 MB |

A12 case medians are a median of 13.2 % below the A08 single-run means for the same case. A08's means include each run's slow frames, and its single runs varied by up to about 2× (A10).

## Against the accepted A10 budgets

These A12 numbers replace A08/A10 as the baseline that V07 checks.

- **P1:** each OGRE case median must be within +5 % or +1 ms of its A12 median, whichever is larger.
- **P2:** the goal is a median of case medians of 16.7 ms or less; the baseline is 17.745 ms.
- **P3:** the goal is a p95 of case medians of 20.0 ms or less; the baseline is 23.027 ms.
- **P4:** the limit is a p99 of 33.3 ms or less per case. 1 baseline case already exceeds it (`layout7-border-dusk-rain` 33.997 ms). V07 should treat P4 as no worse than the baseline for that case.
- **P5:** the worst frame of 39.7 ms is within the 50 ms limit.
- **M1/M2:** peak footprint (1,964 MB) and RSS (1,023 MB) are within 2.5 GB and 1.3 GB.

## Parity references

The PNGs (2400 × 1600) live under `build/ogre-baseline/A12/<case>/run<N>.png` in the baseline workspace and are not committed. `png_sha256` in the case file is each case's majority hash.

105 of 108 cases produced byte-identical screenshots in all five runs. In the other three, run 3 differed from the other four by at most 2 levels in one channel:

| Case | Pixels that differ | Max channel difference |
|---|---:|---:|
| `layout5-estate-dusk-rain` | 83 | 1 |
| `layout7-border-day-storm` | 5 | 1 |
| `layout7-border-night-fog` | 130 | 2 |

All three are recorded under `png_variants`, so parity comparisons need a tolerance of at least that.
