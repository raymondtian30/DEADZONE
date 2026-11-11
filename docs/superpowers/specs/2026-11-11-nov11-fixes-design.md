# NOV11 draft: sights, loadout bar, trails, laser, buildings, quality

Date 2026-11-11. Base: v11.62.2 (a25664c). Status: draft for review; no code changed yet.

## What the user asked for
1. Some gun sights cannot be seen through.
2. In the loadout tab the bottom bar covers some guns.
3. Each shot shows two bullet trails; remove one. **Decision: keep the world streak that follows the round, remove the instant muzzle-to-crosshair line.**
4. On some guns the laser beam is visible through the gun.
5. Building generation: stairs can block doorways, walls are missing at random, and each building should be unique. **Decision: vary footprint, purpose and outside look.**
6. Make the game look and feel far better. **Decision, in priority order: gunplay feel, enemies and AI, world visuals, menus and HUD.**

Each numbered item is one cycle: build, `make test`, screenshots, review, README, version bump, commit, push. Order: 2, 3, 4, 1, 5, then 6a-6d.

## Evidence gathered (screenshots, `--aim --outside --seed 3 --frames 45`)
- Default sights on all 30 guns. The rear sight is a large solid plate with a pinhole on SCAR-H (10), MP7 (14), UMP45 (15), Vector (17), M1014 (23); a large drum on the MP5/SMG (2); an orange slab across the lower view on the Remington (3). The target is hidden.
- Every optic on M4, AK, SCAR-H. The 2x prism (id 32) has a solid black window on both guns that take it. On the SCAR-H the rear iron sight plate stays up in front of the red dot, holo, micro dot and reflex. The front sight post shows inside the ACOG, 4x, 6x and LPVO picture on the M4.
- Loadout tab: the "YOUR KIT" bar (y 636-690, x 50-790) is drawn over the last rows of the secondary list (list bottom is 700).

## Design

### Item 2: loadout bar (`src/ui/Menus.cpp`)
Set `kListBottom[1]` to 628 so the secondary list ends above the bar. Drawing, clicking, wheel scrolling and keep-in-view all read that constant, so they stay in step. Check the primary list (bottom `kSecY - 36`) and the gunsmith list (684) against their neighbours in a screenshot of each tab. Test: for every list, no shown row rectangle intersects the bottom strip rectangle (needs the strip rectangle as named constants).

### Item 3: one trail (`src/game/GameCombat.cpp` ~317, `src/game/GameGunRender.cpp` `drawTracers`)
Stop spawning `Tracer` entries for player shots and delete the screen-space loop, the `tracers` vector, its ageing and its clears, and the `Tracer` struct if nothing else uses it. The world streak today starts only after the round has flown 120 units, because the screen line covered the first stretch. Change it to start at the muzzle: the tail is clamped to the shot's origin, so the streak grows out of the barrel from the first frame. Hitscan-speed cases: check that a round which hits within its first frame still shows a streak for at least one frame (draw from the bullet's spawn point to the impact point on the frame it dies). Test: after firing, `tracers` no longer exists; a bullet has a streak length greater than zero on its first update.

### Item 4: laser through the gun (`drawViewmodel`)
The beam is a 2D line from the projected lens to the screen centre, drawn after the gun with no depth test. Fix: the gun raster (`m3::RasterOut`, used by `prepareViewmodel`) gives the gun's covered pixels. Walk the beam from the lens to the centre in screen space and draw only the samples that are not covered by gun pixels, except a short stub right at the lens (the lens itself is a gun pixel). Because the beam leaves the lens going away from the viewer, any gun pixel it crosses after the first few pixels is gun in front of the beam. If the raster keeps alpha only, coverage is enough; no depth needed. The non-prepared path (`drawHeldModel`) needs the same coverage, so rasterise to a buffer there as well or route both through one helper. Check with `--mount` on the left side, the right side and the under rail, on a rifle, an SMG and a handgun.

