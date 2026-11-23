# V01 · Capture runner

`tools/ogre_capture.py` runs game screenshot cases on the legacy build (`build/fpsgame`), the OGRE build
(`build/fpsgame-ogre`) or both, and writes a manifest linking every image and log. Python 3, standard library only.

```sh
tools/ogre_capture.py --self-test
tools/ogre_capture.py --list --match 'layout1-*'
tools/ogre_capture.py --out build/v03/layout1 --match 'layout1-*' --backend both --fixed-step
tools/ogre_capture.py --out build/v01/flags --case-file cases.json --backend ogre
```

## Cases and flags

- **A07's 108 cases** are read from [the A07 manifest](A07-capture-manifest.md) table (layout, time, weather) and
  run with its fixed flags: `--seed 1 --center --yaw 0.6 --pitch 0 --frames 240 --perf`. Select them with
  `--cases id,id` or `--match GLOB`; `--fixed-step` adds A12's fixed time step.
- **A case file** (`--case-file`) is a JSON list of `{"id", "flags"}`, for anything else the game's command line
  can stage (aiming, being hurt, attachments, other placements).
- **A03 flags are passed through unchanged.** The runner reads the flags the game accepts, and how many values each
  takes, from `src/platform/GameLaunch.cpp`, so it stays in step with the game. Before running anything it rejects
  an unknown flag, a flag short of values, or `--screenshot` (the runner sets it). `--self-test` checks that every
  A03 flag is still read by the game, the argument counts of a few, the rejections, and that all 108 A07 cases are
  valid; `make test` runs it.

## What a run writes

Per case and backend: `<out>/<case>/<backend>/frame.png` and `run.log`. Then `manifest.json` (command, exit status,
image, log, size, SHA-256, GPU median when `--perf` prints one, seconds) and `manifest.md` (a table with links). The
manifest is rewritten after every run, so an interrupted batch keeps what finished.

A run **fails** when the game exits non-zero, times out (`--timeout`, default 300 s), reports no saved frame, leaves
no PNG, or leaves one of the wrong size (`--size`, default 2400 x 1600, A06's target; `any` skips it).

Exit status: **0** every run ok, **1** any run failed (the batch still runs to the end), **2** a usage or flag
error (nothing runs).

## Dry run (2026-11-23)

| Run | Result | Exit |
| --- | --- | --- |
| `--cases layout0-compound-day-clear,layout3-town-night-rain --backend both --fixed-step` | 4 of 4 ok, 2400 x 1600; OGRE GPU medians 6.8 and 13.6 ms | 0 |
| Case file: aiming + hurt + a muzzle attachment; `--outside` at dusk in fog; `--weapon 5` | 2 ok; `--weapon 5` FAIL, exit status 2 ("--weapon expects slot 0 or 1") | 1 |
| Case file with `--layuot 0` | rejected before running: "unknown game flag --layuot" | 2 |
| `--cases layout0-compound-day-clear --size 1200x800` | FAIL: image is 2400x1600, expected 1200x800 | 1 |

[The six captured frames](V01-dry-run.jpg): top row legacy (two A07 cases) and the aimed, hurt case on OGRE; bottom
row the same A07 cases on OGRE and the outside dusk-fog case. Images and manifests stay under `build/v01/` (not
committed).

## Not done here

Comparing baseline and candidate frames is V02; running all 108 cases with dispositions is V03.
