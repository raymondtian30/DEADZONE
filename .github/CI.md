# CI

`.github/workflows/ci.yml` runs on every pull request, on every push to `main`, and by hand (Actions > CI > Run workflow,
or `gh workflow run CI --ref <branch>`). The repository is public, so GitHub-hosted runners cost nothing.

| Job | Runner | What it does |
|---|---|---|
| macOS build | macos-latest | Builds the game and every test binary with `-Werror`, then uploads the binaries |
| Tests (shard i/5) | macos-latest | 5 jobs: the main suite split with `TEST_SHARD=i/5`; together they run every test once |
| UI, sound, capture and mesh checks | macos-latest | `uitests`, `soundtests`, the capture self-test, the mesh manifests and the triangle budget |
| CI passed | ubuntu-latest | Green only when all of the above passed: the one check to require on `main` |
| Linux (build + make test) | ubuntu-24.04 | Informational (`continue-on-error`): a few tests still differ on GCC/glibc |

A free account runs 5 macOS jobs at a time: 5 shards run in one wave (more shards would only queue and add start-up time).

Run one shard locally the way CI does:

```bash
make build/tests
TEST_SHARD=3/5 ./build/tests
```
