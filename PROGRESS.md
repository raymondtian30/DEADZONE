# PROGRESS: autonomous dev-team handoff

_A new session reads this first, then IMPROVEMENTS.md and KNOWN_ISSUES.md. Run `/autodev` to resume the loop._

## Status
- **Overnight run (user asleep, approved 2026-11-06):** go through all batches without stopping; push each item as its own version; log own calls under "Overnight calls" below. Order: batch 1 rails + gunsmith (spec docs/superpowers/specs/2026-11-06-batch1-ragdoll-rails-gunsmith-design.md), batch 2 ~21 new guns, batch 3 remodel 9 guns + attachments, batch 4 soldiers + outside 2x + map detail (docs/superpowers/specs/2026-11-06-batches2-4-design.md).
- v11.28.0: real rails per gun (`attach::nativeRails`), OPTIC_MOUNT + HANDGUARD RAIL (RAIL_KIT revived) for AK/MP5/870, 1 cm notches, push-aside (`Fit::shove`), 3X MAGNIFIER (MAGNIFIER slot, middle mouse ACT_MAGNIFIER, `Game::magIn`), paid finishes ($250, `Profile::skinsOwned`), gunsmith without tray (dots, dropdown with prices, BUY/CANCEL), attOwned uint64. Deferred minors: magnifier may float behind model-file sights, README parts table lacks the new parts, dot list lags a frame. Gunsmith screen not seen (no display); models checked in gunview PNGs.
- v11.27.0: ragdoll. `core/Ragdoll.{h,cpp}` Verlet skeleton (16 body + 2 rifle points), `Game::stepBody` with `BodyWorld<Game>` / `BodyWorld<LevelData>` (other floors use their own walls), `buildSoldierRagdollModel`. Deferred minors: rifle mesh longer than its bone, blood pool under a body on a crate, friction applied 4x per substep, step walls ignored, roper killed on rope starts on ground, no shoulder flag on bodies. Not seen on screen (no display).
- v11.26.1: ADS on a crate / mid-jump fixed: the viewmodel dropped by `jumpH * 0.12` (jumpH = prop height on a crate) even down the sights. Now `Game::viewmodelDrop()` uses height above `supportAt` and fades with `ads01`. Test `the_gun_stays_on_the_crosshair_on_a_crate_and_through_a_jump`; screenshot flag `--air H`. Not seen on screen (no display). Next: user-approved overhaul plan (ragdoll, rails/gunsmith, gun remodels, +20 guns, attachments, soldier detail, outside area, map detail); wait for user confirmation before starting.
- Perf pass (lag everywhere): `--perf` with `--screenshot` prints ms per frame section (`core/PerfStats.h`, `PERF_SCOPE`). Found: GPU world readback was synchronous (CPU idle ~13 ms/frame), viewmodel software raster ~4 ms, per-call thread spawning, one overlay texture rewritten per sprite (driver stalls). Fixes: `Renderer::submit/finish` (fence, read back after CPU work), `prepareViewmodel` rasterises the gun while the GPU draws, persistent pool in `parallelFor`, `Canvas` overlay texture ring, paint/zone textures rebuilt only when inputs change (`uploadFloorGrids`), `floorDepthFresh` reset for both renderers, sky drawn after opaque geometry (depth LEQUAL), raster: inline `normalized`, empty-pixel skip in resolve, no colour clear; ADS blur uses precomputed tables. Output identical (raster checksum and blur equivalence checked). Wall ms/frame (240 frames, seed 5, base vs new): layout 0 24.4 -> 17.1, layout 1 26.8 -> 17.3, layout 3 31.7 -> 23.2, layout 3 aiming 31.7-40 -> 26-27.
- v11.22.0 (user batch, three worktree agents merged): floor depth hides other-floor soldiers (`Game::depthFor`, `Renderer::render groundOut`); paint+zone textures stacked for the other floor (`mat+64`, `View::storey`); car windows (`kTintCarGlassOut`, `Car::glassOut`, `shatterCarGlass`); lamp head threshold 0.6; gunsmith side panel removed, rail/muzzle/magazine popups, continuous double slides with stat effects (`bal::` constants), `micro_dot` pistol optic; prop/wall/civilian detail (`MeshData::ellipsoid/frustum`). Review fix: `slideTo` no longer jumps over a neighbour. `make test` 256 tests, 0 failures. Open: paint/zone textures rebuilt and uploaded every frame (now double size; cache by signature); `floorDepthFresh` only invalidated in the GPU path; real mouse drag, car glass, lamps and new props not seen on screen.
- v11.20.0 (user batch, done with two worktree subagents): bullets converge on the crosshair at the distance of what it points at (`convergeDist` from `crosshairWorldHit`); any bystander who runs (panicT>0) gets `fledShout` = hostile; scoped ADS is now a red dot with more zoom (3D scope + gun in view, ocular open, reticle on the glass, lens/ambient code removed, M24 uses the 8x model). Open: crouched eye (0.33) vs the fixed 0.52 crosshair height. `make test` 246 tests, 0 failures.
- v11.19.0 (user batch): utilities = counts per type in the loadout (`Loadout::utils`, first 3 on the belt free, rest 1 pack slot each, `bal::UTIL_EQUIP_SLOTS`/`MAX_UTILS`); belt of 3 single-item slots (`Player::utilSlot/utilHeld`), key 4 cycles (`utilityKey(dir)`), backpack drag/equip UI (`inv::Kind::Util/Equip`, `--pack` screenshot); key 3 equips melee (`meleeEquipped`, click swings, `--melee-ready`), Z unbound; settings version 6; red dot's dot smaller; magnifying scopes now zoom the whole screen with a soft dark fade drawn over (lens split removed from `renderWorld`). Old profiles with `kit_util0/1` migrate. `make test` 245 tests, 0 failures.
- v11.18.0 (user batch): ADS blur less; scopes keep gun back visible (clip below lens, no drop); optics centred on lens; M24 built-in and 4x/6x/8x scopes shortened; H inspect (`inspectT`, `gunmodel::inspectTilt`, `--inspect F`); bullet whiz (`BULLET_WHIZ_RANGE`, assets/sounds/bullet_whiz.wav from Openverse 90783); suppressed 95 dB for all guns; cars 500 HP (`Car::hp/wrecked`, parked `WallMat::Car` hp 500, wreck stays dark, blast); extra detail on every gun and melee (tools/modelgen/mg/detail.py). `make test` 241 tests, 0 failures. Open: red dot/holo alignment judged by screenshots only.
- v11.16.0: every sound replaced from api.openverse.org (see section below). `make test` **238 tests, 0 failures** (the sound-asset test bounds were loosened for the shorter, quieter recorded files).
- Phase: generated models for everything (v11.15.0). `make` clean, `make test` **238 tests, only failure is the sound-asset test (assets/gunshot.wav and gun-reload.wav deleted upstream in 4af2dbe)**.
- Branch: main.

