# FPS Game: project facts for Claude Code sessions

**Every Claude working on this repo follows this file**: every Claude Code session (CLI, desktop, web, IDE), every subagent and every teammate. When you start a subagent or hand work to another Claude, tell it to read and follow `CLAUDE.md` first.

A first-person shooter in C++17 + raylib: a CPU raycaster (walls, floors, sprites are software-rendered into `worldPx`, then drawn through a raylib canvas), procedural maps, stealth AI with hearing and sight, destructible props, civilians, stages, floors and basements.

## Build, test, run

- `make` builds `build/fpsgame`. `make test` builds and runs the headless suite (`tests/test_main.cpp`, one file, `GameTest` is the only friend of `Game`, so tests that touch private state need a wrapper method on `GameTest`).
- Screenshots (need a display; fail with "no display available" otherwise): `build/fpsgame --screenshot out.png [--layout N --seed N --frames N --frame-enemy --kill --blast --aim --crouch --pitch R --time 0|1|2 --weather 0..3 --primary N --secondary N --stairs ...]`. The full flag list is in the comment at the top of `src/main.cpp`.
- The project folder name contains a narrow no-break space before "AM". Use `cd ~/Downloads/FPS*/` instead of typing the path.
- 3D models: `tools/modelgen/run.sh [name]` regenerates `assets/models/` from the Python scripts in `tools/modelgen/assets/` (see its README). New model work goes there, not by hand.
- Only `main.cpp`, `audio/`, `gfx/` and `ui/` include raylib. `src/core/` and the simulation are platform independent. `src/game/Game.h` is the central class; `Enemy`/`Player` are in `src/entities/Entities.h`; balance numbers are in `src/core/Balance.h`; weapons in `src/core/Weapons.h`.

## Rules for this repo

- **Sync first:** if an hour or more has passed since the repo was last worked on (check the newest commit time and the newest working-tree change), run `git fetch` and `git pull` from `origin` before doing anything else. With uncommitted work, do `git stash push -u`, `git pull --ff-only`, `git stash pop`, then resolve any conflicts and rebuild. Never discard local work to make a pull succeed.
- **Versioning:** the version is `x.y.z` on the `version` line of `README.md`. Major (x) for an overhaul, minor (y) for a new feature or significant improvement, patch (z) for a small fix or tweak; bumping resets the lower parts to zero. Read the current value first. Commit message is `vX.Y.Z`, with ` - one-sentence description` for each update. After each completed, built, tested and reviewed improvement cycle: bump, commit, and land it through a pull request (see **Pull requests**). Never force-push. Never run destructive git commands (`reset --hard`, `checkout --` on files with unsaved work). Stage only the files that belong to the cycle.
- **Pull requests:** every change reaches `main` through a GitHub pull request. Never push commits straight to `main`. Work on a branch (`git switch -c <short-topic>` from an up-to-date `main`), push it with `git push -u origin <branch>`, open the PR with `gh pr create --base main --title "vX.Y.Z - <one-sentence description>" --body "<what changed, how it was built, tested and reviewed>"` (use the commit message as the title for commits that do not change the version), then merge it with `gh pr merge --merge --delete-branch`, `git switch main`, `git pull --ff-only`, and verify with `gh pr view <number> --json state` that it shows `MERGED`. This applies to handoff and notes-only commits too.
- **Releases:** every merged pull request that changes the version is a GitHub release. After the PR is merged and `main` is pulled, run `gh release create vX.Y.Z --target "$(git rev-parse HEAD)" --title "vX.Y.Z" --notes "<the one-sentence description, plus anything a player should know>"`, then check that it shows with `gh release list` (`--target` needs the full SHA; a short one is refused). Commits that do not change the version (handoff or notes only) get no release.
- **CLAUDE.md:** do not stage or commit `CLAUDE.md` unless the user asks for it in that session.
- **Branches:** delete workflow branches (local and on `origin`) once you are done with them and confident they will not be used again. If unsure, leave the branch and note it in `PROGRESS.md`.
- If a change is player-visible, update the matching section of `README.md`.
- Never claim to have seen something you only compiled. If there is no display, say so.
- New logic gets a test in `tests/test_main.cpp` when it can be tested headlessly.
- Tracking files: `PROGRESS.md` (current status and handoff), `IMPROVEMENTS.md` (backlog, done, rejected), `KNOWN_ISSUES.md`.

## Autonomous workflow

Run `/autodev` to start (or resume) the loop described in `.claude/commands/autodev.md`. The reviewer is the `game-reviewer` subagent (`.claude/agents/game-reviewer.md`, read-only).
