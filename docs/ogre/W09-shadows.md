# W09 — Sun shadow cascades and bias

## Legacy

One 2048 depth map covers 3,800 units around a point 950 units ahead of the eye (`kShadowHalf` 1,900, `kShadowDepth` 3,500), about 1.9 units per texel. It is snapped to whole texels and filtered with 3×3 PCF at a depth bias of 0.0015. The pass draws the solid static mesh, the whole dynamic mesh (car glass included), soldiers and leaf cards with their alpha cut. Static panes are not drawn into it. The final shadow is `mix(1, shadow, View::sunShadow)`.

## What changed

- [ShadowPlan.h](../../src/platform/ogre/ShadowPlan.h) defines the shadow maps: parallel-split shadow maps (PSSM) out to legacy's 1,900 units, λ 0.95.
  - The near split gets a 2048 map and the farther splits 1024 each, in one atlas. For three splits this is S12's layout: 2048 at (0,0), 1024 at (0,2048) and (1024,2048).
  - `--shadow-splits N` (Metal build only; legacy ignores it) selects 0 (off), 1 (one focused map) or 2–4 (PSSM). The default is 3.
  - `main.mm` builds the shadow node from the plan for every mode, which replaces W05's fixture-only focused node.
- PBS filters with 3×3 PCF, as legacy does.
- The sun casts shadows. Static glass casts none; dynamic meshes cast, as in legacy.
- `View::sunShadow` reaches the shader through `WorldListener`'s pass buffer (`dzGrid1.y`). The world piece applies legacy's `fShadow = mix(1, fShadow, strength)`.
- **GPU timing.** `MetalCanvasPass` records each frame's command-buffer GPU span (`GPUEndTime − GPUStartTime`). `--perf` captures print the median and p95 after the warm-up frames. OGRE commits one command buffer per frame (P00), so this is the whole frame's GPU time. Per-cascade cost comes from the differences between runs at 0, 1, 2 and 3 splits.

## Evidence

- Headless tests:
  - `ogre_sun_shadow_splits_share_one_atlas_without_overlap`: atlas bounds and no overlap for 1–4 splits, and S12's layout for 3.
  - `the_launcher_takes_the_sun_shadow_split_count` (UI tests).
- `make test MESH_REFERENCE_REQUIRED=1` passed: 440 tests with 0 failures, UI 14/0 and sound 3/0, and the mesh manifest is unchanged. `make ogre-ui-test` passed 2/0. `make ogre` builds.
- **Metal (2026-11-20, Apple M3, rebased onto W08).** The merged shader pieces compile and run.
  - **Fixtures.** Each was compared with legacy at seed 1 with `--fixed-step`: near (layout 0, pitch −0.55), far (layout 7 centre), indoors (layout 2 staircase: no sun through roofs) and foliage (layout 5 centre, and W05's `--foliage-fixture`).
    - The container's shadow matches legacy's darkness. Shadowed ÷ sunlit paving is 0.80 with three splits against legacy's 0.84; with sun shadows off it is 1.13.
    - The lamp post's thin shadow starts at its base. Leaf-card shadows keep their cut-out.
    - A lighter rectangular band on layout 0's near ground appears with shadows off too, so it is not a shadow effect (W13d).
  - **Acne.** PSSM left concentric acne rings on flat ground. That is measured as high-pass energy on the foliage fixture's plane: 1.24 with three splits against 0.16 for W05's focused map. Tuning:
    - three times OGRE's per-material constant bias (`ShadowPlan::kConstantBiasScale`, set on every split) brings it to 0.074;
    - shadows stay attached: the container ratio is 0.797 and the lamp shadow still starts at the base;
    - the normal-offset bias (168 or 400) made no difference.
  - **Crossing split boundaries.** The camera was backed away from layout 7's centre by 0, 200, 450, 800 and 1,200 units, legacy and OGRE each. Shadows stayed present, attached and seamless as their casters moved through the splits.
  - **GPU time per split.** Layout 0's A07 view, 300 frames with 30 warm-up frames, `--perf`, first series:

    | Splits | Median | p95 |
    | --- | --- | --- |
    | 0 | 7.67 ms | 8.00 ms |
    | 1 | 9.02 ms | 9.34 ms |
    | 2 | 9.92 ms | 10.13 ms |
    | 3 | 10.73 ms | 10.92 ms |

    So the 2048 split costs 1.35 ms, and the second and third splits (1024 each) 0.90 ms and 0.81 ms: 3.07 ms for all three. Repeats agreed within 0.01 ms. A later series after the bias change was bimodal (medians 4.0–7.1 ms, p95 8–11 ms), the GPU clocking that S22 also recorded. Its medians are not comparable, so a controlled measurement belongs to V07.

![Fixtures, legacy left: near, far, indoors, foliage](W09-fixtures.jpg)

![Moving away across split boundaries, legacy top](W09-split-crossing.jpg)

![Leaf shadows after the bias change](W09-foliage-bias.jpg)