### Item 1: sights
- **Aperture sights.** With the eye close to a rear aperture, a real shooter sees a thin ghost ring, not a plate. For the plate-type rear sights, replace the plate with a thin ring (about 1.5 times the aperture radius, a narrow rim) plus slim protective ears where the real gun has them, in the model source (`tools/modelgen/` scripts or `GunModels.cpp`, wherever each gun's rear sight is built). Same treatment for the MP5 drum (a thin-walled ring) and the Remington (find what the orange slab is; most likely the wooden fore-end or stock raised into view by the aim pose, to be fixed in the aim pose or sight height).
- **Irons behind an optic.** When an optic is fitted, the gun's own rear and front iron sights fold down or are removed (flip-up sights folded; fixed front posts stay only on guns where the real post is fixed, and then the optic is raised or the post is accepted for red dots only). Nothing of the irons may show inside a magnified scope picture.
- **2x prism.** Find why its window is opaque (most likely a lens face in the model without the glass material, or a missing entry in the scope-window list) and make it a magnified window like the ACOG.
- **Sweep and guard.** A screenshot sweep script (`tools/sightcheck.sh`) renders all guns with their default sights and every optic on every gun that accepts it, and writes contact sheets. A headless test measures the same thing without a display: build the held gun in the aim pose, rasterise it, and require that in a box round the aim point (about 6% of the screen height) at most a set share of pixels is opaque gun (thresholds: open sights 35%, optics 15% outside the reticle). This catches the next plate sight.

### Item 5: buildings (`src/world/MapGenerator.cpp`, `MapGeneratorLarge.cpp`, `MapGeneratorOutside.cpp`)
Step 1, audit before changing anything. Add a headless audit (test helper) run over every layout and 40 seeds that reports:
- stairs: a door, arch or opening whose approach (a box 110 deep on each side of it) is touched by a stair, its rails or its landings, on either level joined by that stair;
- reachability: every room and every door of a building reachable from its outside doors on the ground floor, and from the landing on each other floor (the existing `landingOpens` flood, widened to the whole floor);
- shell: each building outline closed except at doors, windows and arches (walk the outline in 10-unit steps; every step is a wall, a door, a pane or a recorded opening), on the ground floor and on every upper floor and basement;
- stray gaps: an interior wall run that ends in open floor without meeting another wall, a door or an opening.
The audit's counts go into the handoff file; they tell which of the suspected causes are real: `findStairSpot` relaxing door clearance after try 300, `carve` deleting whole doors and wall pieces round a stairwell, `noWallMask`, splits that butt into openings.

Step 2, fix the causes the audit shows. Expected fixes: stairs go against a wall or in a corner of a room large enough to keep a 110-wide path round them, never within 140 of an opening on either level; a failed search drops the staircase (or picks another building) instead of relaxing clearance; `carve` closes what it cuts (a stairwell hole gets rails, a cut wall gets a clean end) and never removes a door without replacing the opening with wall. The audit runs in `make test` and must report zero.

Step 3, unique buildings. A building gets a `BuildingStyle` picked from the seed, with no two neighbours alike:
- **Footprint:** rectangle, L, T, U (courtyard). Built from two or three rectangular wings that share a wall with a wide opening, so the existing rectangle-based code (rooms, floors, roofs, windows, nav) keeps working per wing. Upper floors and basements go on the main wing.
- **Purpose:** house, office, warehouse, shop, garage, clinic, bar, workshop. Each sets the room plan (corridor with rooms, open hall with back rooms, shop front with store room, BSP rooms), room sizes, furniture set (from the existing props), floor and inner wall material.
- **Outside look:** wall material and colour tint, window size and rhythm, door type, parapet or roof line height, a sign over the door for shops and bars.
Hand-authored layouts keep their landmark buildings; the style applies to generated lots (compound, town, complex and the outside area). Tests: every style generates over 40 seeds with a zero audit; two adjacent buildings never share footprint, purpose and material together.

Risks: the navigation grid, AI cover points, floors (`makeFloor` copies the footprint), the 3D mesh builder and window/rain "indoor" tests all assume one rectangle per building. The wing approach is chosen to keep that true. Saved seeds will give different maps after this change (acceptable; there are no saved maps).

### Item 6: quality, one cycle per area
Each cycle starts with a before set of screenshots and ends with an after set and a `game-reviewer` pass. Candidates below are from code reading and the overview screenshots; each cycle confirms them first and drops any that turn out wrong.

**6a Gunplay feel.** The muzzle flash is two flat circles and five spinning lines; the ejected shell is a flat oval; a fixed black oval is drawn as a "shadow" under the gun (`drawGunVignette`). Replace with: a shaped, randomised flash that lights nearby walls for a frame; a 3D casing that arcs and bounces with a sound; no fake oval. Add per-material impacts (dust, sparks, wood chips, glass) with lasting decals where missing; a hit reaction on soldiers (flinch by body part, stagger on heavy hits); recoil as a spring (kick, then settle) on both camera and viewmodel, tuned per gun class; a short low-pass "thump" layer on gunshots.

**6b Enemies and AI.** Read `GameActors.cpp` first and list what soldiers do today. Likely work: visible reactions (flinch, duck when shots pass close, shout and point), squad behaviour in a fight (one suppresses while one flanks, retreat when hurt, no stacking in a doorway), search behaviour that looks deliberate, and animation blending so state changes do not snap.

**6c World visuals.** Bright ground is clipped to white in daylight (see the hip and kill screenshots) and walls read as flat grey. Work: exposure and a filmic tone curve so nothing clips, contact shadows and ambient occlusion on the ground at wall bases, colour grading per time of day, light bounce tint, and more surface variation on large walls (stains, trim, base course).

**6d Menus and HUD.** One spacing and type scale across the four tabs, gun lists that show their scroll position, readable small text (several labels are 11 px at 55% white), a real title treatment, and the kit summary moved so it never competes with a list.

## Out of scope
New guns, new maps, multiplayer, changing controls.

## Estimate
Items 2, 3, 4: about 1 hour together. Item 1: 1.5-2 hours. Item 5: 3-4 hours. Item 6: 3-6 hours per area. Reviews: 40 minutes. Total 9-14 hours of agent time over several sessions; `NOV11-HANDOFF.md` carries the state between them.

## Revisions after review round 1 (2026-11-11)
Two reviewers read the code (one with this draft, one without). Changes to the design above:

- **Item 2.** Do not shorten the secondary list (628 would leave 3 rows instead of 5). Move the "YOUR KIT" strip into the centre column (x 400-800) so it no longer crosses the gun column. Move the layout constants to a header so a test can check that no list row meets the strip. Add a scroll cue to the gun lists (`core/ListScroll.h`).
- **Item 3.** Rounds fly about 160 units a frame and a round that hits is removed before drawing, so most indoor shots would show nothing. Add a short-lived world-space record of a finished round's last segment (about 0.1 s, as the old tracer's life). `Bullet` has no origin: add the spawn point. While the tail is near the player, use `barrelToScreen()` for it (the world projection rejects points beside or behind the eye, and the held gun uses its own camera). Keep the random-number sequence unchanged (keep the one `rand.nextDouble()` per pellet) so seeded tests do not move. Lower the alpha of shotgun pellet streaks. Update README lines 489 and 505 and the stale comment.
- **Item 4.** Coverage alone is wrong: a beam on the near side passes in front of the gun. Add an optional depth plane to `m3::RasterOut` and test the beam's interpolated depth against it. Only the held-gun call needs it.
- **Item 1.** Root causes found in the model scripts: the prism housing box is never bored (`tools/modelgen/assets/attachments/prism.py:14`); holo and reflex have solid opaque glass boxes on the sight line; the plate sights are 4 mm holes through 8-22 mm deep blocks (`scar_h.py`, `ump45.py`, `mp7.py`, `vector.py`, `m1014.py`); the MP5 drum's top is on the sight line; the Remington's fault is probably the stock comb (13 mm) against a 19 mm sight line. Irons are baked into each gun's body part, so hiding them under an optic needs a new "sights" part through modelgen, the part table and the build step: this is step 1b, after the apertures and optic windows (1a). The headless check requires the centre pixels clear, not a share of a box.
- **Item 5.** `noWallMask` is not a cause. `carve` runs on the other floor, not the ground floor. Main mechanism: the other floor's rooms are generated without knowing where the stair is, then five rectangles are carved out of them (ragged holes, doors erased leaving bare gaps, doors left facing the stairwell rail); `attempt >= 11` accepts a floor that failed the reachability check, which itself passes at 70%. Fix: make the floor generator stair-aware (the stair and its landings are a fixed hall that room splits may not cross), require full reachability, and stop the ground-floor search from relaxing door and arch clearance. `carve` keeps its behaviour for the outside-area caller. Extend the two existing stair tests to more seeds instead of a parallel audit. Order: 5a floors, 5b ground-floor stair spot, 5c purpose and outside look, 5d footprints (wings as one-storey annexes of the main rectangle; the user asked for footprints, so they stay in scope but go last).
- **Item 6.** Already present: flanking and pinning, suppressive fire, ambient occlusion at wall bases. Highest value: muzzle flash that lights the walls, per-material impacts, a real casing, a tone curve, visible near-miss and hit reactions, spring recoil. Cut: animation blending, light bounce.
