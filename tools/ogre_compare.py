#!/usr/bin/env python3
"""V02: baseline/candidate comparison report for the OGRE validation phase.

Compares the frames of two capture runs made by tools/ogre_capture.py (V01), case by case: a baseline (by default the
legacy renderer) and a candidate (by default OGRE). Either two run folders (--baseline DIR --candidate DIR, matching
case ids) or one run made with --backend both (--run DIR: legacy against ogre).

Per case it measures:
- Brightness, as A10 does: mean luma of a 600 x 400 Pillow `L` downscale; the ratio candidate / baseline and A10's V3
  check (within +-20 %); the same ratio for each third of the frame (3 x 3 regions), to show where it differs.
- Alignment: Sobel edges of a blurred 300 x 200 copy (the strongest 5 %), the share of baseline edges with a
  candidate edge within one cell, and the shift (searched over +-8 cells, 4 logical px each) that matches best.
  Flagged when under 0.85 of the edges match in place, or a shift matches more than 0.05 better than none.
- Mean absolute difference.

and draws a sheet: baseline | candidate | difference (heat) | edges (baseline red, candidate cyan, both white).

A case is flagged for review when brightness is outside +-20 %, too few edges match in place, or the geometry has moved. Intentional changes are
annotated in a JSON file (--annotations): a list of {"match": glob over case ids, "status": "intended" | "accepted"
| "investigate", "note": text}; the first matching entry applies. The report (report.md, report.html, report.json)
shows each case's numbers, flags and note. Exit status 1 when a flagged case has no "intended"/"accepted" note, or a
selected baseline case has no successful candidate frame.

Examples:
    tools/ogre_compare.py --run build/v01/a07 --out build/v02/report
    tools/ogre_compare.py --baseline build/base --candidate build/cand --annotations docs/ogre/V02-annotations.json --out r
    tools/ogre_compare.py --self-test
"""
import argparse
import fnmatch
import html
import json
import pathlib
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

EW, EH = 300, 200          # edge grid (4 logical px a cell at 1200 x 800)
SEARCH = 8                 # cells each way
LUMA_LIMIT = 0.20          # A10 V3
SHIFT_GAIN = 0.05          # a shift must beat no shift by this much (share of edges) to count as moved
EDGE_MIN = 0.85            # fewer baseline edges than this matched in place: flagged (aligned A07 frames: 0.98-0.99)


def luma(img):
    return np.asarray(img.convert("RGB").resize((600, 400)).convert("L"), dtype=np.float64)


def edges(img):
    a = np.asarray(img.convert("L").filter(ImageFilter.GaussianBlur(3)).resize((EW, EH), Image.BILINEAR), np.float32)
    gx = np.zeros_like(a)
    gy = np.zeros_like(a)
    gx[1:-1, 1:-1] = (a[:-2, 2:] + 2 * a[1:-1, 2:] + a[2:, 2:]) - (a[:-2, :-2] + 2 * a[1:-1, :-2] + a[2:, :-2])
    gy[1:-1, 1:-1] = (a[2:, :-2] + 2 * a[2:, 1:-1] + a[2:, 2:]) - (a[:-2, :-2] + 2 * a[:-2, 1:-1] + a[:-2, 2:])
    mag = np.hypot(gx, gy)
    m = mag >= np.percentile(mag, 95)
    m[:3], m[-3:], m[:, :3], m[:, -3:] = False, False, False, False
    return m


def dilate(mask, r=1):
    out = mask.copy()
    for dy in range(-r, r + 1):
        for dx in range(-r, r + 1):
            out |= np.roll(np.roll(mask, dy, 0), dx, 1)
    return out


def shifted(mask, dx, dy):
    out = np.zeros_like(mask)
    h, w = mask.shape
    xs, xd = (slice(0, w - dx), slice(dx, w)) if dx >= 0 else (slice(-dx, w), slice(0, w + dx))
    ys, yd = (slice(0, h - dy), slice(dy, h)) if dy >= 0 else (slice(-dy, h), slice(0, h + dy))
    out[yd, xd] = mask[ys, xs]
    return out


