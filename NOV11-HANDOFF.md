# NOV11 handoff

_Updated 2026-11-11 10:55 PST. A new session reads this first._

## The request (user, 2026-11-11)
Workflow: draft -> 2 subagent reviews (one given the draft's context, one cold) -> build -> the same 2-reviewer loop once more.
1. Some gun sights cannot be seen through.
2. Loadout tab: the bottom bar covers some guns.
3. Two bullet trails per shot; remove one.
4. On some guns the laser beam shows through the gun.
5. Building generation: stairs can block doorways, random missing walls; each building should be unique.
6. General quality: make the game look and play far better.
The user wants questions asked instead of assumptions, a rough time estimate, and this file kept current.

## State
- Phase: review round 1 done (both reviewers); the draft has a "Revisions after review round 1" section that supersedes the text above it. BUILD in progress.
- Build order and status: item 2 DONE (v11.62.3: kit strip moved to the centre column, scroll bars on gun lists, test `the_kit_summary_never_covers_a_gun_list`), 3 DONE (v11.62.4: `Tracer` replaced by world-space `SpentStreak`; `Bullet.ox/oy/oh/trail`; `Game::drawStreak`, `leaveStreak`, `streakLength`; new `--fire` screenshot flag; seen in screenshots), 4 DONE (v11.62.5: `RasterOut.keepDepth/invZ`, `m3::visibleRuns`, `Game::laserBeamShown`; seen in screenshots on right/left/under rails), 1 DONE pending commit as v11.63.0 (ghost rings on SCAR-H/UMP45/MP7/Vector/M1014/MP5, PKM notch, Remington comb, holo/reflex/micro/prism windows, `clearScopePicture` and `clearSightLine` in GunModels.cpp with `Params.aimed`, handgun reflex uses the micro model, `tools/sightcheck.sh`, test `every_sight_can_be_seen_through_when_aiming`; all seen in screenshots), 5a + 5b DONE pending commit as v11.63.1 (baseline over 9 layouts x 12 seeds: 330 of 1060 flights crowded a doorway, 152 cut a floor; now 0 and 0 over 60 seeds, with 7% fewer staircases. `findStairSpot(b, upHere, out)` requires `openingsCrowdedByStair == 0` and no loss of `reachShare`; `makeFloor` sets `keepClear_` (the stair hall) which `subdivide` never splits through, retries 30 layouts, then falls back to one open floor; `landingOpens` needs 90%. Tests `stairs_never_crowd_a_doorway_or_cut_a_floor_in_two`, `building_shells_have_no_missing_walls` (1158 shells, no gaps in the map data: the missing walls were the stairwell cuts through upstairs partitions)), 5c, 5d, 6a-6d. One version per item, pushed. After the build: a second 2-reviewer round (one with the draft, one cold).

## User decisions (2026-11-11)
- Trails: keep the world streak that follows the bullet; remove the instant muzzle-to-crosshair line.
- Sights: user not sure which; check all.
- Buildings: vary footprint, purpose and outside look (all three).
- Item 6 priority: gunplay feel, enemies and AI, world visuals, menus and HUD.

## Findings (code read, nothing run yet)
- Item 2: `src/ui/Menus.cpp` `kListBottom[1] = 700` (secondary gun list) but the "YOUR KIT" panel is drawn at y 636-690, x 50-790, over the same column (`drawLoadoutTab`, "bottom strip"). Fix: end the list above 636 (clicks use the same constants, `updateLoadoutTab`).
- Item 3: `Game::drawTracers` (`src/game/GameGunRender.cpp`) draws (a) `tracers`: a screen-space muzzle -> crosshair line spawned in `GameCombat.cpp` ~line 317, and (b) a world-space streak behind each `bullets` entry once it has flown 120 units. Which to keep: asked.
- Item 4: `Game::drawViewmodel` (same file, "A laser sight") draws the beam as a 2D line from the projected `gun.laserLens` to the screen centre after the gun is drawn, with no depth test against the gun. Fix idea: hide the part of the beam that is behind the gun's rasterised pixels (`vmPrep->out` has the gun's coverage; check whether it keeps depth).
- Item 5: stairs are placed by `MapGenerator::findStairSpot` / `stairClearance` (`src/world/MapGenerator.cpp` ~1393-1450); late in the search it only avoids walls, not doorway approaches. `cutStairwell`-style code (~1284-1312) removes walls and doors that touch the stairwell hole on the other level: a likely source of "missing walls".
- Item 1 (seen in screenshots): solid-plate rear sights hide the target on SCAR-H (10), MP7 (14), UMP45 (15), Vector (17), M1014 (23); MP5/SMG (2) has a big drum; Remington (3) an orange slab. The 2x prism (attachment 32) window is solid black. On the SCAR-H the rear iron plate stays up in front of red dot / holo / micro dot / reflex. The front post shows inside ACOG / 4x / 6x / LPVO on the M4.
- Sweep commands: `build/fpsgame --screenshot X.png --primary W --aim --outside --seed 3 --frames 45` (secondaries: `--secondary W --weapon 1`); optics: add `--attach W OPTIC 0 0 0 0 0`. About 6 s each; run with `xargs -P 5`.

## Tooling notes
- The Read/Write tools fail on this folder (narrow no-break space in its name). Use Bash with `cd ~/Downloads/FPS*/`.


