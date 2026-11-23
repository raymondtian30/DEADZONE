"""Validate S25 serial timings and summarize each cooled run as CSV."""
import csv
import math
import re
import statistics
import sys
from pathlib import Path

root = Path(sys.argv[1])
writer = csv.writer(sys.stdout, lineterminator="\n")
writer.writerow(["set", "load", "frames", "median_gpu_ms", "p95_gpu_ms", "p99_gpu_ms", "max_gpu_ms", "headroom_ms"])
for repeat in (1, 2, 3):
    for mode in ("combined", "actors", "rifle", "both"):
        conditions = (root / f"{repeat}-{mode}.conditions").read_text()
        assert "drawing from 'AC Power'" in conditions and re.search(r"lowpowermode\s+0", conditions)
        log = (root / f"{repeat}-{mode}.log").read_text()
        assert "TARGET 2400x1600 samples=1" in log and "FRAMES_WITH_EXTRA_COMMIT 0\n" in log
        assert log.count("STANDIN p00/actor.bin triangles 6430") == (8 if mode in ("actors", "both") else 0)
        assert log.count("STANDIN p00/rifle.bin triangles 8920") == int(mode in ("rifle", "both"))
        frames = re.findall(r"^frame (\d+) \S+ cpu \S+ gpu (\S+)$", log, re.M)
        assert [int(f) for f, _ in frames] == list(range(1, 241))
        samples = sorted(float(gpu) for _, gpu in frames[30:])
        assert all(math.isfinite(x) and x > 0 for x in samples)
        median = statistics.median(samples)
        metrics = [median, samples[math.ceil(.95*len(samples))-1], samples[math.ceil(.99*len(samples))-1],
                   samples[-1], 16.7-median]
        writer.writerow([repeat, mode, len(samples), *(round(x, 3) for x in metrics)])
