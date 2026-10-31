# PROGRESS: autonomous dev-team handoff

_A new session reads this first, then IMPROVEMENTS.md and KNOWN_ISSUES.md. Run `/autodev` to resume the loop._

## Status (paused: usage limit approaching)
- Phase: paused. Batch 1 implemented, built and tested; the reviewer's verdict arrived after the pause: **"acceptable with fixes"** (no crash or iterator bug). **None of its fixes have been applied yet** (the pause said not to start new work).
- Branch: main. HEAD at the start of this workflow and still now: **44739c5** (README says 9.1.2).
- **Nothing from this workflow is committed.** All changes are in the working tree (listed below). The user's own workflow handles version numbers (they plan 10.0.0) and pushing. This workflow did **not** change the README `version x.y.z` line, did not push, and used no destructive git commands.
- Last successful build/test: `make` clean (no warnings), `make test` **115 tests, 69015 checks, 0 failures**.
- Project state is not broken. Visual verification: none for batch 1 (no rendering changed).

## Batch 1 review verdict (received after the pause, NOT yet acted on)
Verified OK by the reviewer: no iterator invalidation, `hear(20,false)` can only reach Suspicious/Alert (never Combat), stage clearing latch is fine, atomic save is fine.
Fixes to apply next session, in this order:
1. **P2 bug**: `revealHostile` (GameActors.cpp ~195) sets `health = maxHealth = 60`, so a gunman wounded in `damageEnemy` is healed back (hit for 30 of 40 HP comes back at 60). Keep the damage taken (e.g. `health += 60 - maxHealth` before changing maxHealth).
2. **P1 (pre-existing, more visible now)**: civilians are still treated as soldiers in `deliverSound` (GameSound.cpp ~109), `updateSquad` (GameActors.cpp ~616, can assign them Flank/Ambush), `radioReport` (~689, uses up recipient slots), the killEnemy "squad mate sees body" loop (~999, a civilian can match first and the `break` stops a soldier reacting), and `hearAcrossFloors` (GameLevels.cpp ~301, can pull them across floors as Transits; arrival behaviour unverified). Add `!e.civilian` filters (decide deliberately for concealed gunmen).
3. **Weak/missing tests**: the soldier-suspicion test accepts `hasHeard` (set by the gunshot sound alone), so assert `aw.state == Suspicious` for a soldier in LOS and `Unaware` outside 900 or behind a wall; add a `Settings::save` atomic test; test that a revealed gunman counts in `stageEnemiesLeft` and a hidden one does not block a clear; test the heal fix.
4. **README**: line ~167 ("Kill everyone in the section", "(14 LEFT)") should say the count and red markers cover soldiers and revealed gunmen only, bystanders and undrawn gunmen need not be killed (and that a section can read clear while a hidden gunman is still alive, a design side effect). Line ~247 area should mention panic cascade, wounded gunman draws, hidden-gunman kill is a normal kill, soldiers suspicious at a dead bystander (a first version of this text was added at the civilians section already; check it matches).
5. Minor: in the civilian branch of `killEnemy` check distance before calling `los()`; if `std::rename` fails the `.tmp` is left behind (remove it).

## Where I stopped
- Batch 1 (see Completed) is finished and tested.
- The batch-1 review (a general-purpose agent standing in for `game-reviewer`) returned after the pause; its verdict is recorded above and **not yet acted on**. The `game-reviewer` agent is now registered for future sessions.
- No half-implemented feature exists. The only thing left from batch 1 is acting on that review.

## Next task
1. Apply the batch-1 review fixes listed above (1 to 5), rerun `make` and `make test`, then ask `game-reviewer` to confirm the fixed batch.
2. Then continue the backlog in IMPROVEMENTS.md in the suggested order (concern list below).

## Completed tasks (this workflow)
- Infrastructure: `.claude/agents/game-reviewer.md` (read-only: Read, Grep, Glob), `.claude/commands/autodev.md` (`/autodev`), `.claude/settings.json` hooks (`PreCompact` writes `.claude/last-snapshot.md`; `SessionStart` prints this handoff), `.claude/hooks/*.sh`, `CLAUDE.md`, these three tracking files, `.gitignore` entry for the snapshot.
- Initial review done (10 findings; see IMPROVEMENTS.md).
- **Batch 1 fixes** (all tested, 4 new tests + 1 test-helper fix):
  - Civilians no longer block clearing a stage (`stageEnemiesLeft` skips civilians; this was a real P0 bug I introduced: bystanders carry a stage tag). Test helper `killStage` now kills soldiers only so the existing stage test exercises it.
  - `drawLastEnemies` no longer marks civilians or hidden gunmen.
  - `updateCivilian` ignores the player when the civilian's section is dormant (no reveal, no panic).
  - A hidden gunman killed before drawing is a normal hostile kill; one hit but alive calls `revealHostile`.
  - Shooting a bystander: nearby bystanders panic; soldiers who see the body get `aw.hear(20,false)` (a stealth cost).
  - `Profile::save` and `Settings::save` write `path.tmp` then rename (no half-written files).
  - `resetRound` clears fireballs, shake, civilianNoticeT, civiliansKilled, scopeStep, stairRise and `kPaintBlood` cells; `switchLevel` clears fireballs and shake.
  - README civilians section updated (no version line change).

## Uncommitted files (as of the pause)
Modified: `.gitignore`, `README.md`, `src/core/Profile.cpp`, `src/core/Settings.cpp`, `src/game/GameActors.cpp`, `src/game/GameInit.cpp`, `src/game/GameLevels.cpp`, `src/game/GameStages.cpp`, `tests/test_main.cpp`.
New: `.claude/` (agent, command, hooks, settings.json), `CLAUDE.md`, `IMPROVEMENTS.md`, `KNOWN_ISSUES.md`, `PROGRESS.md`.
(`.claude/last-snapshot.md` is git-ignored.) Do not discard these; the user's workflow will commit them.

## Batch 1 review brief (paste to game-reviewer)
Review the uncommitted diff. Check: iterator/reference invalidation in the new loops over `enemies` in `damageEnemy`/`killEnemy` (does `revealHostile`, `onEnemyStateRaised`, `enemyVoice` or `radioReport` ever push into `enemies`?); any place that still treats civilians as soldiers (minimap in GameHud.cpp, GameLevels transits and `hearAcrossFloors`, `updateSquad`, `radioReport`, grenade/blast logic, `partlyVisible`); whether `aw.hear(20,false)` can jump straight past Suspicious (bal::SUSPICIOUS_AT=30, SUSPICION_PER_DB=2.4); `.tmp` rename when the target directory is missing; README accuracy.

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