## Review round 1, cold reviewer (static read, nothing run) - useful findings
- Item 1: `tools/modelgen/assets/attachments/prism.py:14` housing box is never bored (ACOG bores its own, `acog.py:18`); `addScopeThrough` (`GunModels.cpp:228`) keeps the housing's rear face. Fix: cut a tube through the housing, regenerate. HOLO and REFLEX have solid "glass" boxes on the sight line (`holo.py:25`, `reflex.py:20`); glass is exported with alpha 1.0 (`tools/modelgen/mg/asset.py:178`) and the loader drops alpha (`GltfLoader.cpp:370`). Fix: rim-only lens or carry a low alpha (`Raster3D.cpp:252` blends below 250). Plate rear sights are in the gun scripts: `ump45.py:33`, `mp7.py:30`, `vector.py:30`, `scar_h.py:32`, `m1014.py:46` (hole at 42 mm, sight line 40 mm), `mp5a3.py:43` (drum top on the sight line, no notch). Model-file guns keep their irons under an optic because the body mesh is one piece (`GunModels.cpp:1664`; only built-in guns lower the post, `:1638`): export sights as a separate part and skip it when an optic is fitted.
- Item 3: rounds fly 9600 u/s (about 160 units a frame), so with the 120-unit offset a hit inside about 160 units is never drawn. A blocked muzzle starts the round at the eye (`GameCombat.cpp:272`): start the streak about 30 units out, clamped to the barrel's world position. Keep a dead round's last segment one frame. Shotgun: one streak per pellet, lower alpha. Stale: comment at `GameGunRender.cpp:119`, KNOWN_ISSUES line 34.
- Item 4: `RasterOut` holds RGBA only (`Raster3D.h:15`).
- Item 5 stairs: `findStairSpot` skips `canPlace` after try 300 (`MapGenerator.cpp:1427-1438`), clearance reaches 0; arches are only checked in the 14-unit side strips (`:1448`) while rails run the flight's length (`:1337`); no ground-floor connectivity check (`landingOpens` only for the new floor, `:1643`); upper-floor rooms ignore the stair (`:1617`); `attempt >= 11` accepts a floor that failed `landingOpens`; doors are locked at random after the check (`:1641`). Missing walls: `carve` bites the stair hole and four clearance rectangles out of partitions (`:1619-1627`); it deletes doors and arches but leaves their gaps (`:1311-1313`); pieces under 12 units are dropped (`:1299`, `runX` `:923`). Suggested fix: choose the stair first and give it to `subdivide` as a fixed stair-hall room.
- Item 5 footprints: rectangles assumed in `GameFloors.cpp:191,197,272`, `GameLevels.cpp:208,395`, `GameWorld3D.cpp:595,1342,1414`, `MapGenerator.cpp:1604-1607`, `onEdge` (`:1513`). Wings via the existing `noWallMask`; only the main wing is a `BuildingInfo` with floors. Roof meshing of annexes unchecked.
- Item 6: no muzzle light; all impacts are the same orange oval (`GameGunRender.cpp:103-116`); no flinch state (`stun` only widens aim, `GameActors.cpp:1162`); hit marker only in classic HUD (`GameHud.cpp:241`); gun lists have no scroll cue.
- Item 2: the reviewer read the bar as the button row at y 722; the screenshot shows the "YOUR KIT" panel (y 636-690) over the last secondary rows. Screenshot evidence stands. Also add a scroll cue to the gun lists.

## Working notes
- `make test` takes about 6 minutes: run it once per cycle.
- Edits: the Edit tool cannot open this folder; use a Python replace script through Bash.
- Screenshots need the display awake: if they fail with "no display available", run `caffeinate -u -t 90 &` first.
- Open after 1a: the M82's receiver top shows in the bottom fifth of its scope picture (centre clear); 1b is done another way: irons near or above a fitted optic's sight line are dropped while aiming (`clearSightLine`), so no separate sights part was needed.
- Run one test: `build/tests <part of its name>` (seconds, not 6 minutes). `SIGHT_REPORT=1` prints the open radius for every gun and optic; `STAIR_SEEDS=N` widens the stair audit.

## Plan for 5c (purpose and outside look) - not started
- One hook: `MapGenerator::building()`. For a generated building with rooms (zone Interior), pick a style from the seed: a purpose (office, house, shop, clinic, bar, workshop, storehouse) and a look number 1..7, never the same pair as the last two buildings.
- Look: bits 0..2 of `wallTint` are free on Brick / Concrete / Plaster walls (cars and rocks use them for their own paint). Put the look number there through `runTint_` for the outer shell. In `src/game/GameWorld3D.cpp` `wallLook` (about line 567) the colour is picked per wall piece from a hash, so one building is a patchwork of shades: when the look bits are set, pick the colour from an 8-entry palette by look instead, the same for the whole building.
- Purpose: add `kind` to `Room` (`MapGenerator.h`), set it in `subdivide`, and switch on it in `furnishRooms` (today: desks, a cooler, carpet for every room). Reuse `warehouseRacks`, `cubicles`, `placeCover` kinds (kCrates, kBoxes, kBarrel, kCooler), `WallMat::Rack`, `WallMat::Desk`, the two carpet paints. Purpose also sets the room size passed to `subdivide`.
- 5d footprints: wings built with the existing `noWallMask` argument of `building()`; only the main rectangle is a `BuildingInfo` with floors.
- Guard: `stairs_never_crowd...` and `building_shells_have_no_missing_walls` must stay at zero; add a test that neighbouring buildings differ in look or purpose.
