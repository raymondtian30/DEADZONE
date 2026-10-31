# IMPROVEMENTS

Priority: P0 broken/crash, P1 major, P2 polish, P3 small. Complexity: S/M/L.

## Backlog (from the initial review, not yet done)
1. **[P2, S] Floors use the previous map's environment for `buildShading`** (GameInit.cpp `loadLevel`: floors run `onMapBuilt` before `applyEnvironment`). No visible effect today (floors are indoor), but latent. Fix: call `applyEnvironment` first, or build shading after it. Also the "sun may have moved" rebuild in `applyEnvironment` is guarded by `!gridStart.empty()`, which is empty after the stash.
2. **[P2, M] Civilian polish**: civilians react only to the player (noise 1600 units, aiming). Ideas: panic when a *soldier* fires nearby; stray enemy bullets can hit running civilians; verify what `hearAcrossFloors`/`enemyHears` do to a civilian transiting floors (unverified); clearer first-time teaching of the mechanic (the single bottom-right note is easy to miss).
3. **[P2, S] saveProfile() per kill** is still called several times per frame on multi-kills (writes are now atomic, but still synchronous). Mark dirty and flush once per frame or ~1 s, plus on round end and exit.
4. **[P2, S] `buildShading` is single-threaded.** Whole startup measured under 2 s on the largest map (0.8 to 1.9 s total, includes window init), so not urgent. If wanted: wrap the row loop in `parallelFor` (src/core/Parallel.h), cache a max-height grid. Measure `buildShading` alone first.
5. **[P2, M] Test coverage for recent features**: no tests for `buildShading` (a wall shades a known cell, interior stays 255), `fireballs` cleared on `switchLevel`, `scopeStep`, shake. `GameTest` needs wrappers for `shadeGrid`/`fireballs`.
6. **[P3, S] `scopeStep` is not reset when swapping to another scoped weapon** (only grepped).
7. **[P3, S] `drawLastEnemies` only marks soldiers on the current floor** while the count includes all floors: if the last soldiers are upstairs the objective says "2 LEFT" and no arrow shows. Optionally point to the stairs.
8. **[P3, M] Blocky floor blood/decals** (16-unit cells, same as other decals). A finer blood layer (8-unit) would look better.
9. **[Open from user] Enemies behind broken window panes appear hidden while aiming**: not reproduced; needs a map and seed. Measured cause so far: the wall around the opening covers part of the body.
10. **Unaddressed ideas from the user's realism list**: soldier/prop shadows beyond the floor, more AI behaviours (grenades, flanking tweaks), further graphics work.

## In progress
- Batch 1 review fixes (verdict "acceptable with fixes" received, not applied; full list in PROGRESS.md): wounded-gunman heal bug (P2), civilians still counted as soldiers in sound/squad/radio/death-callout/floor-transit code (P1), weak soldier-suspicion test and missing tests (P2), stale README stage text (P2), minor `los()` ordering and leftover `.tmp` on failed rename (P3).

## Done (autonomous workflow)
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
