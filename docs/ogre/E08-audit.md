# E08: E01 consumer list audited against source

The `game-reviewer` subagent ran the audit on branch `ogre-migration` (2026-11-21), on the working tree after E06a and E07. It repeated the E01 search (`occluded(`, `depthFor(`, `restoreNearer(`, `pixelHidden(`) and also searched for reads of `pixDepth`, `groundDepth`, `floorDepth`, `worldRgba`, `renderWorldGpu` and `finishWorldGpu`.

## Result

Every call site falls inside a function that E01 lists. The exceptions are the legacy GPU wait and readback and the `worldRgba` post-processing; E07 covers both. The OGRE path never reaches a legacy consumer:

- `Game::render` and `renderBackdrop` are called only from `src/main.cpp`.
- The OGRE UI calls `drawHUD(canvas, true)`. That call adds `drawSmokeVeil` and `drawWorldInteractionHints`. `drawDoorHints`, which calls `occluded`, runs only on the legacy branch.

`occluded` reads `zbuffer`, which only the legacy renderers fill. If OGRE called it, it would read stale values and never hide anything. The new headless test `ogre_hud_does_not_use_the_legacy_depth_buffers` now guards this.

| Consumer | Status |
| --- | --- |
| `drawItemDrops`, `drawGrenades` | Replaced by `worldsprites::append` (E03). The detailed grenade model belongs to C08. |
| Pickup prompt | Replaced by `drawWorldInteractionHints`: a 2D `los` from the eye plus `w3d::project`. Low cover hides it, which is stricter than legacy. |
| `drawDoorHints` | Replaced by `drawWorldInteractionHints`, gated by `doorInFront` (the interaction ray must hit this door first). Door panels are `worldsprites::doors`. |
| `drawFireballs`, `drawSmoke`, `drawParticles`, `drawStreak`, `drawTracers`, `drawTrajectory`, sniper glint and beam | Replaced by `Game::appendWorldEffects` (E04). Glass ordering is E06 and E06a. The smoke veil is drawn by `drawHUD`. |
| `drawWeather` (`pixelHidden`, and a direct `pixDepth` read) | Deferred to F02 (weather). OGRE has no rain or splashes yet. |
| `drawThirdPersonPlayer`, `drawOneEnemy`/`drawSoldier3D` (`restoreNearer`, `depthFor`) | Deferred to C02–C04 and C09. |
| Enemy awareness marker (`drawAlertMarker`) | **Missing on OGRE.** E01 assigned it to "C", but no C block named it. It is now **C09a**. |
| `drawHeli`, `drawRopes` | Deferred to C08. |
| `restoreNearer`, `depthFor` | Legacy only: OGRE has real scene depth (E07). |
| `renderWorldPixels` (GPU wait and readback), `renderScene`/`applyAimFocus` (`worldRgba`) | Legacy only (E07). The ADS focus blur is F05. |
| `renderWorldCpu` | Legacy and `tools/lensview` only. |

## Gaps and where they went

- **Awareness marker:** new block **C09a**.
- **HUD guard:** the headless test above.
- **E01 text:** additions appended to `E01-depth-consumers.md`.
- **Lean roll:** checked in source. `w3d::View`, `fillWorldCamera` and `OgreWorld::setCamera` carry no roll, so the Metal view does not roll when leaning, and neither do the prompts: they agree. The missing roll itself is a gap against legacy (`applyLeanRoll`). It is now **E08a**.