## Sounds from Openverse (v11.16.0)
- User asked for sound files for every sound, accurate, from api.openverse.org; answers: replace everything (guns through the existing make_punchy_guns mix), CC0 plus CC-BY, accuracy by title/tags/length/spectrum, replace in place, keep Kenney voice lines, add file samples and code hooks for the in-code tones, `brew install ffmpeg` (done).
- Tools: `tools/openverse_search.py` (role queries, cache in tools/openverse/cache, writes candidates.md for the roles you pass; 20/min, 200/day), `tools/fetch_openverse_sounds.py` (PICKS/STEPS/GUN_SOURCES with freesound ids, `--dl-only`, `--report`, `--derive`, name prefix; writes assets/sounds/OPENVERSE_CREDITS.md), `tools/make_punchy_guns.py` TAKES/CLACKS/GAP now all freesound ids (run: `make_punchy_guns.py - tools/openverse/dl assets/sounds/real <copy of old real/> assets/sounds`). uv runs them: `uv run --no-project --with numpy python -I ...`.
- Game hooks (each falls back to the old tone): `sfx.uiClick/nvg/medkit/stageClear` (GameFx loadSounds, clickSound, GameInit nvg, GameCombat medkit done, GameStages clear and mission), rain loop loaded from `sounds/rain_loop.wav` in `Audio::setRain` (ends faded 0.14 s, `rainLen` from the file).
- Not hooked: nothing for an alarm (there is no alarm tone in code). Writing files: the Write tool needs the real folder name with the narrow no-break space or it makes a stray folder.
- Not heard by ear: see KNOWN_ISSUES.

