# OGRE-Next Metal spike report

**Decision pending, November 18, 2026; revised after review in S25.** Keep OGRE-Next v3.0.0 as the candidate for review. On an Apple M3, the scratch application presented an exported Compound map, cast directional shadows, displayed 24 point lights and compiled a custom height-fog shader. Those features were exercised in separate fixtures. The open decision is whether that rendering path warrants integrating the rest of the game and maintaining a separate web renderer. [Migration plan and decision gates](../../OGRE-PLAN.md#scope-and-decision-gates)

## Reproduce the Metal build

1. From the external scratch root, fetch the pinned engine, dependency package and SDL revision and create the CMake 3.31.6 environment. Use the S02 engine feature flags. [Revisions and license](S01-source-selection.md) · [Scratch root, checkout and configure commands](S02-scratch-build.md)
2. On the tested Command Line Tools installation, the Xcode generator failed. Put the scratch tools/bin on PATH, install the dependencies with Unix Makefiles, arm64, RelWithDebInfo and the Foundation linker flag, then apply S03a-generator.patch from the engine checkout. Configure the engine in metal-ninja with Ninja 1.11.1.4 and RelWithDebInfo. Build from the scratch root with `tools/bin/cmake --build metal-ninja --parallel 6`. [Generator repair and verified targets](../../OGRE-HANDOFF.md#s03a-completion-record--2026-11-17)
3. Copy engine/Samples/Media/Hlms into the tutorial bundle’s Contents/Resources/Hlms and set DYLD_LIBRARY_PATH to the absolute metal-ninja/lib/macosx directory. Run Sample_Tutorial00_Basic, then build the standalone app with `bash s06/build.sh` and run s06/s06-window. The recorded runs rendered the blue tutorial window and green standalone window and exited cleanly on close. The patch, standalone app, timing apps and capture helpers are versioned with checksums in [spike-inputs](spike-inputs/README.md); the assembled recipe there has not been rerun from a clean root. [Sample evidence](../../OGRE-HANDOFF.md#s05-completion-record--2026-11-17) · [Standalone lifecycle](../../OGRE-HANDOFF.md#s06-completion-record--2026-11-17)

## What appeared on screen

Paths in the table are relative to the external scratch root in S02. The S15 comparison and legacy baseline are also available in this repository. [Matched-camera fog comparison](S15-fog-comparison.jpg) · [Legacy Compound reference](A06-layout0-day-clear.webp)

| Fixture | Observation and scope | Scratch captures |
|---|---|---|
| Map and material | Layout 0, seed 1 yielded 290,358 opaque triangles in 19 groups. The upload excluded 12,886 cutout and 4,056 glass triangles. A separate brick wall used sRGB albedo, signed two-channel normals and linear roughness. [Map validation](../../OGRE-HANDOFF.md#s10-completion-record--2026-11-17) | s10/map.png, s11/inputs.png, s11/brick.png |
| Directional shadows | A three-split PSSM sun cast the wall silhouette onto a plane. Disabling the shadow node cleared it at the same camera. Moving through split boundaries remains untested. [Settings](../../OGRE-HANDOFF.md#s12-completion-record--2026-11-17) | s12/shadow.png, s12/no-shadow.png |
| Clustered lights | A perspective view showed four rows of six colored pools. Removing the lights darkened the plane. Forward+ was configured with 16 × 8 screen tiles, 24 depth slices and a limit of 96 lights per cluster; this is the configuration call, and no run logged cluster occupancy or approached the limit. [Light fixture](../../OGRE-HANDOFF.md#s13-completion-record--2026-11-17) | s13/lit.png, s13/off.png |
| Height fog | The PBS custom_ps_posExecution hook produced diagnostic magenta on color geometry. The replacement piece integrated height density and forward sun scattering with fixed weather and eye height. At the matched camera the distant fence faded while foreground silhouettes remained distinct. This is a qualitative check by eye, at 1800 × 1200 with fixed weather; no luma metric was applied. The comparison mirrors Metal horizontally to reconcile screen-right conventions. [Hook](../../OGRE-HANDOFF.md#s14-completion-record--2026-11-17) · [Fog inputs and captures](../../OGRE-HANDOFF.md#s15-completion-record--2026-11-17) | s14/diagnostic.png, s15/legacy.png, s15/off.png, s15/fog.png |

## Timing and interpretation

S17 compared host frame intervals. S24 found that the Metal interval is display pacing: each run's 210 intervals sum to 1,750 ms, two submissions per 60 Hz refresh. It therefore says nothing about Metal rendering cost. S25 replaced it with GPU command-buffer time and thread CPU time, measured with cooled, interleaved runs on AC power with Low Power Mode off. [S25 method and full table](S25-dispositions.md#s25a--new-measurements) · [Original S17 runs](S17-compound.md)

| Three cooled runs, A06 camera, 2400 × 1600, frames 31–240 | Wall median | Wall p99 | GPU median | CPU median |
|---|---:|---:|---:|---:|
| Legacy game, `--fixed-step` | 19.82–20.18 | 22.80–26.16 | 0.67–1.91 (world pass, mean) | — |
| Metal opaque map | pacing | 10.18–18.14 | 2.14–2.23 | 0.55–0.57 |
| Metal combined fixture | 10.82–19.67 (serial) | 11.65–24.26 | 9.39–14.72 | 0.15–0.94 |

All values are milliseconds. The combined fixture adds 12,886 alpha-tested cutout and 4,056 blended glass triangles, a three-split PSSM sun, 32 point lights (the game's limit) and the custom fog piece to the opaque map. Its GPU time was bimodal: 9.39 ms in two runs, 14.72 ms in one.

- **Where the legacy frame goes.** Section means are nested. `renderWorldPixels` (15.3–15.7 ms) contains the GPU wait and readback (about 10 ms: 8.1–8.6 ms waiting on the fence for a world pass that took 0.7–1.9 ms of GPU time, plus about 1 ms of `glReadPixels`) and the CPU weapon raster (`prepare viewmodel`, 5.2 ms). `drawEnemies` adds 2.6 ms. Why the fence wait is so much longer than the GPU pass is unexplained. `prepare viewmodel` runs while the GPU draws the world, before the wait, so these times do not simply add up to a saving. OGRE would remove the readback, the wait and the CPU weapon raster.
- **What OGRE costs.** The opaque map alone takes about 2.2 ms of GPU time and under 1 ms of main-thread CPU time. Lighting, shadows, fog, cutouts and glass together raise GPU time to 9.4–14.7 ms, before actors, weapons, effects, UI and post-processing.
- **What this does not show.** The legacy and Metal rows are different workloads, so no full-game speedup follows from them. The legacy drawable used 4× MSAA and Metal was single-sample. Cold shader compilation adds about 310–470 ms to the first frame of the combined fixture (427–582 ms cold against 108–138 ms warm, 9 shader stages); the game will compile more permutations. The earlier S16 protocol run's first frame took 240.6 ms, probably also cold, for the opaque fixture.

## Budget status

A10's budgets are proposals for S26. This spike measured one case, Compound day clear, with three runs per backend instead of 108 cases with five runs each. [Proposed budgets](A10-acceptance-thresholds.md#proposed-performance-budgets)

| Budget | Status from the spike |
|---|---|
| P1 per-case regression ≤ +5 % | Not measured. S17's five legacy medians spread 4.9 %, S25's three cooled runs 1.8 %; the tolerance is close to run-to-run noise. |
| P2 median of case medians ≤ 16.7 ms | Not demonstrated. The combined fixture used 9.4–14.7 ms of GPU time alone, leaving 2–7 ms for everything it omits. |
| P3 p95 of case medians ≤ 20.0 ms | Not measured. |
| P4 per-case p99 ≤ 33.3 ms | Met for the fixtures only: combined serial p99 ≤ 24.3 ms. |
| P5 per-case worst frame ≤ 50 ms | Met for the fixtures only: combined worst frame ≤ 26.9 ms after warm-up. |
| P6 first launch, empty shader cache | Reported: first frame 427–582 ms, process start to first frame 949–1,160 ms for 9 shader stages (5 vertex, 4 pixel). |
| M1 peak footprint ≤ 2.5 GB | Fixtures 315–395 MB against legacy 1,307–1,326 MB; not a matched workload. |
| M2 RSS ≤ 1.3 GB | Fixtures 119–129 MB against legacy 611–737 MB; not a matched workload. |
| M3 growth over 10 level rebuilds | Not measured. |
| M4 GPU memory | Metal device allocation at exit 364–423 MB; OGRE's own memory statistics were not read. |

The A10 baselines come from variable-step runs at an adaptive world scale, while S17 and S25 used `--fixed-step` at 2×. Plan block A12 recaptures the baseline before any budget is applied.

## Platform decisions and remaining risks

- **Web.** The pinned release and the November 15 upstream revision both select GLES2 for Emscripten and skip building that renderer. S18 checked source and maintainer guidance. Browser execution remains untested. Retaining the existing raylib/WebGL2 classic raycaster is the option presented for owner approval. [Dated upstream evidence](S18-emscripten.md)
- **Linux.** SDL2/X11 with GL3Plus/GLX is the proposed first target. The GLSL fog port, driver behavior, presentation, clean-host packaging and XWayland remain untested. Vulkan/XCB has separate shader and packaging requirements. [Linux assessment](S20-linux.md)
- **Desktop integration.** SDL-owned window embedding, input/DPI, direct miniaudio, glyph metrics and final composed screenshot readback still need integrated checks. S19 exercised CPU image decoding and an RGBA PNG round trip. The renderer seam must account for existing CPU depth and readback consumers. [Platform ownership](S19-platform.md) · [Renderer inventory](A02-renderer-inventory.md)
- **Gameplay and visual parity.** The spike leaves actors, transparency, changing weather, post effects, weapons and UI to integration. The 108-case A08 sheets show the spread of the current game, but they were captured with wall-clock time steps, so actors and weather differ between runs; fixed-step replay was verified for one case. Plan block A12 recaptures them with `--fixed-step` as parity references. A11e still needs headphone listening after the recorded application-output gain check. [Baseline cases](A08/README.md) · [Replay](A11b-replay.md) · [Interaction and audio observations](A11e-fixtures.md)

S23 and S24 independently reviewed architecture/platform and validation/performance. S25 disposed of every finding, added the measurements above and revised the estimate. [Review dispositions and estimate](S25-dispositions.md) At S26 the owner decides engine, budgets, web policy and go/no-go. S21a–c provide a bounded OGRE 1.x comparison if a specific Metal or customization failure emerges. Production integration requires S26 acceptance. [Evaluation blocks](../../OGRE-PLAN.md#s--isolated-ogremetal-evaluation)
