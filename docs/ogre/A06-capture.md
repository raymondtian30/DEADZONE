# A06 · Compound, daytime, clear weather

![Layout 0 baseline showing the rifle, crates and a blue car](A06-layout0-day-clear.webp)

The Apple M3 ran the A04 native game binary from `e423eba` after the test
process exited. Layout 0, seed 1, center placement, yaw 0.6 radians and pitch
0 fix the starting camera. The scene uses the default desktop GPU renderer.
The 1200 × 800 logical game view produced a **2400 × 1600** Retina capture.
Visual inspection confirmed the final frame shows a scoped rifle, wooden cover,
street lamps and a blue car.

Run from the repo root with a display:

```sh
out=build/ogre-baseline/e423eba
mkdir -p "$out"
build/fpsgame --screenshot "$out/layout0-day-clear.png" --layout 0 --seed 1 \
  --center --yaw 0.6 --pitch 0 --time 0 --weather 0 --frames 240 --perf \
  > "$out/capture.log" 2>&1
```

The game exited 0 and reported a saved frame. The original PNG is at the local
path above, SHA-256 `a445ab08617c9abb46cb7104dd4beb4b35d53b334df5524b31a9ddce46971d05`.
The image in this document is a full-resolution compressed review copy. Use the
original PNG for pixel comparisons.

## Timings

The game reported **17.86 ms** mean CPU update and render time across all 240
frames. It reset its section counters after 30 warm-up frames and reported
the remaining 210 frames. Selected section means are below. Sections overlap.
The wall timer ends after the report on the final frame, so its reported mean
omits that frame's wall duration.

| Section | Reported ms/frame |
| --- | ---: |
| Frame (wall) | 17.287 |
| Render | 14.589 |
| World pixels | 10.555 |
| Prepare viewmodel | 6.191 |
| GPU wait and readback | 3.807 |
| GPU-side world pass | 1.565 |
| EndDrawing (GPU and swap) | 2.727 |

This is one run of one scene. The profiler reports averages. [All 28 section timings](A06-perf.txt) · [Environment](A01-environment.md)
