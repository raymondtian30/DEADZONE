# E07: No continuous scene readback in the OGRE frame path

Inspected on branch `ogre-migration` (2026-11-21), after E06a.

## Frame path

Each frame, the interactive loop in `src/platform/ogre/main.mm` runs `SdlInput::poll`, `GameUi::update` (which calls `Game::updateGame`), `syncWorld`, and `Root::renderOneFrame`. During that frame the canvas listener calls `GameUi::draw`, which calls `Game::drawHUD(canvas, true)`. A screenshot run (`runCapture`) uses the same steps.

- `Game::render`, `renderWorld`, `renderScene` and `renderBackdrop` are only called from the legacy `src/main.cpp`. They contain every CPU depth consumer that E01 lists: `occluded`, `pixelHidden`, `depthFor` and `restoreNearer`. They also contain the legacy GPU wait and readback (`renderWorldGpu`, `finishWorldGpu`) and `applyAimFocus`. None of these run on the OGRE path.
- `drawHUD(…, true)` adds only `drawSmokeVeil`. That function reads the smoke clouds and the eye position, never `pixDepth`, `groundDepth` or `worldRgba`.
- `syncWorld` only sends meshes to the GPU. It calls the game's `syncStaticMesh`/`syncDynamicMesh`, then `OgreWorld::setStatic`/`setDynamic`, which `map()` vertex and index buffers for writing.

## Remaining GPU-to-CPU reads (all on request)

| Site | When |
| --- | --- |
| `MetalScreenshots::readComposedFrame` | One `--screenshot` frame and the `--*-check` fixtures. The download is counted (see below). |
| `OgreWorld::readBackChecksums` | `--world-check` only (W03b). |
| `LightingCheck.mm` grid ticket and `waitUntilCompleted` | `--light-check` diagnostics only. |

## Guards

- Headless test `ogre_frame_sources_read_nothing_back`: outside the files allowed above, no OGRE platform source may name a read-back API.
- Runtime: `MetalScreenshots::downloads()` counts composed-frame downloads. At the end of every `--screenshot` run, `runCapture` prints `Frame downloads: N in F frames` and fails unless N is 1 (or 2 with the failed-export fixture), so none of the F−1 game frames read the scene back. Runtime trace (2026-11-21): a 120-frame layout 0 capture with `--blast` printed `Frame downloads: 1 in 120 frames`; `--hud-recovery` printed `2 in 120 frames`.
