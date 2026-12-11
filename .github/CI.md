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
| CI passed | ubuntu-latest | Green only when all of the above passed: the one check to require on `main` |
| Linux tests (not required yet) | ubuntu-latest | The main suite with g++. Reports only until the RNG fix (#493) lands |
| GLSL shader compile (not required yet) | ubuntu-latest | `tools/check_shaders.py` with glslang. Reports only: never run in CI before |
| Gunfire and footstep sounds (not required yet) | ubuntu-latest | `tools/check_sounds.py assets/sounds/real`. Reports only: `step_carpet_4` has a DC offset |

A free account runs 5 macOS jobs at a time: 5 shards run in one wave (more shards would only queue and add start-up time).

Run one shard locally the way CI does:

```bash
make build/tests
TEST_SHARD=3/5 ./build/tests
```

## Auto-merge

`.github/workflows/automerge.yml` merges a pull request once it is done and green: not a draft, labelled `automerge`,
based on `main`, and the latest CI run on its current commit passed. If `main` moved after that run started, it runs CI
again first. After merging it creates the release when README.md's `version` line names a new version. It runs when CI
finishes, when the label is added or a draft is marked ready, by hand (Actions > Auto-merge > Run workflow), and every
30 minutes over all open labelled PRs (the sweep catches re-runs and stacked PRs moved to `main`, which send no event).
Leave the label off unfinished or unverified work.
