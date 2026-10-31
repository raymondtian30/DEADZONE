# FPS Game: project facts for Claude Code sessions

A first-person shooter in C++17 + raylib: a CPU raycaster (walls, floors, sprites are software-rendered into `worldPx`, then drawn through a raylib canvas), procedural maps, stealth AI with hearing and sight, destructible props, civilians, stages, floors and basements.

## Build, test, run

- `make` builds `build/fpsgame`. `make test` builds and runs the headless suite (`tests/test_main.cpp`, one file, `GameTest` is the only friend of `Game`, so tests that touch private state need a wrapper method on `GameTest`).
- Screenshots (need a display; fail with "no display available" otherwise): `build/fpsgame --screenshot out.png [--layout N --seed N --frames N --frame-enemy --kill --blast --aim --crouch --pitch R --time 0|1|2 --weather 0..3 --primary N --secondary N --stairs ...]`. The full flag list is in the comment at the top of `src/main.cpp`.
- The project folder name contains a narrow no-break space before "AM". Use `cd ~/Downloads/FPS*/` instead of typing the path.
- Only `main.cpp`, `audio/`, `gfx/` and `ui/` include raylib. `src/core/` and the simulation are platform independent. `src/game/Game.h` is the central class; `Enemy`/`Player` are in `src/entities/Entities.h`; balance numbers are in `src/core/Balance.h`; weapons in `src/core/Weapons.h`.

## Rules for this repo

- **Do not touch version numbers, release or push** while working in the autonomous dev-team mode (see `PROGRESS.md`). The user runs their own version/push workflow (their next version is 10.0.0). Never run destructive git commands (`reset --hard`, force push, `checkout --` on files with unsaved work).
- If a change is player-visible, update the matching section of `README.md` (without touching the `version x.y.z` line).
- Never claim to have seen something you only compiled. If there is no display, say so.
- New logic gets a test in `tests/test_main.cpp` when it can be tested headlessly.
- Tracking files: `PROGRESS.md` (current status and handoff), `IMPROVEMENTS.md` (backlog, done, rejected), `KNOWN_ISSUES.md`.

## Autonomous workflow

Run `/autodev` to start (or resume) the loop described in `.claude/commands/autodev.md`. The reviewer is the `game-reviewer` subagent (`.claude/agents/game-reviewer.md`, read-only).
