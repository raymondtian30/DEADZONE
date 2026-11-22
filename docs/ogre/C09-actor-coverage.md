# C09: actor coverage on the OGRE frame

Date: 2026-11-22. Branch `ogre-c09-c10`, from `ogre-migration` a5833bd.

The OGRE game frame (`src/platform/ogre/main.mm`, `syncWorld`) never calls `Game::renderScene`. It sends the world
through `Game::syncDynamicMesh` and draws the HUD with `Game::drawHUD(canvas, true)`. Everything legacy draws only in
`drawEnemies` / `drawOneEnemy` / `drawThirdPersonPlayer` (`src/game/GameActorRender.cpp`) therefore needs an OGRE
path. This record lists each legacy CPU actor path and its OGRE path or documented reason.

| Legacy path (GameActorRender.cpp) | OGRE path | Status |
|---|---|---|
| Soldiers on this floor, posed (walk, run, idle, crouch, aim) | `appendSoldiers` → `OgreWorld::setSoldiers` (C03) | done |
| Third-person player | `appendSoldiers` third-person block (C03) | done |
| Bodies along their ragdolls, with the dropped rifle | `appendSoldiers` (C04) | done |
| Body fade-out over the last `BODY_FADE_TIME` s (`pose.alpha`) | `SkinActor::alpha`; per-slot `world/soldier/fade/N` datablock (PBS `Fade`), no shadow while fading (C09b) | done |
| Hit flash (`pose.flash`: skin white) | `appendSoldiers` sets `look.skin = pal::White` while `enemy.flash > 0` (C09c); one cached body mesh per flashed look | done |
| Street soldiers seen from an upper floor (`groundBelow`, outside the footprint, drop +1) | `appendSoldiers` C09d loop, a storey below | done; legacy needs a broken pane, OGRE draws the glass, so they show through whole panes too |
| Soldiers on the floor up or down the stairwell (drop `-otherDz`, in this building, within 1100 of a well) | `appendSoldiers` C09d loop | done |
| Upper-floor soldiers seen from the street (`uppers_`, drop -1) | `appendSoldiers` C09d loop | done |
| Soldiers walking a flight to this floor (`transitOnFlight`, drop `-rise`) | `appendSoldiers` C09d loop | done |
| Rope soldiers (`drawRopes`) | `Game::appendRopers` | C08d (other session) |
| Awareness marker (`drawAlertMarker`, after `occluded`) | `worldActorMarks` + `drawWorldActorMarks` in the shared-depth HUD: head point through `w3d::project`, gated by `partlyVisible`, this floor only (C09a) | done |
| Sniper scope glint and laser | the same marks, `drawSniperGlint` (shared with legacy) (C09e) | done |
| Flat sun shadow and night blob (`drawSoldierShadow`) | OGRE sun shadows from the skinned items | replaced |
| Night dimming, lamp light, flashlight boost (`pose.brightness`) | OGRE lighting (uv1 world material, lamps, flashlight) | replaced |
| Fog fade of far soldiers | OGRE world fog | replaced |
| Glass tint over soldiers (`tintBehindGlass`) | OGRE blends the glass over them | replaced |
| Blood pool under a body (CPU frames only) | GPU floor paint | already GPU |
| Close-up detail for the two nearest (`maxDetail`) and corpse cull under 55 units | one GPU bind mesh, no CPU detail levels; nothing to cull | not needed |
| Dead enemy without an active ragdoll | none: `killEnemy` always starts the ragdoll | not applicable |
| Civilians | the game has none | not applicable |
| Surrender pose | the game has none (C03) | not applicable |

## Known limits, carried to C10

- No distance LOD: every soldier within `VIEW_DIST` is the full skinned body (legacy GPU: 850, then CPU sprites).
- Per-region materials: the body's material id per vertex (`v.mat % 64`), colours per region; no per-region roughness.
- Markers are judged by walls (`partlyVisible`), not by the GPU depth: a car or crate fully hiding a soldier still
  shows his marker. Legacy's `occluded` read the CPU depth, which OGRE does not read back (E07).
- A fading body uses a blended datablock that still writes depth, so it can hide parts of itself while it fades.

## Evidence

- Tests: `ogre_sink_flashes_a_hit_soldier_and_fades_an_old_body`, `ogre_frame_marks_aware_soldiers_and_a_sniper_glint`,
  `ogre_sink_shows_soldiers_on_other_floors` (`tests/test_main.cpp`).
- Tests fail when their feature is disabled (checked by turning off the C09d loops, the flash and the alpha one at a
  time) and pass with it: full `make test` 465 tests, 0 failures.
- Metal, Apple Silicon, 2400 x 1600: `build/fpsgame-ogre --screenshot marker-fire.png --layout 0 --seed 1
  --frame-enemy --fire --frames 300 --fixed-step` shows the orange alert "!" over the soldier's head
  ([crop](C09a-marker.jpg)).
- Metal `--ragdoll-check DIR`, new fade stage: mean colour distance from the clear frame over 94204 body pixels is 318
  solid, 166 at alpha 0.5, 34 at alpha 0.1, and 318 again when the slot goes back to a whole body
  ([alpha 0.5](C09b-fade.jpg)).
- Not captured on Metal: soldiers on other floors (C09f), the hit flash and the sniper glint (the glint shares the
  marker's placement, which the test checks).
