# CI

`.github/workflows/ci.yml` runs on every pull request, on every push to `main`, and by hand (Actions > CI > Run workflow,
or `gh workflow run CI --ref <branch>`). The repository is public, so GitHub-hosted runners cost nothing.

| Job | Runner | What it does |
|---|---|---|
| Changed files | ubuntu-latest | Lists a pull request's changed files. Only when every one is documentation (a Markdown file other than `README.md`, or anything under `docs/`) are the two macOS jobs skipped |
| macOS build and tests | macos-latest | Builds the game, every test binary and the model viewers with `-Werror`, then runs on that build: the main suite in 5 shards (`TEST_SHARD=i/5`, 3 at a time; together they run every test once); `uitests`, `soundtests`, the capture self-test, the mesh manifests and the triangle budget; `tools/ci_smoke.sh` (every map, weathers, times of day, aiming, the classic renderer and HUD, menus, debrief and pause, skipped without a display; screenshots kept as an artifact); `build/gunview` for every gun in every view (PNGs kept as an artifact); and `make ogre-input-test`, the Metal front end's SDL input against the real simulation. Every test step runs even if an earlier one failed |
| Sanitizer build and tests (ASan + UBSan) | macos-latest | The main suite built with `-fsanitize=address,undefined`, run in 5 shards, 3 at a time (out-of-bounds, use after free, container overflow, undefined behaviour) |
| Asset and script checks | ubuntu-latest | Shader pieces agree, world models and the soldier skin are well formed, UI sounds neither clip nor carry DC offset, every Python tool compiles |
| GLSL shader compile | ubuntu-latest | `tools/check_shaders.py`: every embedded GLSL shader compiled by glslang |
| CI passed | ubuntu-latest | Green only when all of the above passed (the macOS jobs may be skipped only for a documentation-only pull request): the one check to require on `main` |
| Gunfire and footstep sounds (not required yet) | ubuntu-latest | `tools/check_sounds.py assets/sounds/real`. Reports peak, RMS and DC offset without blocking merges. |

A free account runs 5 macOS jobs at a time. Each CI run uses 2 of them, so two or three pull requests are tested at
once. `tools/ci_run_shards.sh` runs the shards of one suite side by side on one runner (3 cores), each in its own work
folder with its own `build/`, `HOME` and temp folder, so shards never share a file; it prints every shard's log and
fails naming the shards that failed. A shard still running after `SHARD_TIMEOUT` seconds (default 2400) is
stopped and fails with status 124, so a hang is named with its log instead of running the job out of time. When Auto-merge merges a pull request it cancels that pull request's CI runs that
are still queued or running, since nothing they test can merge any more.

Run every shard locally the way CI does (after `make build/tests`): `tools/ci_run_shards.sh build/tests 5 3 build/shard-logs`.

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
issue that closes on recovery.

**Every merge that bumps the version is a release.** Branches pick version numbers independently, so a PR's number
may already be on `main` by the time it merges. The bot then merges `main` into the PR with the README's `version`
line moved past `main`'s, at the PR's own level (`x.0.0` major, `x.y.0` minor, anything else patch), and merges that
on the PR's green CI, the same way it resolves a README conflict ([readme_merge.py](readme_merge.py)). A PR that did
not touch the version line keeps `main`'s and gets no release.

**Robustness.** A push to a PR only marks `waiting on tests`, in its own job outside the merge queue's concurrency
group, so it never displaces a pending CI-completion run. GitHub keeps only one pending run per group and often
skips scheduled runs, so each CI-completion run also checks every open PR whose CI went green in the last day. Each
PR is handled in its own subshell: an error on one PR (an API hiccup, a label or branch call) is a warning and the
run goes on to the next, instead of stopping every PR after it.

The release is made right after the merge, before branch and issue cleanup (a cleanup error used to lose it), from
the merge commit itself (`readme_merge.py --release-version`): only when that merge changed the README's version
line, and at that commit, so a later merge or a version left unreleased by a hand merge cannot be released under
the wrong notes.

**Stuck runs are re-run.** A PR whose latest CI run was cancelled with nothing newer (more than 10 minutes ago, at
most twice) gets that run re-run, and a first attempt that failed only in setup (Set up job, checkout, or an
`Install ...` step: brew, apt or pip over the network) gets its failed jobs re-run once. A real test failure, or a
merge check whose merge conflicted, is left as it is.

**main always gets a result.** Pull request runs (and merge checks of the same commit) cancel their older run;
`main`'s runs never do. Every merge used to cancel the run before it, so `main` itself was never tested to the end.
A newer `main` run waits behind the running one.

**CI tests itself.** The asset-check job runs `python3 -m unittest discover -s .github` on every pull request: the
merge bot's resolver (`test_readme_merge.py`), the CI failure and conflict trackers, the shard runner
(`test_ci_shards.py`: every shard once, failures and hangs named) and the workflows (`test_workflows.py`: every
shell step parses, every job has a time limit, `CI passed` gates every required job, `main` is never cancelled,
the merge queue's rules). A change to any of them is tested before it merges, not after. `test_workflows.py`
needs PyYAML (`pip install pyyaml`); without it those tests are skipped.

A docs-only pull request (which skips the macOS jobs) is judged on every path it touches, including a renamed file's
old path: moving code into a Markdown file is not documentation only.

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

When a merged PR closes another PR's `ci-failure` report this way (`Fixes #<report>`),
the bot also merges main into that other PR and dispatches a "Merge check" CI run on the
result. If it passes, Auto-merge merges that PR too; if it fails, the tracker reopens its
report. Drafts, `in progress` PRs, forks and branches that conflict with main are left for
a manual push.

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