def alignment(base, cand):
    """Share of baseline edges matched at no shift, the best shift (cells) and its share."""
    a, b = edges(base), edges(cand)
    if a.sum() < 50:
        return None
    def score(dx, dy):
        return float((a & dilate(shifted(b, dx, dy))).sum() / a.sum())
    zero = score(0, 0)
    best = (zero, 0, 0)
    for dy in range(-SEARCH, SEARCH + 1, 2):   # coarse, then refine round the best
        for dx in range(-SEARCH, SEARCH + 1, 2):
            s = score(dx, dy)
            if s > best[0]:
                best = (s, dx, dy)
    for dy in range(best[2] - 1, best[2] + 2):
        for dx in range(best[1] - 1, best[1] + 2):
            s = score(dx, dy)
            if s > best[0]:
                best = (s, dx, dy)
    # Undo the candidate's shift that matches best: the candidate's geometry sits at -shift from the baseline's.
    return {"matched": round(zero, 3), "best_matched": round(best[0], 3), "shift_cells": [-best[1], -best[2]],
            "moved": bool(best[0] - zero > SHIFT_GAIN and (best[1], best[2]) != (0, 0))}


def compare(base_path, cand_path):
    base, cand = Image.open(base_path).convert("RGB"), Image.open(cand_path).convert("RGB")
    if cand.size != base.size:
        cand = cand.resize(base.size, Image.BOX)
    lb, lc = luma(base), luma(cand)
    regions = []
    for j in range(3):
        row = []
        for i in range(3):
            sb = lb[j * 133:(j + 1) * 133, i * 200:(i + 1) * 200].mean()
            sc = lc[j * 133:(j + 1) * 133, i * 200:(i + 1) * 200].mean()
            row.append(round(sc / max(sb, 1e-6), 3))
        regions.append(row)
    ratio = lc.mean() / max(lb.mean(), 1e-6)
    diff = np.abs(np.asarray(base, np.float32) - np.asarray(cand, np.float32)).max(axis=2)
    return {"luma_baseline": round(lb.mean(), 2), "luma_candidate": round(lc.mean(), 2), "luma_ratio": round(ratio, 3),
            "luma_ok": bool(abs(ratio - 1) <= LUMA_LIMIT), "region_ratios": regions,
            "mean_abs_diff": round(float(diff.mean()), 2), "alignment": alignment(base, cand)}, base, cand, diff


def sheet(base, cand, diff, out_path):
    w, h = 600, 400
    b, c = base.resize((w, h)), cand.resize((w, h))
    heat = np.clip(np.asarray(Image.fromarray(diff.astype(np.uint8)).resize((w, h)), np.float32) * 3, 0, 255)
    hm = np.zeros((h, w, 3), np.uint8)
    hm[..., 0] = heat.astype(np.uint8)
    hm[..., 1] = (np.clip(heat - 128, 0, 127) * 2).astype(np.uint8)
    ea = np.asarray(Image.fromarray(edges(base).astype(np.uint8) * 255).resize((w, h), Image.NEAREST)) > 0
    eb = np.asarray(Image.fromarray(edges(cand).astype(np.uint8) * 255).resize((w, h), Image.NEAREST)) > 0
    ov = (np.asarray(b.convert("L"), np.float32)[..., None] * 0.35).repeat(3, axis=2).astype(np.uint8)
    ov[ea & ~eb] = (255, 60, 60)
    ov[eb & ~ea] = (60, 220, 255)
    ov[ea & eb] = (255, 255, 255)
    out = Image.new("RGB", (w * 4, h + 18), (0, 0, 0))
    d = ImageDraw.Draw(out)
    for k, (img, label) in enumerate(((b, "baseline"), (c, "candidate"), (Image.fromarray(hm), "difference x3"),
                                      (Image.fromarray(ov), "edges: baseline red, candidate cyan, both white"))):
        out.paste(img, (k * w, 18))
        d.text((k * w + 4, 3), label, fill=(255, 255, 255))
    out.save(out_path, quality=85)


def load_run(folder):
    data = json.loads((folder / "manifest.json").read_text())
    return {(r["case"], r["backend"]): r for r in data["results"]}


def annotation_for(case, annotations):
    for a in annotations:
        if fnmatch.fnmatch(case, a["match"]):
            return a
    return None