## Generated models, no Blender (v11.15.0)
- `tools/modelgen/` (README there): build123d (OpenCascade) scripts per asset in `assets/<group>/<name>.py`, `mg/` library (shapes, gunbits, asset writer: per-material tessellation, budget coarsening then fast-simplification with crease split, xatlas UVs, baked numpy textures, GLB per part, align.txt, _generated.json). `tools/modelgen/run.sh [names|group]` bootstraps uv + Python 3.12 venv (gitignored). User chose: replace their Onshape files, colours now + UVs ready, extended mags + melee + grenades included.
- 40 assets: 9 guns (long guns in a real-size frame, trigger at x 0; handguns in the built-in pistol frame, `_pistol.py`), 15 attachments, 4 melee, 3 grenades. Old Onshape files deleted (in git history).
- GunModels: long-gun slots mag_extended / pump / muzzle; `trisToModel` extracted; colour rule only recolours CAD grey; align keys rail_z0/z1/side/under/top; `attach::railHook` (core) installed by gfx so the placement rules run on the model's real rail (laser/light ref carried in whole cm, grip ref near the front, no u1); `Params::fileModels` (soldier rifle stays built-in); HandGun loader (frame, slide, mag, mag_extended, hammer, trigger, cylinder, rear_sight) swapped in after the built-in pistol body, keeping attachments, night-sight dots and reload brass (`keep` ranges); handguns use the compact built-in laser/light; revolver rounds from align cyl_y / chamber_r, optic ahead of the hammer; meleeModel / grenadeModel (+ cached grenadeRadius); drawGrenadeSprite rasterizes the grenade model.
- Tests: updated for the replaced files and real rail lengths; new: generated models cover everything, pump/slide/ext mag/grip placement, revolver hammer back + cylinder left.
- Review (game-reviewer) fixes applied: rail squeeze (now real rails), hammer direction (test confirms +rotX is back), revolver rounds/rear sight/optic, soldier rifle cost, hand target to model mag, bore_y on rail keys, hasModelFiles by style. Left open: KNOWN_ISSUES.
- Seen on screen: gunview side/hip/ADS of every gun and attachment combos; in game: all 9 weapons hip, AK/870/M249 ADS, M4/870/686 reload, 4 melee swings, grenades on the ground and in the loadout menu, close soldier, kitted M4. Frame time equal to built-in models (~20 ms).

