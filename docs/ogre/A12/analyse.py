import json, re, statistics as st, sys, os
out = 'build/ogre-baseline/A12'
cases = [l.split('\t')[0] for l in open(f'{out}/cases.tsv').read().splitlines()]
a08 = {json.loads(l)['case']: json.loads(l)['sections_ms_per_frame']['frame (wall)'] for l in open('docs/ogre/A08/cases.jsonl')}
def pct(xs, p):
    xs = sorted(xs); k = (len(xs) - 1) * p; f = int(k); c = min(f + 1, len(xs) - 1)
    return xs[f] + (xs[c] - xs[f]) * (k - f)
rows = []; problems = []
for c in cases:
    runs = []
    for r in range(1, 6):
        p = f'{out}/{c}/run{r}.log'
        if not os.path.exists(p): problems.append(f'{c} run{r} missing'); continue
        t = open(p).read()
        w = [float(x) for x in re.findall(r'^wall_sample \d+ ([\d.]+) ms', t, re.M)]
        sc = re.search(r'^world_scale frames_at_2 (\d+) frames_at_1 (\d+)', t, re.M)
        rss = re.search(r'(\d+)\s+maximum resident set size', t); peak = re.search(r'(\d+)\s+peak memory footprint', t)
        if len(w) != 210 or not sc: problems.append(f'{c} run{r}: {len(w)} samples, scale {bool(sc)}'); continue
        runs.append(dict(med=st.median(w), p99=pct(w, .99), worst=max(w), at1=int(sc.group(2)),
                         rss=int(rss.group(1)) / 2**20 if rss else None, peak=int(peak.group(1)) / 2**20 if peak else None, w=w))
    if not runs: continue
    meds = [x['med'] for x in runs]; allw = [v for x in runs for v in x['w']]
    rows.append(dict(case=c, runs=len(runs), median_ms=round(st.median(meds), 3), run_medians_ms=[round(m, 3) for m in meds],
                     range_ms=[round(min(meds), 3), round(max(meds), 3)], p99_ms=round(pct(allw, .99), 3), worst_ms=round(max(allw), 3),
                     frames_at_scale_1=sum(x['at1'] for x in runs), rss_mb_median=round(st.median([x['rss'] for x in runs]), 1),
                     peak_mb_median=round(st.median([x['peak'] for x in runs]), 1), a08_variable_step_ms=a08.get(c)))
json.dump(rows, open(f'{out}/summary.json', 'w'), indent=1)
with open('docs/ogre/A12-cases.jsonl', 'w') as f:
    for r in rows: f.write(json.dumps(r) + '\n')
meds = [r['median_ms'] for r in rows]
print('cases', len(rows), 'problems', len(problems)); [print(' ', p) for p in problems[:20]]
print('median of case medians %.3f  p95 %.3f  min %.3f  max %.3f' % (st.median(meds), pct(meds, .95), min(meds), max(meds)))
print('worst p99 %.3f  worst frame %.3f  frames at scale 1: %d' % (max(r['p99_ms'] for r in rows), max(r['worst_ms'] for r in rows), sum(r['frames_at_scale_1'] for r in rows)))
print('peak MB max %.0f  rss MB max %.0f' % (max(r['peak_mb_median'] for r in rows), max(r['rss_mb_median'] for r in rows)))
spread = max(((r['range_ms'][1] - r['range_ms'][0]) / r['median_ms'], r['case']) for r in rows); print('largest run spread %.1f%% %s' % (spread[0] * 100, spread[1]))
names = ['Compound', 'Warehouse', 'Office', 'Town', 'Harbor', 'Estate', 'Refinery', 'Border', 'Complex']
for i, n in enumerate(names):
    rs = [r for r in rows if r['case'].startswith(f'layout{i}-')]
    if rs:
        m = [r['median_ms'] for r in rs]; slow = max(rs, key=lambda r: r['median_ms'])
        print(f'| {n} | {min(m):.3f} | {st.median(m):.3f} | {max(m):.3f} | `{slow["case"]}` | {max(r["p99_ms"] for r in rs):.3f} |')