def report(rows, out, title):
    flagged = [r for r in rows if r["flags"]]
    unexplained = [r for r in flagged if not (r.get("annotation") and r["annotation"]["status"] in ("intended", "accepted"))]
    md = [f"# {title}", "", f"{len(rows)} cases, {len(flagged)} flagged, {len(unexplained)} flagged without an "
          "intended/accepted note.", "",
          "| Case | Luma (base / cand = ratio) | Regions (ratio, rows top to bottom) | Edges matched | Best shift (px) "
          "| Mean diff | Flags | Note | Sheet |", "| --- | --- | --- | --- | --- | --- | --- | --- | --- |"]
    cells = []
    for r in rows:
        m = r["metrics"]
        al = m["alignment"]
        regions = " / ".join(" ".join(f"{v:.2f}" for v in row) for row in m["region_ratios"])
        shift = f"{al['shift_cells'][0] * 4}, {al['shift_cells'][1] * 4}" if al else "—"
        matched = f"{al['matched']:.2f} (best {al['best_matched']:.2f})" if al else "too few edges"
        note = r.get("annotation")
        note_text = f"{note['status']}: {note['note']}" if note else ""
        md.append(f"| `{r['case']}` | {m['luma_baseline']} / {m['luma_candidate']} = {m['luma_ratio']} | {regions} | "
                  f"{matched} | {shift} | {m['mean_abs_diff']} | {', '.join(r['flags']) or 'ok'} | {note_text} | "
                  f"[sheet]({r['sheet']}) |")
        colour = "#dfd" if not r["flags"] else ("#ffd" if r in flagged and r not in unexplained else "#fdd")
        cells.append(f"<tr style='background:{colour}'><td><code>{html.escape(r['case'])}</code></td>"
                     f"<td>{m['luma_baseline']} / {m['luma_candidate']} = <b>{m['luma_ratio']}</b></td>"
                     f"<td>{html.escape(regions)}</td><td>{html.escape(matched)}</td><td>{shift}</td>"
                     f"<td>{m['mean_abs_diff']}</td><td>{html.escape(', '.join(r['flags']) or 'ok')}</td>"
                     f"<td>{html.escape(note_text)}</td></tr><tr><td colspan='8'><img src='{r['sheet']}' "
                     f"style='width:100%'></td></tr>")
    (out / "report.md").write_text("\n".join(md) + "\n")
    (out / "report.html").write_text(
        f"<!doctype html><meta charset='utf-8'><title>{html.escape(title)}</title><body style='font:13px sans-serif'>"
        f"<h1>{html.escape(title)}</h1><p>{len(rows)} cases, {len(flagged)} flagged, {len(unexplained)} without an "
        "intended/accepted note. Green ok, yellow flagged and annotated, red flagged without a note.</p>"
        "<table border='1' cellspacing='0' cellpadding='4'><tr><th>Case</th><th>Luma</th><th>Regions</th>"
        "<th>Edges matched</th><th>Best shift (px)</th><th>Mean diff</th><th>Flags</th><th>Note</th></tr>"
        + "".join(cells) + "</table>")
    (out / "report.json").write_text(json.dumps(rows, indent=2) + "\n")
    return unexplained


def self_test():
    rng = np.random.default_rng(1)
    base = np.full((800, 1200, 3), 90, np.uint8)
    for _ in range(40):   # boxes with edges
        x, y, w, h = rng.integers(20, 1000), rng.integers(20, 650), rng.integers(30, 160), rng.integers(30, 140)
        base[y:y + h, x:x + w] = rng.integers(0, 255, 3)
    def check(cand, name):
        return compare_arrays(Image.fromarray(base), Image.fromarray(cand), name)
    same = check(base.copy(), "same")
    assert same["luma_ratio"] == 1.0 and same["alignment"]["shift_cells"] == [0, 0] and not same["alignment"]["moved"]
    moved = np.full_like(base, 90)
    moved[:, 24:] = base[:, :-24]   # geometry 24 px (6 cells) right
    m = check(moved, "moved")
    assert m["alignment"]["moved"] and m["alignment"]["shift_cells"] == [6, 0], m["alignment"]
    dark = (base * 0.7).astype(np.uint8)
    d = check(dark, "dark")
    assert not d["luma_ok"] and abs(d["luma_ratio"] - 0.7) < 0.02 and not d["alignment"]["moved"]
    notes = [{"match": "layout0-*", "status": "intended", "note": "a"}, {"match": "*", "status": "investigate", "note": "b"}]
    assert annotation_for("layout0-compound-day-clear", notes)["note"] == "a"
    assert annotation_for("layout3-town-day-clear", notes)["note"] == "b"
    print("self-test passed: identical, moved by 24 px (found 6 cells right) and 30 % darker (ratio "
          f"{d['luma_ratio']}) cases behave")
    return 0


