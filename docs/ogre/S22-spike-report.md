# OGRE-Next Metal spike report

**Decision pending, November 18, 2026.** Keep OGRE-Next v3.0.0 as the candidate for review. On an Apple M3, the scratch application presented an exported Compound map, cast directional shadows, displayed 24 point lights and compiled a custom height-fog shader. Those features were exercised in separate fixtures. The open decision is whether that rendering path warrants integrating the rest of the game and maintaining a separate web renderer. [Migration plan and decision gates](../../OGRE-PLAN.md#scope-and-decision-gates)

## Reproduce the Metal build

1. From the external scratch root, fetch the pinned engine, dependency package and SDL revision and create the CMake 3.31.6 environment. Use the S02 engine feature flags. [Revisions and license](S01-source-selection.md) · [Scratch root, checkout and configure commands](S02-scratch-build.md)
2. On the tested Command Line Tools installation, the Xcode generator failed. Put the scratch tools/bin on PATH, install the dependencies with Unix Makefiles, arm64, RelWithDebInfo and the Foundation linker flag, then apply S03a-generator.patch from the engine checkout. Configure the engine in metal-ninja with Ninja 1.11.1.4 and RelWithDebInfo. Build from the scratch root with `tools/bin/cmake --build metal-ninja --parallel 6`. [Generator repair and verified targets](../../OGRE-HANDOFF.md#s03a-completion-record--2026-11-17)
3. Copy engine/Samples/Media/Hlms into the tutorial bundle’s Contents/Resources/Hlms and set DYLD_LIBRARY_PATH to the absolute metal-ninja/lib/macosx directory. Run Sample_Tutorial00_Basic, then build the standalone app with `bash s06/build.sh` and run s06/s06-window. The recorded runs rendered the blue tutorial window and green standalone window and exited cleanly on close. [Sample evidence](../../OGRE-HANDOFF.md#s05-completion-record--2026-11-17) · [Standalone lifecycle](../../OGRE-HANDOFF.md#s06-completion-record--2026-11-17)

## What appeared on screen

Paths in the table are relative to the external scratch root in S02. The S15 comparison and legacy baseline are also available in this repository. [Matched-camera fog comparison](S15-fog-comparison.jpg) · [Legacy Compound reference](A06-layout0-day-clear.webp)

| Fixture | Observation and scope | Scratch captures |
|---|---|---|
| Map and material | Layout 0, seed 1 yielded 290,358 opaque triangles in 19 groups. The upload excluded 12,886 cutout and 4,056 glass triangles. A separate brick wall used sRGB albedo, signed two-channel normals and linear roughness. [Map validation](../../OGRE-HANDOFF.md#s10-completion-record--2026-11-17) | s10/map.png, s11/inputs.png, s11/brick.png |
| Directional shadows | A three-split PSSM sun cast the wall silhouette onto a plane. Disabling the shadow node cleared it at the same camera. Moving through split boundaries remains untested. [Settings](../../OGRE-HANDOFF.md#s12-completion-record--2026-11-17) | s12/shadow.png, s12/no-shadow.png |
| Clustered lights | A perspective view showed four rows of six colored pools. Removing the lights darkened the plane. Forward+ used 16 × 8 screen tiles, 24 depth slices and a limit of 96 lights per cluster. [Light fixture](../../OGRE-HANDOFF.md#s13-completion-record--2026-11-17) | s13/lit.png, s13/off.png |
| Height fog | The PBS custom_ps_posExecution hook produced diagnostic magenta on color geometry. The replacement piece integrated height density and forward sun scattering with fixed weather and eye height. At the matched camera the distant fence faded while foreground silhouettes remained distinct. The comparison mirrors Metal horizontally to reconcile screen-right conventions. [Hook](../../OGRE-HANDOFF.md#s14-completion-record--2026-11-17) · [Fog inputs and captures](../../OGRE-HANDOFF.md#s15-completion-record--2026-11-17) | s14/diagnostic.png, s15/legacy.png, s15/off.png, s15/fog.png |

## Timing and interpretation

Five interleaved pairs ran on the M3, on AC, at the A06 camera and 2400 × 1600 physical resolution. Each process discarded 30 warm-up frames and measured 210. The table gives the range of each within-run statistic in milliseconds. [Method, reproduction commands and per-run results](S17-compound.md) · [Raw samples](S17-frames.csv)

| Host frame interval | Median | p95 | p99 |
|---|---:|---:|---:|
| Legacy game | 19.717–20.688 | 22.025–22.836 | 22.543–24.092 |
| Metal opaque fixture | 8.214–8.273 | 9.333–9.484 | 9.528–10.465 |

The legacy interval included simulation, readback, effects, actors, weapon, HUD and presentation. Metal submitted a single-sample neutral opaque map and directional light with shadows, clustered lights and fog disabled. The Metal timer included drawable backpressure and had no GPU completion fence. Different work and presentation paths prevent estimating a full-game speedup from these numbers. Matched feature coverage, tail latency and peak memory remain acceptance questions. [Target probes](A11a-targets.md) · [Proposed budgets](A10-acceptance-thresholds.md)

## Platform decisions and remaining risks

- **Web.** The pinned release and the November 15 upstream revision both select GLES2 for Emscripten and skip building that renderer. S18 checked source and maintainer guidance. Browser execution remains untested. Retaining the existing raylib/WebGL2 classic raycaster is the option presented for owner approval. [Dated upstream evidence](S18-emscripten.md)
- **Linux.** SDL2/X11 with GL3Plus/GLX is the proposed first target. The GLSL fog port, driver behavior, presentation, clean-host packaging and XWayland remain untested. Vulkan/XCB has separate shader and packaging requirements. [Linux assessment](S20-linux.md)
- **Desktop integration.** SDL-owned window embedding, input/DPI, direct miniaudio, glyph metrics and final composed screenshot readback still need integrated checks. S19 exercised CPU image decoding and an RGBA PNG round trip. The renderer seam must account for existing CPU depth and readback consumers. [Platform ownership](S19-platform.md) · [Renderer inventory](A02-renderer-inventory.md)
- **Gameplay and visual parity.** The spike leaves actors, transparency, changing weather, post effects, weapons and UI to integration. The 108-case legacy baseline and fixed-step replay supply references. A11e still needs headphone listening after the recorded application-output gain check. [Baseline cases](A08/README.md) · [Replay](A11b-replay.md) · [Interaction and audio observations](A11e-fixtures.md)

S23 and S24 independently review architecture/platform and validation/performance respectively. S25 disposes of their findings and revises the estimate. At S26 the owner decides engine, budgets, web policy and go/no-go. S21a–c provide a bounded OGRE 1.x comparison if a specific Metal or customization failure emerges. Production integration requires S26 acceptance. [Evaluation blocks](../../OGRE-PLAN.md#s--isolated-ogremetal-evaluation)
