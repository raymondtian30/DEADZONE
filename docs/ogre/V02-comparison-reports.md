# V02 · Baseline and candidate comparison reports

`tools/ogre_compare.py` compares two capture runs from `tools/ogre_capture.py` (V01) case by case and writes a
report (`report.html`, `report.md`, `report.json`) with one sheet per case. It needs Pillow and numpy (like the other
image tools here). Run it with a Python that has them, for example:

```sh
python3 -m venv build/venv && build/venv/bin/pip install pillow numpy
build/venv/bin/python tools/ogre_compare.py --self-test
build/venv/bin/python tools/ogre_compare.py --run build/v01/a07 --out build/v02/a07
build/venv/bin/python tools/ogre_compare.py --baseline BASE --candidate CAND --annotations notes.json --match 'layout1-*' --out OUT
```

`--run DIR` compares the legacy and OGRE frames of one run made with `--backend both`; `--baseline` and `--candidate`
compare two runs by case id (`--baseline-backend`, `--candidate-backend` pick the side, default legacy and ogre).

## What each case gets

| Measure | How | Flagged when |
| --- | --- | --- |
| Brightness | A10's mean luma (600 x 400 Pillow `L`), candidate / baseline, and the same ratio in each of 3 x 3 regions | the ratio is outside A10 V3's +-20 % |
| Alignment | Sobel edges of a blurred 300 x 200 copy (strongest 5 %, as W11's `ogre_edge_alignment.py`): the share of baseline edges with a candidate edge within one cell (4 logical px); the best shift over +-8 cells | under 0.85 of the edges match in place, or a shift matches more than 0.05 better than none (the geometry has moved; the report gives the shift in px) |
| Difference | mean absolute difference of the largest channel | (reported only) |

The sheet shows baseline, candidate, the difference (x3, heat colours) and the edges: baseline red, candidate cyan,
both white, over the darkened baseline. So a misalignment shows as doubled red and cyan edges where an aligned frame
shows white ones.

## Annotating intentional changes

`--annotations FILE`: a JSON list of `{"match": glob over case ids, "status": "intended" | "accepted" |
"investigate", "note": text}`; the first match applies. Each case's note appears in the report next to its numbers.
Rows are green (ok), yellow (flagged, with an intended or accepted note) or red (flagged without one).

Exit status: **0** when every flagged case is annotated intended or accepted, **1** when one is not, or a selected
baseline case has no successful candidate frame.

## Dry run (2026-11-23)

| Comparison | Result | Exit |
| --- | --- | --- |
| V01's two A07 cases, legacy against OGRE | layout 0 day clear: luma 0.959, edges 0.981, shift 0; layout 3 night rain: luma 0.996, edges 0.993, shift 0. Nothing flagged | 0 |
| Legacy against OGRE captured turned 0.03 rad (layout 0 day clear) | luma 0.964, edges 0.712 in place, best shift -28 px (0.793): flagged "geometry moved -28, 0 px; edges matched 0.71 < 0.85" | 1 |
| The same with an annotation (`intended`) | flagged, shown with the note, accepted | 0 |

`--self-test` builds frames of boxes and checks that an identical frame is clean, a frame moved 24 px is found 6 cells
right and flagged, and a frame 30 % darker gives a ratio of 0.69 and fails the brightness check.

[The two sheets](V02-sheets.jpg): above, legacy against OGRE (edges white where they agree); below, the turned
capture (doubled red and cyan edges, a bright difference map). Reports stay under `build/v02/` (not committed).

The thresholds (0.85, 0.05) are first values from these frames; V03's 108 cases will show whether they need tuning.