def compare_arrays(base, cand, _name):
    tmp_b, tmp_c = base, cand
    lb, lc = luma(tmp_b), luma(tmp_c)
    ratio = lc.mean() / max(lb.mean(), 1e-6)
    return {"luma_ratio": round(ratio, 3), "luma_ok": bool(abs(ratio - 1) <= LUMA_LIMIT), "alignment": alignment(tmp_b, tmp_c)}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--run", type=pathlib.Path, help="one ogre_capture run made with --backend both")
    ap.add_argument("--baseline", type=pathlib.Path)
    ap.add_argument("--candidate", type=pathlib.Path)
    ap.add_argument("--baseline-backend", default="legacy")
    ap.add_argument("--candidate-backend", default="ogre")
    ap.add_argument("--annotations", type=pathlib.Path)
    ap.add_argument("--match", default="*", help="glob over case ids (default all)")
    ap.add_argument("--out", type=pathlib.Path)
    ap.add_argument("--title", default="Baseline against candidate")
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args()
    if args.self_test:
        return self_test()
    if not args.out or not (args.run or (args.baseline and args.candidate)):
        ap.error("give --out and either --run or --baseline and --candidate")
    base_dir = args.run or args.baseline
    cand_dir = args.run or args.candidate
    base_runs, cand_runs = load_run(base_dir), load_run(cand_dir)
    annotations = json.loads(args.annotations.read_text()) if args.annotations else []
    args.out.mkdir(parents=True, exist_ok=True)
    rows, missing = [], []
    cases = sorted({c for c, b in base_runs if b == args.baseline_backend and fnmatch.fnmatch(c, args.match)})
    if not cases:
        print("no baseline cases selected", file=sys.stderr)
        return 2
    for case in cases:
        rb = base_runs.get((case, args.baseline_backend))
        rc = cand_runs.get((case, args.candidate_backend))
        if not rb or not rc or not rb["ok"] or not rc["ok"]:
            missing.append(case)
            continue
        metrics, base, cand, diff = compare(base_dir / rb["image"], cand_dir / rc["image"])
        flags = []
        if not metrics["luma_ok"]:
            flags.append(f"luma {metrics['luma_ratio']:.2f} outside +-20 %")
        al = metrics["alignment"]
        if al and al["moved"]:
            flags.append(f"geometry moved {al['shift_cells'][0] * 4}, {al['shift_cells'][1] * 4} px")
        if al and al["matched"] < EDGE_MIN:
            flags.append(f"edges matched {al['matched']:.2f} < {EDGE_MIN}")
        if al is None:
            flags.append("too few edges to check alignment")
        name = f"{case}.jpg"
        sheet(base, cand, diff, args.out / name)
        rows.append({"case": case, "baseline": str(base_dir / rb["image"]), "candidate": str(cand_dir / rc["image"]),
                     "metrics": metrics, "flags": flags, "annotation": annotation_for(case, annotations), "sheet": name})
        print(f"{'FLAG' if flags else 'ok  '} {case}: luma {metrics['luma_ratio']}, edges "
              f"{al['matched'] if al else '-'}, shift {al['shift_cells'] if al else '-'} {'; '.join(flags)}")
    for case in missing:
        print(f"skip {case}: no successful frame on both sides")
    unexplained = report(rows, args.out, args.title)
    print(f"{len(rows)} cases compared, {sum(bool(r['flags']) for r in rows)} flagged, {len(unexplained)} without a note; "
          f"report {args.out / 'report.html'}")
    return 1 if unexplained or missing else 0


if __name__ == "__main__":
    sys.exit(main())
