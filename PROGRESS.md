# PROGRESS: autonomous dev-team handoff

_A new session reads this first, then IMPROVEMENTS.md and KNOWN_ISSUES.md. Run `/autodev` to resume the loop._

## Status
- Phase: batch 1 review fixes applied; user-requested batch 2 implemented. All tests pass.
- Branch: main. Start of this workflow: 44739c5 (README 9.1.2). Current HEAD: 6e84835 (22 commits since, one per fix, descriptive messages; the user asked for a commit per fix).
- **Versioning and pushing now follow CLAUDE.md (bump README, commit vX.Y.Z, push)**.
- Last build/test: `make` clean, `make test` **127 tests, 69933 checks, 0 failures**. game-reviewer reviewed batch 2 (acceptable with fixes); F1-F5 applied. Its new-player ideas (first-time hint for the intimidate key, crosshair tint on a valid target, spawn-grace badge) are not yet in the backlog as items: add them.
- Uncommitted: `CLAUDE.md` has a stray `r` typed before its first heading (an accidental edit in the IDE, not by this workflow). Left as is; remove it or ignore it.

## What was done since the pause (each is its own commit)
Batch 1 review fixes: wounded hidden gunman keeps damage; civilians are no longer soldiers in sound/squad/radio/callout/floor-transit code; tests strengthened; README stage text; `.tmp` cleanup on failed rename.
User requests: corpses/soldiers you walked past no longer drawn (`enemyCullAngle`); quieter gunshots (`bal::GUNSHOT_VOLUME`); safe spawn + 8 s grace (`ensureSafeSpawn`, `spawnGraceT`); intimidate key (`I`, `Game::intimidate`, surrender/alert rules, +100 points); enemies do 25% less damage; grenades thrown harder/further (flat throw lands about 36 m) and the preview is only a line; flashlight attachment (laser slot, L toggles, lights a cone, makes you 40% more visible); buildings with an upper floor look two-storey from outside (`kTintStorey`, belt course + plinth); realistic blood (gravity droplets, streaks, stains where they land, mist, pool); gunsmith right-drag turn / middle-drag move / wheel zoom / RESET VIEW; player appearance (skin, face gear, plate carrier, gloves, pack) on a LOOK page; more gun detail.

## Not verified visually (no display during most of this session)
Flashlight beam, second-storey look, gunsmith view controls, LOOK page, crumple animation, intimidate hands-up pose, corner blood note, scope changes, shadows on other maps. Only generator/logic tests and the offline gun viewer (`make gunview`, no display needed) were used. Look at these first when a display is available.

## Uncommitted: true-perspective camera (not built, not run)
raylib is not installed on this machine, so only `clang++ -fsyntax-only` on the non-raylib sources was done. The camera is now a pinhole: columns are spaced by `atan` (`columnAngle` / `screenXOfAngle`), one focal length (`focal()`) drives both axes with walls `cfg::WALL_WORLD_HEIGHT` (170) units tall (replaces `WALL_SCALE`, which drew walls about 2.2x too tall), pitch moves the horizon by `focal * tan(pitch)` (`aimSlope` matches), and jumping and stairs raise `eyeFrac()` instead of sliding the horizon. Tests updated (aim pitch helpers, zoom, headshot band) plus two new ones. Build, `make test`, and look at it before committing.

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
