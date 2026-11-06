# IMPROVEMENTS

Priority: P0 broken/crash, P1 major, P2 polish, P3 small. Complexity: S/M/L.

## Backlog (open)
- Cache the per-frame paint/zone texture rebuild by a change signature (v11.22.0 review).
- Guns: the upper receiver of the SMG/sniper/LMG/shotgun is still the M4 slab, the shotgun has the M4 lower; revolver frame and pistol slides are bevelled boxes; flat prism sides on wooden stocks could take a gentle curve.
- GPU renderer follow-ups (v11.0.0 review): PBO/async readback and an R32F linear-depth target; dirty flag for paint uploads; cached uniform locations; consistent box winding so back faces can be culled; glass in its own mesh (no full rebuild per pane) with falling shards; car/rack/desk silhouettes vs collision; free GL objects before `CloseWindow`; lightning in the sky shader; whiteboards, prints and rain streaks as decals; fade the shadow-map edge.
000. **[P2] Waiting for the user**: which clothing items need rework (uniform, helmets, NVG, vest, gloves, pack, face gear, skin?) and what looks wrong; which gun/view shows the unaligned barrel (side and top views of the M4 look aligned; the first-person hip view angles the gun toward the crosshair by design).
00b. **[P3] Gunsmith**: grip slide range is not per-gun (at the extremes it can sit in the support hand or push bipod legs past the handguard); check each railed gun in `gunview --bare`.
00. **[P2] From reviewer's new-player angle**: spawn-grace badge in the HUD; a 'SEEN' marker when detection starts; extend first-time hints to the noise meter and flashlight.
0. **[P1, mostly done] Review batch 2** (verdict: acceptable with fixes; F1-F5 fixed, see Done). Remaining from review: `mount_<w>_<k>` in Profile.cpp accepts k outside 0..2, no test for appearance-field clamping, flashlight floor beam ignores pitch, blood droplet can land through a wall. Original text: with `game-reviewer`: intimidate (hands-up pose, `surrendered` skipping in more loops), flashlight lighting passes, `ensureSafeSpawn`, appearance profile fields, blood particles. Several rendering changes have not been seen on screen.
0b. **[P2] Intimidate edge cases**: a surrendered soldier is still a listener/target in `deliverSound`, `radioReport`, `updateSquad` for the 1.4 s before removal; dropped weapons are not drawn on the ground; surrendering does not alert nearby soldiers except via the 72 dB shout.
0c. **[P3] Gunsmith**: handles hidden while the gun is turned; consider a keyboard reset and remembering the view per weapon.
0d. **[P3] Flashlight**: no light cone on sprites other than soldiers (grenades, particles), no beam glow on the lens in first person.
2. **[P2, M] Civilian polish**: civilians react only to the player (noise 1600 units, aiming). Ideas: panic when a *soldier* fires nearby; stray enemy bullets can hit running civilians; verify what `hearAcrossFloors`/`enemyHears` do to a civilian transiting floors (unverified); clearer first-time teaching of the mechanic (the single bottom-right note is easy to miss).
3. **[P2, S] saveProfile() per kill** is still called several times per frame on multi-kills (writes are now atomic, but still synchronous). Mark dirty and flush once per frame or ~1 s, plus on round end and exit.
4. **[P2, S] `buildShading` is single-threaded.** Whole startup measured under 2 s on the largest map (0.8 to 1.9 s total, includes window init), so not urgent. If wanted: wrap the row loop in `parallelFor` (src/core/Parallel.h), cache a max-height grid. Measure `buildShading` alone first.
5. **[P2, M] Test coverage for recent features**: no tests for `buildShading` (a wall shades a known cell, interior stays 255), `fireballs` cleared on `switchLevel`, `scopeStep`, shake. `GameTest` needs wrappers for `shadeGrid`/`fireballs`.
6. **[P3, S] `scopeStep` is not reset when swapping to another scoped weapon** (only grepped).
7. **[P3, S] `drawLastEnemies` only marks soldiers on the current floor** while the count includes all floors: if the last soldiers are upstairs the objective says "2 LEFT" and no arrow shows. Optionally point to the stairs.
8. **[P3, M] Blocky floor blood/decals** (16-unit cells, same as other decals). A finer blood layer (8-unit) would look better.
9. **[Open from user] Enemies behind broken window panes appear hidden while aiming**: not reproduced; needs a map and seed. Measured cause so far: the wall around the opening covers part of the body.
11. **[P2, S] 3D soldier leftovers from review (v10.36.0)**: `buildSoldierModel` is rebuilt per soldier per frame (reuse a cleared model, cache head and rifle per look); cylinder caps use 6 corners on 8/10-sided limbs, leaving slivers from end-on views; while leaning, `drawPixelsRegion` samples bilinearly and can pick up a 1 px fringe at the region edge (pad with transparent pixels); `restoreNearer` after the third-person body is now redundant. Not yet seen on screen: civilians, kneeling and hands-up poses in 3D.
10. **Unaddressed ideas from the user's realism list**: soldier/prop shadows beyond the floor, more AI behaviours (grenades, flanking tweaks), further graphics work.

