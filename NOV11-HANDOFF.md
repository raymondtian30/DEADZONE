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

## State (updated 2026-11-11, mid item 5c)
- Pushed: v11.62.3 (item 2), v11.62.4 (item 3), v11.62.5 (item 4), v11.63.0 (item 1), v11.63.1 (items 5a + 5b). HEAD = v11.63.1, in sync with origin/main. Each was built, fully tested and looked at in screenshots.
- **In progress, NOT committed, does NOT compile right now: item 5c (every building its own look and use).** Files changed in the working tree: `src/world/MapLayout.h`, `src/world/MapGenerator.h`, `src/world/MapGenerator.cpp`, `src/game/GameWorld3D.cpp`, `tests/test_main.cpp`, `README.md` (already says version 11.64.0 and has the "Every building its own" paragraph), this file.
  - Compile error to fix first: `src/world/MapGenerator.cpp` "call to 'ownSeed' is ambiguous". There is a forward declaration `static uint64_t ownSeed(const IRect& r);` near line 14 and the definition further down inside an anonymous namespace. Fix: delete the forward declaration and move the `ownSeed` definition up to line 14 (outside any namespace).
  - What 5c does: `building()` gives each generated building a look (1..7, bits 0..2 of `wallTint`, `kTintLook`; palettes in `GameWorld3D.cpp` `wallLook`) and a use (`BuildingKind`: office, house, shop, clinic, bar, workshop, storehouse), both from a hash of its rectangle, never repeating the building before it. `furnishRoom` places furniture by use; `maxDepth_` keeps shops, bars, workshops and storehouses to big rooms. `MapLayout::buildingLook / buildingKind` record it. Test: `every_building_has_its_own_look_and_use` (passes; `KIND_REPORT=1` prints the uses per layout). Exteriors were seen in screenshots; interiors were not looked at.
  - Problem met: the new furniture and room depth changed the random stream, so maps changed and 5 map-pinned tests failed (`from_the_street_a_round_goes_in_at_an_upper_window...`, `a_grenade_goes_out_of_an_upper_window...`, `you_can_shoot_up_and_down_a_stairwell`, `soldiers_shoot_up_and_down_a_stairwell`, `surface_lookup_from_the_map`), later also `enemies_hunting_you_follow_you_up_the_stairs`. Bisected: not the tint bits; the maps themselves. One real finding: fuller rooms make more staircases the compact 104 x 160 size (the search shrinks them late).
  - Fix being applied when interrupted (the "stable generation" rule, see the comment above `furnishRooms`): new features draw from their own stream (`Rng(ownSeed(rect))`) and the main stream is advanced exactly as before on a throwaway copy of the generator (`MapGenerator dry(*this)`), so everything outside the rooms generates as in v11.63.1. `Room` has `burn` (advance the main stream as an office room did) and `real` (exists). `furnishOffice` is the old office furnishing, split out of `furnishRooms`.
  - Next steps for 5c: fix the compile error; `make build/tests`; run `build/tests` with each of: `from_the_street`, `a_grenade_goes_out`, `you_can_shoot_up`, `soldiers_shoot_up`, `surface_lookup`, `enemies_hunting`, `every_building`, `stairs_never`, `building_shells`; then `make test` (6 minutes); screenshots (`--layout 3 --seed 7 --outside`, add `--holster`); commit as `v11.64.0`; push. If a map-pinned test still fails, make that test choose its map by the property it needs (for example a full-size flight: `std::max(rect.width, rect.height) >= 200`; a window with a clear street in front) instead of changing the generator to suit it.
- Not started: 5d (L / T / U footprints). The patch is written and saved: `docs/superpowers/plans/2026-11-11-footprints-patch.sh` (applies with `docs/superpowers/plans/2026-11-11-ed.py`; edit the two scratchpad paths at its top first). It adds `MapGenerator::shapedBuilding` (a main block plus one or two wings that share its wall and are joined by a 150-wide opening; each piece stays an ordinary rectangular building) and uses it for compound lots, town blocks and the border village. After applying: in the test `every_building_has_its_own_look_and_use`, a wing (`MapLayout::buildingWing`) has the same look as the building before it on purpose, so skip the "differs from the one before" check for wings; run the stair and shell audits. Delete both files from `docs/superpowers/plans/` once 5d is committed.
- Not started: item 6 (6a gunplay feel, 6b enemies and AI, 6c world visuals, 6d menus and HUD), then the second review round (two reviewers: one given the draft, one cold).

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

## Plan for 5d (footprints) - not started
- 5d footprints: wings built with the existing `noWallMask` argument of `building()`; only the main rectangle is a `BuildingInfo` with floors.
- Guard: `stairs_never_crowd...` and `building_shells_have_no_missing_walls` must stay at zero; add a test that neighbouring buildings differ in look or purpose.
