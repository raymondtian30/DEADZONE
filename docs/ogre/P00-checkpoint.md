# P00 Metal checkpoint

The S25 Compound fixture uses OGRE-Next v3.0.0 on the M3 at 2400 × 1600, one sample, with fog, three sun-shadow splits, 32 point lights, cutouts and glass. This experiment adds eight shadow-casting soldier bind meshes (6,430 triangles each) and a camera-relative M4A1 (8,920 triangles). Actors rotate and the rifle bobs. The following capture shows their screen coverage. The rifle uses the same camera and depth buffer as the actor stand-ins.

![Combined fixture with soldiers occupying two rows and rifle in the foreground](P00-scene.png)

The control and all three variants use the same executable. The actor-only and rifle-only variants isolate each load. Each launch starts after 45 seconds idle on AC with Low Power Mode off. The timer waits for the Metal command buffer every frame. Discard frames 1–30 and summarize the following 210 GPU spans; reject missing samples or extra commits. The P00 allowance is 16.7 ms. The margin is that allowance minus the loaded median GPU time in each repetition. Production skinning, final materials, UI and post-processing still need their own measurements.

[Reproduction inputs](spike-inputs/p00/README.md) · [S25 serial-timing rationale](S25-dispositions.md) · [Owner decision](S26-decision.md)

## Result

P00 passed on the median GPU criterion. With both loads, the three medians were 14.205, 14.097 and 13.842 ms. The smallest median headroom was 2.495 ms (14.9%). The third run's p95 reached 17.273 ms and its worst frame reached 20.319 ms. The remaining frame budget varies, and effects or UI could consume it. The three controls ranged from 13.739 to 13.983 ms. Adding both loads changed the paired medians by +0.466, +0.114 and −0.123 ms. Run variation prevents assigning a precise incremental cost to each load.

[All twelve runs with per-feature tails](P00-timings.csv). Each supplied 210 valid warm samples with zero extra command-buffer commits. The host reported AC power, Low Power Mode off and no thermal warning for every run. Chrome remained open during this session. Raw logs and conditions are in the scratch root under p00/measured.