## In progress
(none)

## Done (autonomous workflow)
- v11.15.0 Generated 3D models (tools/modelgen, no Blender) for every gun, attachment, extended magazine, melee weapon and grenade, wired into the game.
- v11.12.1 (user request): E leans right again; aim toggle on B.
- v11.12.0 (user batch, ported onto upstream stairs): E toggles aim, lean right on T; HUD slot bar 1-5; bullets pock props with holes instead of bursting them; tall cover on every outdoor map and 10 soldiers; moving cars on Compound/Town roads that throw people out of the road; see-through glass; rounder close-up soldiers with the detailed M4.
- v11.4.0 Guns drawn through the depth rasteriser with per-pixel light/specular, bevelled boxes, profile prisms (stocks, lower, grip, trigger guard, AK receiver, tube red dot, pistol grips); reloads swing the gun about the grip so the magazine change and the fresh rounds are on screen.
- v11.3.1 Whole windows centred per wall (no half windows at corners, doors, partitions).
- v11.1.0: walking and running animation, rifle weight and idle breathing/weight shifting on the 3D soldier (user request).
- v11.0.0: the world is real textured 3D on the GPU with sun shadows (user request: "actually 3D, like Roblox, with shadows").
- User batch (v10.36.0): staircases are modelled geometry (8 treads per flight, darker risers, a kerb round a down stairwell, all tagged `kTintStep` so they never block movement, paths, shots or sight); a building with an upper floor is drawn two storeys tall from outside (second window row, cornice, plinth) and casts a shadow twice as long; the suppressor became a $300 MUZZLE attachment (the side toggles in the gunsmith and the loadout tab are gone, old profiles migrate); the 8x scope tube is 40 % shorter; enemies are sharper (wider FOV, longer sight, faster identification, slower decay, longer alert hold) without touching what they can hear; the stair camera eases instead of snapping. New screenshot flag `--outside`.
- Trigger discipline AI: a heard shot or radio call no longer pulls the squad in. The nearest pair check (`checkRank`, `bal::CHECK_PAIR`), the rest hold lanes/doorways with `Tactic::Ambush` (`duty`, `holdsPosition`; sentries stay on post); radio reaches 3 allies within 1300 with larger error, nearest two check and others hold (`RadioMsg::duty`); searches and flanks are walks, only sight makes them run; suppressive fire needs the soldier's own sighting (not a heard/radioed lkp); at most 2 push a lost target (`soldiersPushing`) and 2 press a visible one in the open (`soldiersAssaulting`), others take cover; one flanker unless someone has the player in view. Tests: `a_heard_shot_sends_a_pair_...`, `a_radio_call_wakes_...`, `nobody_fires_at_a_position_...`, `a_soldier_who_sees_...`, `only_two_soldiers_close_in_...`.
- Buildings missing walls (user report): swept every layout over many seeds with a closed-shell check (outline fully walled except door/window openings, ground floors, upper floors and basements: all closed) and a building-overlap check. Only real defect found: on the BORDER map the compound's second barracks (y = comp.y + 220 + 1750) ran into the bunker, so two shells cut through each other (walls across rooms, half an outline inside the other building). Barracks now sit above and below the bunker's rows. Tests `building_shells_are_closed`, `floor_shells_are_closed`, `buildings_do_not_overlap`. Could not reproduce any wall that exists in the data but is not drawn (screenshots of compound and town exteriors looked complete).
- Sound rework: synthesised, licence-free gunfire per weapon class (rifle, LMG, SMG, pistol, revolver, shotgun, sniper, suppressed rifle / pistol; 3 variants each for indoor and outdoor reverb, 2 distant variants) and footsteps for eight surfaces (concrete, gravel, grass, wood, metal, carpet, tile, puddle; 5 variants each), from `tools/make_gun_sounds.py` and `tools/make_step_sounds.py`; `Game::surfaceAt` reads zone, floor paint, level and rain; hit marker, selector click, lockpick, window and lamp breakage, melee swish and suppressor thread now play samples instead of beeps. Not auditioned (no ears): checked numerically with `tools/check_sounds.py` and the tests `classify_surface_*`, `surface_lookup_*`, `synthesised_sound_assets_*`.
- Gunsmith: removing the rail kit takes off the parts that sat on the rails at non-stock positions (they are kept); the foregrip is draggable along the handguard (`gripSlide`, `mount_<w>_3`); the nearest handle wins when they overlap; taking a part off forgets its slide (`Fit::clearPart`).
- Gun models: grips, magazines and floorplates rebuilt as continuous pieces along their own slope (`B::strip/tube/cap`, `gripAt` in the pistol): ribs no longer stick out, the AK banana is one curve, the extended SMG/STANAG/M9 magazines are one piece, the lanyard ring is no longer inside the pistol grip. `gunview --bare` shows guns without hands (side/top/back views).
- Flashlight floor beam was nearly invisible at night (it multiplied an already near-black pixel); it now blends toward the unlit ground colour inside the cone, so a warm pool shows on the floor. Seen in a screenshot (`--attach 0 0 0 0 0 18 0 --time 2 --pitch -0.25`; note attachment ids: FLASHLIGHT is 18, 16 is the IR laser).
- Intimidate discoverability: `intimidateTarget()` shared by the key and the HUD; green crosshair and a `[I] ORDER HANDS UP` hint (first ~7 s of eligibility per session). Seen in a screenshot (`--frame-enemy --seed 3`).
- Batch 2 review fixes: surrendered men ignore sound, radio and squad logic (no more shouting 'engaged' with hands up); civilians who surrender give no points and still cost the civilian penalty if shot (`wasCivilian`); `intimidateCd`/`surrenders` reset per round; `ensureSafeSpawn` avoids stair patches and sets `stairLatch`.
- Environment is applied before floors are built, so baked shading uses the right sun (dead rebuild branch removed).
- Batch 1 review fixes (heal bug, civilians as soldiers, tests, README, minor): all applied, one commit each.
- User requests (see PROGRESS.md): stage-edge culling fix, quieter gunshots, safe spawn + grace, intimidate, 25% less enemy damage, stronger grenade throw and path-only preview, flashlight, two-storey exteriors, blood, gunsmith view, player look page, gun detail.
- Civilians no longer block stage clearing; last-enemy markers skip civilians/hidden gunmen (P0 bug I had introduced).
- Dormant sections: civilians and hidden gunmen stay inert.
- Hidden gunman: killed early = normal hostile kill; hit but alive = reveals and fights.
- Civilian panic cascade and a stealth cost (soldiers who see the body get suspicious).
- Atomic saves for profile and settings.
- State reset on restart and floor change (fireballs, shake, civilian notice, scope zoom, stair rise, blood stains).
- Infrastructure: reviewer subagent, `/autodev`, hooks, tracking files.

## Rejected
- Parallelising `buildShading` now: startup is already under 2 s; revisit if load time becomes noticeable (see backlog 4).

## Suggested order for next session
Review verdict for batch 1, then backlog 5 (tests), 3, 1, 6, 7, then 2 and 8; ask `game-reviewer` for a fresh review from a new angle (new player, expert, opponent AI, level designer, atmosphere) once the backlog is thin.
