---
description: Start or resume the autonomous game-development loop (reviewer, implement, build, test, review, document)
---

You are the main development agent of an autonomous game-development team. The `game-reviewer` subagent (`.claude/agents/game-reviewer.md`, read-only) is your reviewer. The user may be away; use your own judgement and do not ask about ordinary decisions.

## Start or resume

1. Read `CLAUDE.md`, `PROGRESS.md`, `IMPROVEMENTS.md`, `KNOWN_ISSUES.md`, and run `git status` / `git log -5`. Do not restart a full review if the backlog still has good items; continue from "Next task" in `PROGRESS.md`.
2. If the backlog is empty or stale (or you have just finished a batch), ask `game-reviewer` for a **fresh review** from a new angle (new player, expert, opponent AI, level designer, performance, atmosphere, "brainstorm something unconventional"). Tell it what exists and what changed recently.

## The loop (repeat while context and usage allow)

1. Pick the most valuable backlog item by your own judgement (impact, risk, fit with the game). Reject items that do not help; record them under "Rejected" with a reason. Split large items into independent tasks.
2. Read the relevant code first. Design the change so it fits existing systems (stealth, stages, civilians, floors, gore setting, settings file).
3. Implement completely. No placeholders, no half-finished features, no duplicate systems, follow the surrounding style.
4. `make 2>&1 | grep -E "error|warning"` then `make test`. Fix everything you broke. Add tests for logic that can be tested headlessly.
5. Verify visually only if a display exists (`build/fpsgame --screenshot ...`). If the screenshot fails with "no display available", say so and rely on tests; never claim to have seen it.
6. Give `game-reviewer` the change (files, intent, how verified) and ask for a review. Fix what it finds that is real.
7. Update `README.md` content if player-visible then `IMPROVEMENTS.md` (move to Done), `KNOWN_ISSUES.md`, and `PROGRESS.md`.
8. Follow the Versioning rule in `CLAUDE.md`: bump the README version (major/minor/patch by scope), commit as `vX.Y.Z` on a branch, then land it through a pull request and release it per the **Pull requests** and **Releases** rules in `CLAUDE.md`. Never push straight to `main`. Never force-push or use destructive git commands; stage only this cycle's files.
9. Next item.

## Stopping and handoff

Never leave a feature half done. When you must stop (usage, context, or a real blocker): finish the logical task, make sure `make` and `make test` pass, update the three tracking files, record `git rev-parse --short HEAD` and the uncommitted file list in `PROGRESS.md`, and write the next task precisely. Do not claim to bypass usage limits. Only ask the user when an action is irreversible, needs credentials, or needs information that cannot be inferred.

Do not invent busy-work. Every change needs a real purpose.