## M24 from model files (v11.14.0)
- User's Onshape export in assets/models/guns/m24: body 1.45M tris (62 MB), bolt 94k, trigger 744. Body and bolt line up (bore along +X, bolt handle +Z = right); `align.txt` `rotate_y -90`. Trigger was exported in its own frame (1.8 m off, flat), so it is dropped.
- GunModels `prepareParts`: rotate_x/y/z for guns (same order as attachments, applied to raw parts so other align keys are in turned units), drop parts whose box centre is outside the body box + 10%, `gltf::simplify` body 12000 / parts 3000. `gunmodel::preload()` thread from main (CustomGun* leaked like attachments). Light neutral grey (CAD default) faces take the part colour. `CustomGun::topH` (receiver top over the action) is the mount height for attachment optics and the built-in sniper scope (`dy`), and the scope branch now sets aimH (was the model's front-post height).
- Test `a_turned_heavy_model_file_gun_is_cut_down_and_lined_up`. `make test` 235 tests, only the sound-asset failure.
- Seen on screen: gunview M24 side/hip/ADS, AK with ACOG (now on the dust cover), in game M24 hip and through the scope (layout 1 seed 2).

## Attachment model files, fled bystanders (v11.13.0)
- Review fixes: thread-safe base64 table, simplify capped at 128^3 cells, keeps "no normals", empty result rejected, no gun drop from a fled bystander. Open: per-frame cost of file attachments (build() runs per frame and per tracer), FPS_MODELS=<dir> not applied to attachments, killing fled bystanders is a farmable +100 and money (by the user's rule).
- `attachmodel` (gfx/AttachModels): one .gltf/.glb per folder in assets/models/attachments, `align.txt` rotate_x/y/z, scale_cm, sight_y; `gltf::simplify` (vertex clustering, 3000 tris); origin per slot group; `preload()` thread from main; Part* leaked on purpose. GunModels: `fileAttach`/`addPart`, used by fitOptic (not mini), addLaser (rotZ off the rail), rifle/pistol suppressor, muzzle devices; `Params::fileAttachments` false for the soldiers' rifle. Orientations confirmed by the user: ACOG and suppressor rotate_y 180, PEQ-15 rotate_x -90, red dot as is.
- `Enemy::fledShout`: a bystander who refuses a shout is hostile for good (kill +100, money, no penalty, no gun drop); more shouts roll `FLED_SURRENDER_CHANCE` 0.35 and surrender like a soldier.
- Seen on screen: AK with ACOG + can + PEQ hip and ADS, M4 ADS through the file red dot; gunview side/top renders. ACOG is lumpy at 3000 tris; the AK has no top rail, so optics float over it (old issue).

## Keys (v11.12.1)
- E leans right again; aim toggle moved to B (Z/X/C are melee, kick, crouch). `kSettingsVersion` 5 so v4 files take the new keys. Seen on screen: hint line "B Aim  Q/E Lean".

## User batch on upstream (v11.12.0)
- Upstream's stairs (v11.6–11.9) kept; my own stairs rewrite was dropped. Ported: E aim toggle (`aimLatched`, `toggleAim`; cleared on sprint, holster, utility, medkit, weapon key), lean right on T, `kSettingsVersion` 4; HUD slot bar (drawStatusCard); bullets only pock props (`damageWall(..., bullet)`, `addBulletHole`, 400 cap, cleared with the wall); tall cover (`MapGenerator::tallCover`, `kTall`; floor-to-ceiling containers are 0.99 so their roof never sits on an upper floor's plane); `ENEMY_COUNT` 10; cars (`MapLayout::roads`, `GameTraffic.cpp`, `Car`, knockback with a 1 s `carHitT` cooldown and braking after a hit, knock cleared on `switchLevel`); see-through glass pass (World3D); soldier detail (Model3D `detail`, M4 from `gunmodel::build`).
- Not ported: my gun-material/pattern work (clashes with upstream glTF guns).
- Tests: tall cover per map, car hits once and throws you clear, E latch, props pocked not destroyed.
- Seen on screen: `--car` on layout 0 seed 1 (a blue car passing, slot bar, hint line with E Aim and Q/T Lean).
- Backup of the original batch: branch `stairs-batch-backup` and `stash@{0}`.

## Real camera tilt (v11.9.0)
- GPU view pitches (`w3d::View::pitch`, cy = H/2); pitch limit `pitchMax()` = `PITCH_MAX_TILT` 1.40 when `tiltCam` (set from `gpuWorldFrame` each frame), `PITCH_MAX` 0.7 with `--classic`/no GPU. Soldiers: `drawSoldier3D` rotates view space by `rotX(-pitch)`, sun dir too.
- 2D sprites still worked out in the slid picture (cameraHorizon/worldToScreen/projectHeight, so hit tests are unchanged) and mapped by `Game::tiltPoint`/`tiltDepth` (exact homography, same eye); `TiltScope` (game/TiltScope.h) moves+scales sprite drawing about an anchor; lines map both ends. `restoreNearer` maps its rect and depth. `worldToScreen` reaches wider when tilted (los check outside the columns; `occluded` false off-screen).
- Test `the_tilted_camera_maps_sprites_where_the_tilted_world_and_soldiers_are`. Seen on screen: level, pitch +0.5, -0.3, -1.2 on layout 3 seed 2; down the well from the upper floor (-1.25) and up through it (+1.0).

## Rails on every gun (v11.8.0)
- `RAIL_KIT` retired (fits nothing; old profiles load without it, top laser -> right rail). `attach::railGeom` (matches GunModels `specFor`), `Fit::spotFree/place/placeAnywhere/slideTo/clampMounts(weapon)`; laser and light each have side + slide (mount_<w>_4/5); grip bottom only; built-in bipod ends the LMG/sniper under rail; shotgun rails on the forend only. `Profile::buyOrFit` checks room before charging (`noRoom`). Gunsmith: + spots top/right/left/under, per-rail menus with take-off entries, light drag handle. Seen on screen: M4, AK rail menu, M9 left-rail menu.

## Review fixes (v11.7.1)
- Other floors: flash, stun, blindT, reloadT, muzzleT, deathT tick (`updateWellFire`), so a soldier wounded through the well fights on and bodies fall. Well sight uses perceive's range, cone, visibility and `aw.see` (sets sinceSeen, lkp); ammo and reloads; gunfire SoundEvent at the stair; `wellSeen`/`wellShotT` reset on switching floors; solid doors block `otherFloorWallHit`. `MapGenerator::landingOpens` public, tested on every generated floor. Camera tilt request recorded in KNOWN_ISSUES (not started, per user).

## Clear landings, fire through the well (v11.7.0)
- `stairClearance` (MapGenerator): 100-unit landings at both ends plus rail strips must be free of walls, doors and arches in `findStairSpot`, are reserved on the ground, and carved + reserved on the floor above. `makeFloor` re-rolls the floor's rooms (up to 12 times) until `landingOpens` (body-size flood from the exit) reaches 70% of the floor. Exit point 60 past the end. No nudging of the player on arrival.
- `updateWellFire`/`seesThroughWell` (GameLevels): soldiers on the floor up or down a nearby flight with a line to your eye through the opening (crossing point inside the rect, `los` on this floor, `otherFloorWallHit` on theirs) react (0.35-0.8 s), go Combat and fire every 0.45-0.8 s with a hit roll. `noFloorHearing` test switch.

## Continuous stairs (v11.6.0)
- Flights climb a whole storey (`kStairClimb` 1.0, 8 treads); `updateStairs` sets `stairRise` = p (up-level) or p-1 (down-level) storeys and switches floors in place at p 0.52 / 0.48 (`switchLevel(..., seamless)`: no fade, velocity kept). `Stair::arrive` is now the exit point at the end of the flight on the destination floor (`stairExit` in MapGenerator). Invisible kTintVoid rails stop side entry and falling into the well; 0.55 guard rails round the well.
- Mesh: stair rects cut out of ceilings (flights going up) and floors (flights coming up); `buildBelowMesh` now builds any other floor (`wantedOtherFloor`): an upper floor always shows the ground; the ground/basement shows the nearest stair's floor within 900 units. The ground building's painted storey is suppressed while its real upper floor is drawn. Rebuild ~1 ms.
- Soldiers on that floor near a stair are drawn through the well (depth-occluded). Player rounds that rise above the ceiling inside a well, or drop below the floor inside one, fly on in that floor (`flyWellRound`, `otherFloorWallHit`, `strikeOtherEnemy`).
- Seen on screen: the flight from its foot with the upper floor through the ceiling opening, the view from mid-flight into the upper floor, the well from above. Not seen: soldiers through the well, rounds crossing. The other floor's soldiers stay frozen (no return fire across the well).

## XP, one-shot melee, door hit points (v11.5.0)
- `Profile::xp` (saved as `xp`); `Game::addPoints` adds to score and XP (floored at 0). Civilian kill: -500 points/XP, money untouched (`PENALTY_CIVILIAN_MONEY` removed). Kill points awarded before `killEnemy` saves; none for a surrendered civilian. Profile saved on pause Restart/MainMenu and at exit. XP chip next to money in the menu (not seen on screen).
- Melee: any hit kills (`strikeMelee`). Doors: `Door::kHitPoints` 150, rounds by `bullet.damage`, melee swings and blasts (LOS-checked, nearest point) damage closed doors. Enemy rounds still do not damage doors.

## Gun detail and visible reloads (v11.4.0)
- Viewmodel, melee and gunsmith preview use `m3::rasterize` (`Game::drawHeldModel`; `Light::perPixel`, `RasterClip::alwaysSupersample`) instead of the painter's `m3::render`. Hands no longer forced over the gun (real depth).
- `Model::bevel` (B sets 3.2 mm) makes boxes `bevelBox`; `Model::prism` extrudes concave outlines (ear clipping); cylinder caps are fans; `B::cyl` raises side counts; `finish()` sets gloss.
- Reload pose: `gunmodel::reloadTilt` + `tiltedPose` (turn about the grip, pivot `(0,-0.05,-0.12)`), shared by the game and gunview; `magReloadDip`. Support elbow follows the hand while it is off the gun. Fresh magazine shows two rounds. `--reload F` screenshot flag (with `--frames 2`); `GV_TILT`/`GV_PIVOT` env in gunview for tuning.
- Seen: gunview offline renders (all guns side-on, M4/AK/LMG/M9/shotgun/revolver reload sequences) and in-game hip/ADS frames before the reload pose change. **Not seen in game:** the reload swing (display went away mid-session; gunview reproduces the pose).

## Whole windows (v11.3.1)
- `windows::Row` / `rowFor` (Windows.h): whole windows at 260 pitch, centred on each wall with a 36-unit margin, max 31. `Game::computeWindowRow` drops a window that a Brick/Concrete/Plaster full-height wall meets mid-wall (not at its ends). Rows cached in `windowRows_` (key walls.data()+size; refreshed at the start of `updateGame`/`render` and after the floor swaps in `strikeGroundEnemy`/`buildBelowMesh`; invalidated by adoptLayout/restoreFrom/onMapBuilt/prop destruction). Stale cache falls back to direct computation (thread-safe). `paneAge` cleared on level change. Seen on screen: town facades, GPU and `--classic`.

## Medkit and shotgun reload (v11.3.0)
- Medkit: hits no longer interrupt treatment; MEDKIT_HEAL is added at the end on current health (`updateHeal`). Melee still breaks it off. `healLastHp` removed.
- Pump shotgun loads shell by shell: `loadout::ShellPlan` (Weapons.h; start 0.16, each 0.20, rack 0.20 only from empty, end 0.12 x reloadTime). `Player::reloadTotal` replaces `wd.reloadTime` for progress (HUD, viewmodel, dip). Trigger during reload: fires if shells are in and gun was not empty; from empty it cuts to the rack; before the first shell it is ignored (`stopShellReload`). Running out of reserve mid-reload cuts the plan. Viewmodel: `shellReload(t, shells, from, to, back)` plus a pump rack only from empty. Per-shell sound `assets/sounds/real/shotgun_shell.wav` (first 0.38 s of shotgun_reload). Not seen or heard (no display check run).
- game-reviewer fixes applied: reserve drop cuts the reload, README wording, divide guards. Not done: an ease-out when a stop fires (the gun snaps up).

## Upper-floor windows (v11.2.0)
- `makeFloor` gives upper floors windowed shells; the four blocks round the footprint carry `kTintVoid` (block bodies/nav, skipped by `wallAt`/`raycast`/`los`/shading/mesh); upper `baseZone` is Street (outdoor outside the footprint).
- `buildBelowMesh` swaps the ground level in, builds its mesh (this building's storey tint cleared), drops flat faces inside the footprint and sinks it `kH + 0.5`; appended in `buildWorldMesh` while `belowLevel == curLevel` (reset on `switchLevel`/`onMapBuilt`).
- Ground soldiers outside are drawn with `drop = 1` when panes are broken; rounds outside the footprint may fall to -1, stop at ground walls (`groundWallHit`) and hit ground soldiers via `strikeGroundEnemy` (swap ground in, `damageEnemy`, swap back; `groundSwap` blocks floor hearing meanwhile).
- `hearThroughWindows` queues up to 3 ground soldiers outside per loud shot (`windowCallers`, ~2 s) then sends them up the stairs; `hearAcrossFloors` no longer pulls soldiers who are outside the building.
- Tests: generator (windows/void/baseZone), los/isFree/mesh through a broken upper pane, shooting a ground soldier and callers. Not seen on screen (no display).

## Soldier animation (v11.1.0)
`buildSoldierModel` now animates by `SoldierPose::walk` (gait phase, one cycle per two steps), `run` (0..1) and `idle` (seconds, offset per enemy id).
- Enemies advance the phase by `gaitRate(speed)`, so the legs follow the ground. `runBlend` goes from patrol (82, walk) to run (178).
- Running is its own gait: longer and higher strides, heel kick, lean, a different hip bob, pumping arms, and the rifle carried and bouncing.
- Rifle weight: sag at low ready, step bob and sway, a shouldered wobble, and a slight lean back against it.
- Standing still: breathing, sway, and a slow weight shift between legs with the free knee relaxed.
- The third-person player uses the camera bob as phase and `player.sprinting` for running.
- `make soldierview` (`tools/soldierview.cpp`) renders a contact sheet offline. It was checked side-on and at three-quarters; the in-game view was not seen (no display).
- Tests: gait rates, feet on the ground through the cycle, idle never frozen, a dead soldier stops moving.
- game-reviewer fixes applied: dead bodies hold still (`killEnemy` zeroes velocity, the pose ignores the clock); `gaitRate` matched to the model's stride; legs step backwards when backing away; the third-person body has its own phase (`Game::gait`), capped at a natural cadence instead of following the camera bob; a shouldered rifle stays on target while running. Not done: sideways stepping when strafing.

## GPU world renderer (v11.0.0)
The world (floors, ceilings, walls, windows, doors, props) is now real 3D geometry drawn with OpenGL 3.3 (`src/gfx/World3D.*`, `src/gfx/WorldMesh.cpp`), built from the map by `src/game/GameWorld3D.cpp`.
- Procedural textures plus normal maps (20 materials in `w3d::Mat`), box-mapped by the dominant normal axis.
- Lighting: sun shadow map (2048, 3x3 PCF), hemisphere sky light, indoor/outdoor zone texture, up to 32 point lights (a negative radius means a room light, which lights indoor surfaces only), flashlight, specular, fog, and sky reflections on glass and water.
- Rendered at 2x into its own framebuffer, averaged down, then colour and depth are read back into `worldRgba`/`pixDepth`. Sprites, effects, scope and NVG compose as before. Ground pixels (alpha 0) read back as far away, as the raycaster did, so `restoreNearer` does not cut soldier shadows.
- `zbuffer` is still filled by the CPU `raycast`, seeing through broken panes.
- The static mesh is rebuilt when `worldSignature()` changes; door leaves are rebuilt every frame.
- `--classic` (`GameOptions::classicRenderer`) keeps the old raycaster, which is also the fallback.
- Seen on screen: day (town, four directions, shadows from buildings, barrel and dumpster), dusk shadow term, night (lit windows), night vision, warehouse yard.
- **Not seen** (the display went away): the review fixes, i.e. ceilings clipped to rooms, windows clipped at wall ends, door-leaf inset, storey fill above doors, room/street light gating, ground depth, and the zone/paint texture scale. They are covered by tests where possible.
- Open from the review: synchronous `glReadPixels` (no PBO), the paint texture re-uploaded every frame, uniform locations not cached, back-face culling off, the whole mesh rebuilt per broken pane, falling glass shards not drawn in 3D, see-through car/rack/desk silhouettes versus solid collision, GL objects not freed, lightning not lighting the sky, missing small wall details (whiteboards, rain streaks). Recorded in IMPROVEMENTS.md.

## What this batch changed (v10.36.0)
1. **Real stairs.** `MapGenerator::stairGeometry` builds a flight of 8 treads (heights 0 -> `kStairClimb` = 0.30 wall, matching the eye rise of walking it) for an up flight, and a kerb round the opening for a down flight. Every piece carries the new `kTintStep` wall tint: `wallAt`, `wallsIntersect`, `raycast` and `los` all skip those walls, so steps are scenery that never blocks a body, a path, a bullet or sight. `LowHits::kMax` is 14 (a ray crosses a whole flight). Risers are shaded 0.74x in `drawLowCover` so a flight reads as steps. Verified on screen (ground floor, foot of a flight).
2. **Two storeys from outside.** `drawWallSlice` draws a `kTintStorey` wall at double height when the ray hits it from an outdoor zone (sampled 40 units back: a building's zone reaches into its own wall, so 8 units read as indoors). The upper storey repeats the texture and window row. Only long facade runs are tagged now, so pillars inside a footprint are not stretched. `buildShading` counts those walls as two walls tall. Verified on screen (town layout, `--outside`).
3. **Suppressor is an attachment.** `attach::SUPPRESSOR` in the MUZZLE slot ($300), `attach::suppressorFitted()`; `effective()` lost its `suppressed` argument; the fit/remove animation, `toggleSuppressor`, `player.suppressorT` and both UI toggles are gone; `Profile::suppressed[]` removed and old `supp_<gun>` lines migrate to an owned, fitted can.
4. **8x scope** tube 40 → 24 cm in `GunModels.cpp`.
5. **Sharper enemies** in `Balance.h` (FOV, view range, detection time, glimpse, sight decay, peripheral vision, reaction, turn rate, alert/suspicion holds, death-alert radius, radio spread). Hearing threshold and `NEAR_SENSE` were left alone: raising them broke sneaking up behind a soldier, which the stealth tests guard.
6. **Polish:** the stair camera eases toward the tread you are on instead of snapping.

## Not verified visually
Longer two-storey shadows (the display went away before a daytime shot); the down-stairwell kerb from the floor above.

## Older notes
## What was done since the pause (each is its own commit)
Batch 1 review fixes: wounded hidden gunman keeps damage; civilians are no longer soldiers in sound/squad/radio/callout/floor-transit code; tests strengthened; README stage text; `.tmp` cleanup on failed rename.
User requests: corpses/soldiers you walked past no longer drawn (`enemyCullAngle`); quieter gunshots (`bal::GUNSHOT_VOLUME`); safe spawn + 8 s grace (`ensureSafeSpawn`, `spawnGraceT`); intimidate key (`I`, `Game::intimidate`, surrender/alert rules, +100 points); enemies do 25% less damage; grenades thrown harder/further (flat throw lands about 36 m) and the preview is only a line; flashlight attachment (laser slot, L toggles, lights a cone, makes you 40% more visible); buildings with an upper floor look two-storey from outside (`kTintStorey`, belt course + plinth); realistic blood (gravity droplets, streaks, stains where they land, mist, pool); gunsmith right-drag turn / middle-drag move / wheel zoom / RESET VIEW; player appearance (skin, face gear, plate carrier, gloves, pack) on a LOOK page; more gun detail.

## Not verified visually (no display during most of this session)
Flashlight beam, second-storey look, gunsmith view controls, LOOK page, crumple animation, intimidate hands-up pose, corner blood note, scope changes, shadows on other maps. Only generator/logic tests and the offline gun viewer (`make gunview`, no display needed) were used. Look at these first when a display is available.

## True-perspective camera (v10.35.0) and 3D soldiers (v10.36.0)
The camera is a pinhole: columns are spaced by `atan` (`columnAngle` / `screenXOfAngle`), one focal length (`focal()`) drives both axes with walls `cfg::WALL_WORLD_HEIGHT` (170) units tall, pitch moves the horizon by `focal * tan(pitch)`, and jumping and stairs raise `eyeFrac()`.
Soldiers are now real 3D models: `buildSoldierModel` (`src/game/SoldierModel.cpp`, one unit tall, IK arms and legs, gear, helmets, camo via `Poly3::pattern`) rasterised by `m3::rasterize` (`src/gfx/Raster3D.cpp`: z-buffer, 2x2 supersampling, Gouraud, depth-tested against `pixDepth`). `drawSoldier3D` places it in camera space; `drawSoldierShadow` keeps the old flat shadow. The 2D `drawSoldier` is gone. Seen in screenshots: enemy close-up, desert enemy, third person from behind, Character tab turntable, indoors at night, dead soldier toppled in the pool. Not yet seen: civilians, kneeling/hands-up. Note: `--third-person` without `--center` often shows no body because the spawn has a wall right behind the player and the camera falls back to the eye (existing behaviour). game-reviewer pass applied: exact row spans, nearest-first solid triangles, 1/z depth buffer, row bands across cores, 1x sampling above 160k px, lens clip rectangle (`RasterClip`), hit flash (`Light::flash`), tighter scene-depth slack, inverse-transpose normals, toppled bodies lifted above the floor, third-person body lit by the local light. A soldier filling the screen costs about 4-14 ms (measured while another session loaded the machine). Leftovers are item 11 in IMPROVEMENTS.md. `make test`: 190 tests, 0 failures.

## Next task
1. With a display: run the game and check the unverified list above (screenshots: `build/fpsgame --screenshot ...`, flags at the top of `src/main.cpp`; add flags if needed).
2. Then the backlog in IMPROVEMENTS.md, and ask `game-reviewer` (now registered) for a fresh review of this batch.

## Open question for the user
- "Fix what /usage flagged": the `/usage-credits` command only opened a browser page, so the flagged items were never visible to me. Ask the user what it said.
- "Give the search and lookup agents a cheaper model": the only agent definition is `.claude/agents/game-reviewer.md` (read-only analysis; no `model:` set, so it inherits). It is not a search/lookup agent, so nothing was changed. If they want it cheaper, add `model: sonnet` or `haiku` to its frontmatter (the user asked to be shown each change first).

## Important architectural decisions / discoveries
- The project folder name has U+202F before "AM". File tools given a normal-space path create a stray sibling folder (happened once, cleaned up). In the shell use `cd ~/Downloads/FPS*/` (breaks if a stray folder exists); in tool paths use the real character.
- Custom agents in `.claude/agents/` register only at session start.
- Rendering is a CPU raycaster: walls via `drawWallColumn`/`drawWallSlice`/`drawDoorColumn`, floor/ceiling in `renderGroundAndCeiling` (GameFx.cpp), sprites through the Canvas afterwards. Eye height is `eyeFrac()` (crouch lowers the eye), not a horizon shift. Look up/down is a horizon shear (fine, floor rows corrected by `viewInvCos`).
- Baked per-map shading: `buildShading`/`shadeAt` (GameLights.cpp) feeds the floor shader; sun in `env::Look` (`sunAz`, `sunElev`, `sunStrength`). `shadeGrid` is stashed per `LevelData`.
- Civilians and soldiers share `Enemy`; `civilian` switches behaviour (`updateCivilian`), `concealed` = hidden gunman, `civvies` = wears civilian clothes. `dormant(e)` (later stage) suppresses perception.
- Dead enemies: `deathT` drives the crumple animation in `drawOneEnemy`; corpses are removed after 14 s. `ragdollAngle` is only a left/right sign now.
- Settings file: `~/.fpsgame_settings.txt` (keys `key_N`, `gore`, ...). Gore setting gates blood particles, floor stains and the corpse pool.
- Screenshot tool needs a display; it intermittently has none. Flags are listed at the top of `src/main.cpp`.

## Build and test commands
`make` (build/fpsgame), `make test` (115 tests), screenshots: `build/fpsgame --screenshot out.png --layout N --seed N [--frame-enemy --kill --blast --aim --crouch --pitch R --time 0..2 --weather 0..3]`.

## Unfinished work
None in code. Pending: apply the batch-1 review fixes (above).
