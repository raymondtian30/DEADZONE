# Compound frame times on Apple M3

Measured November 18, 2026 on Mac15,12, 8-core M3 GPU, 8 GiB unified memory,
macOS 26.6.2, built-in 60 Hz Retina panel, AC power. Five pairs of fresh
processes, alternating legacy then Metal. The test suite was paused for this
measurement. Both runs used the layout 0 seed 1 Compound geometry, A06's eye
(4020,4380,85), yaw 0.6, pitch 0, centered projection, logical 1200 × 800
(focal 781.935), and a physical 2400 × 1600 target. Metal uses the S15 axis
conversion and the same vertical field of view. Its horizontal convention is
mirrored relative to the game.

Each process rendered 240 frames. Summary values use frames 31–240. Median
uses the middle pair. p95 and p99 use nearest rank within each run. All times
are milliseconds from the host monotonic clock.

| Backend | Run | Median | p95 | p99 | Max |
|---|---:|---:|---:|---:|---:|
| Legacy | 1 | 19.917 | 22.294 | 22.543 | 22.928 |
| Legacy | 2 | 19.933 | 22.222 | 23.944 | 27.378 |
| Legacy | 3 | 20.688 | 22.836 | 23.471 | 23.566 |
| Legacy | 4 | 20.244 | 22.780 | 24.092 | 26.735 |
| Legacy | 5 | 19.717 | 22.025 | 23.039 | 24.161 |
| Metal | 1 | 8.273 | 9.333 | 9.556 | 9.967 |
| Metal | 2 | 8.214 | 9.378 | 9.675 | 14.508 |
| Metal | 3 | 8.227 | 9.409 | 9.528 | 9.591 |
| Metal | 4 | 8.222 | 9.432 | 9.623 | 10.045 |
| Metal | 5 | 8.218 | 9.484 | 10.465 | 11.039 |

The Metal first-frame intervals were 45.5, 40.4, 39.2, 40.5, 39.1 ms.
These include first use and rendering. Shader compilation was logged. Driver
cache state and isolated compile latency were unmeasured.

## What ran

Legacy used the A06 command with --fixed-step --perf. The governor receives
1/60 second on every update and stays at 2×. The game renders a 2400 × 1600
single-sample world, resolves to 1200 × 800, reads pixels back to the CPU,
and composites effects, actors, weapon and HUD. The default framebuffer
reported 4× MSAA and CGL swap interval 1. Wall timing includes simulation
through EndDrawing. Screenshot export occurs after the final interval.

Metal used the pinned v3.0.0 PBS pipeline and the S08 map export. It drew
290,358 static opaque triangles with neutral PBS materials and a directional
light. It used a solid background, with fog, cascaded shadows and point lights
disabled. It omitted cutouts, glass, simulation, animated actors, weapon, HUD,
lens effects and CPU readback. The camera rendered directly to a single-sample
drawable. The OGRE window reported vsync disabled and interval 1, and the
native layer reported display sync enabled and a three-drawable limit.
Wall timing spans messagePump and renderOneFrame and includes drawable
backpressure. No per-frame GPU completion fence or display timestamp was used.

These timings describe different workloads. They establish neither complete
game performance nor acceptance against A10. The owner decision remains open.

## Reproduction

Run the A06 command with --fixed-step added. In the S02 scratch root run
`bash s17/build.sh`, then
`DYLD_LIBRARY_PATH=metal-ninja/lib/macosx s17/s17-window clear`.
Alternate the two commands five times. Raw legacy logs are in
build/ogre-baseline/followup/s17-legacy-{1..5}.log and Metal logs in scratch
s17/trial-{1..5}.log. The Metal warm-up frames are included in the attached
data. Legacy prints measured frames only. [Frame samples](S17-frames.csv)

## S25 correction

Added November 18, 2026 after the [S24 review](S24-validation-review.md).

- **The Metal interval is presentation cadence, not render cost.** Each Metal run's 210 measured intervals sum to 1,748.8–1,750.0 ms, which is 120 per second, two submissions per 60 Hz refresh. Most intervals fall between 7.9 and 8.6 ms; occasional 9–10 ms intervals are offset by shorter ones. The table above therefore does not estimate Metal rendering cost. S25 measured the GPU time of each frame's command buffer instead: 2.14–2.23 ms median for this opaque fixture. [S25 measurements](S25-dispositions.md#s25a--new-measurements)
- **Undisclosed runs.** Two earlier Metal runs exist in the scratch tree. `s17/calibration.log` came from an earlier build and averaged 12.83 ms over frames 31–240; the difference was not investigated. `s17/protocol.log`, the S16 protocol run, averaged 8.33 ms, and its first frame took 240.6 ms, probably with a cold shader cache. Those first-frame figures are not in the table above.
- **Run conditions.** No power log was kept for these runs, and the ten processes ran back to back in about 45 s on a fanless host. In S25, legacy medians of 34–64 ms coincided with back-to-back runs and, in a later session, with Low Power Mode and heavy background load, so S25 logged power state and idled 45 s before every timing run.
- **Anti-aliasing.** The legacy default framebuffer used 4× MSAA; the Metal drawable was single-sample.
