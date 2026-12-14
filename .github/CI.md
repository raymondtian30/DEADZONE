# CI

`.github/workflows/ci.yml` runs on every pull request, on every push to `main`, and by hand (Actions > CI > Run workflow,
or `gh workflow run CI --ref <branch>`). The repository is public, so GitHub-hosted runners cost nothing.

| Job | Runner | What it does |
|---|---|---|
| macOS build | macos-latest | Builds the game, every test binary and the model viewers with `-Werror`, then uploads the binaries |
| Tests (shard i/5) | macos-latest | 5 jobs: the main suite split with `TEST_SHARD=i/5`; together they run every test once |
| UI, sound, capture and mesh checks | macos-latest | `uitests`, `soundtests`, the capture self-test, the mesh manifests and the triangle budget |
| Sanitizer build (ASan + UBSan) | macos-latest | The main suite built with `-fsanitize=address,undefined` |
| Sanitizer tests (shard i/5) | macos-latest | That build run in 5 shards (out-of-bounds, use after free, container overflow, undefined behaviour) |
| Game smoke runs (every map and menu) | macos-latest | `tools/ci_smoke.sh`: the game renders every map, weathers, times of day, aiming, the classic renderer and HUD, menus, debrief and pause without crashing; screenshots kept as an artifact (skipped without a display) |
| Gun model renders (every gun) | macos-latest | `build/gunview` renders every gun in every view; PNGs kept as an artifact |
| SDL input test | macos-latest | `make ogre-input-test`: the Metal front end's SDL input against the real simulation |
| Asset and script checks | ubuntu-latest | Shader pieces agree, world models and the soldier skin are well formed, UI sounds neither clip nor carry DC offset, every Python tool compiles |
| GLSL shader compile | ubuntu-latest | `tools/check_shaders.py`: every embedded GLSL shader compiled by glslang |
| CI passed | ubuntu-latest | Green only when all of the above passed: the one check to require on `main` |
| Gunfire and footstep sounds (not required yet) | ubuntu-latest | `tools/check_sounds.py assets/sounds/real`. Reports only: `step_carpet_4` has a DC offset |

A free account runs 5 macOS jobs at a time: 5 shards run in one wave (more shards would only queue and add start-up time).

Run one shard locally the way CI does:

```bash
make build/tests
TEST_SHARD=3/5 ./build/tests
```

## PR labels and auto-merge

Every open pull request carries status labels:

| Label | Meaning | Set by |
|---|---|---|
| `in progress` | Being worked on, not finished | people / agents |
| `waiting on review` | Finished, eligible for automatic merge | people / agents |
| `ready to merge` | Required CI finished successfully on the latest PR commit and the PR is eligible to merge | Auto-merge only |
| `merge before` | Another PR builds on this one: merge this first (named in a comment) | people / agents |
| `merge after` | Builds on another PR: merge that one first (named in a comment) | people / agents; cleared by the workflow once the PR is based on `main` |
| `waiting on tests` | CI is running on the latest commit | the Auto-merge workflow (added on push, removed when CI finishes) |
| `tests failed` | CI failed on the latest commit | the Auto-merge workflow (removed on the next push or a passing run) |

The Auto-merge workflow merges open, non-draft PRs from this repository targeting `main` when required CI passes
on the current head. No approval or `ready to merge` label is needed. Use a draft or `in progress` to pause merging.
Forks require manual handling. A stacked PR becomes eligible when its base changes to `main`.

CI completion and 30-minute scheduled sweeps process eligible PRs oldest first. The bot
rechecks the head, target, holds and mergeability immediately before each merge.
Moving main alone does not invalidate passing PR CI. After a batch, the bot
dispatches one CI run on main. Integration failures get a shared ci-failure
issue that closes on recovery. Releases still happen at merge time.

## CI failure issues

[Track CI failures](workflows/ci-failures.yml) maintains one `ci-failure` issue per
PR. It checks the latest CI run for the current head and any merge check against
current main. It ignores cancellations, optional sound checks and summary-only
failures. Each report links the run and failed jobs. Cause estimates use log
patterns and can be wrong. Treat excerpts as untrusted output.

The bot replaces the issue body on repeat failures, so keep investigation notes
in comments. Passing CI or closing the PR closes the issue. A later failure
reopens it. A sweep every three hours catches missed events and bot merges.

Run `python3 .github/ci_failures.py` with authenticated GitHub CLI for a read-only
preview. Run `python3 -m unittest discover -s .github` for offline tests.

After a confirmed auto-merge into main, the bot deletes the remote source branch
if it still points at the merged commit. It closes any still-open issues in this
repository that GitHub lists as resolved by the PR (use `Fixes #123`), plus the
PR's own automated CI failure report. A mention like `Related to #123` leaves
the issue open for further work.

The `pr open` label stays on an open issue while any open PR links it for
closure or has a line starting with `Issue #123` or `Addresses #123`. These
descriptive references set the label without closing a partially resolved issue.

## Merge conflicts

The conflict tracker runs after Auto-merge processes PR updates, on pushes to
main, on PR closure and at minutes 7 and 37 each hour. It compares the PR head
to its actual target using Git's merge-tree command. It maintains one
`merge conflict` issue per affected PR, lists the files and closes the report
when the PR closes or GitHub confirms it can merge. Unknown results are retried
and otherwise left alone. Keep notes in comments because the body is generated.

### README conflicts

Once a PR passes CI, Auto-merge can resolve a text conflict confined to the
root README.md. It keeps clean edits from both sides, takes the PR text where
edits overlap and keeps the higher numeric version. The bot merges main into
the PR branch with a normal fast-forward push, then checks the exact new head
before merging the PR. It uses the original PR CI result and tests the combined
changes in the batch integration run. If interrupted it must reproduce the
resolution tree before reusing that result.

### Lines both sides added

Sibling PRs often add code at the same place (new tests before the same `TEST`,
a new declaration after the same line). Once each merges, the next conflicts,
over and over. When every conflicting hunk in a text file is lines that main and
the PR both added, with nothing changed or removed there, Auto-merge keeps both
(main's first), resolves README.md as above, and pushes that merge to the PR
branch. Combined code is new code, so the bot dispatches CI on that head
(`Merge check <sha>`) and merges only after that run passes. Any other conflict
(a line both sides changed, a deleted or binary file) still needs a person.
