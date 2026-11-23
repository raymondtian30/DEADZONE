# R12 renderer-seam inspection and review

Scope: R07 (e25e3fb), R08 (dcdbbc0), R09/R10 extraction (d9dba2a, v11.73.10), R11 capture (0957303), and the mesh-reference repair committed with R12.

## R11 capture inspection

Artifacts are local under `build/ogre-baseline/R11` (not committed). Binaries: `before` = dcdbbc0, `after` = d9dba2a. Layout 0, seed 1, `--center --yaw 0.6 --pitch 0 --time 0 --weather 0 --frames 240 --fixed-step --perf`; wall samples 31–240 (210 per run).

| Run | Before median / p95 (ms) | After median / p95 (ms) |
|---|---|---|
| 1 | 20.35 / 24.29 | 33.27 / 33.58 (30 Hz pacing lock) |
| 1b (re-run) | 19.82 / 23.80 | 19.65 / 23.95 |
| 2 | 22.52 / 28.48 | 20.50 / 25.74 |
| 3 | 19.37 / 25.10 | 19.78 / 25.76 |
| 4 | 20.24 / 26.11 | 20.99 / 27.18 |
| 5 (re-run) | 19.48 / 26.33 | 19.87 / 26.18 |

- All twelve PNGs share sha256 `bdafcfba763cf02aa29b74b5e8a3378313ddbd93d7040c44a16299d4d15bd96e`.
- after-1: CPU update+render average 22.98 ms, in line with the other runs, so the 33 ms wall median is display pacing, not work. The 1b re-run confirms it.
- Pair 5's first launch was killed when the previous session ended (empty log, no PNG). The pair was re-run alone with 10 s idle before each launch.
- The host switched from battery to AC power during the series. Conclusion: no regression above about 5 % in this scene. `buildWorldMesh` runs only when the world signature changes, so this capture barely exercises it.

## Mesh-reference repair

The in-suite `world_mesh_seed_one_references` test depended on running first, because `WorldModel` assigns scanned-texture layers on first use. It is replaced by `tests/mesh_reference.cpp` (`build/mesh_reference`), which prints `layout hash vertices indices` for layouts 0–8, seed 1, from a fresh process. `make test` diffs that output against `docs/ogre/R08-mesh-reference.txt` when the host, compiler and flags match the R08 toolchain; elsewhere it checks mesh invariants only, and `MESH_REFERENCE=<file>` supplies a manifest for another toolchain.

Verification: `make -j8 test` passed with an exact manifest match (simulation 418 tests / 2,123,876 checks, UI 12 / 186, sound 3 / 559, 0 failures). `make test MESH_REFERENCE=<copy with one hash digit changed>` failed with exit 2. The game and three viewers built.

## Review (game-reviewer subagent)

Verdict: acceptable with fixes. No defect found in the extraction: the dispatcher keeps the original emit order, adjacent-floor index offsets are taken before insertion, and the hash covers every `Vert` field. Findings, each now a child block in the plan:

1. P1 → R12a/R12b. The manifest gate keys on the kernel version and full compiler string, so a routine OS or Xcode update silently turns the comparison into a skip.
2. P1 → R12c. `GameTest::worldMesh` builds a fresh ground floor, so the uppers merge, storey branches, upper-floor clip and basements are not hash-pinned.
3. P2 → R12d. `modelTex` stores a first-come texture slot, so adding a scanned model to one layout shifts later layouts' hashes. OGRE material binding must look up `texturePaths()[layer]`, not treat layers as stable IDs.
4. P2 → R12e. Helper tests use loose bounds, skip the scanned-model branch, and leave `mat`, `glow`, foliage encoding, arches and `gutterAcross` without focused assertions.
5. P2 → R12f. The < 400k triangle budget is enforced on seed 3's ground mesh only; seed 1 already exceeds it on ESTATE (433,970) and BORDER (407,885), and the drawn frame adds uppers and the floor below.
6. P3 → R12a. A manifest diff failure stops `make test` before the three suites run.

Not checked by the reviewer: a line-by-line dcdbbc0 → d9dba2a diff, the web build, `refreshUpperMeshes` internals.

## R12g re-review (game-reviewer subagent)

Scope: R12a–f (4ee8b39, 00c1388, 2822d3c, 95e7fbb, c50151d, c2c1f0d). Verdict: acceptable with fixes; nothing blocks Gate R once the fixes below are in.

Original findings: 2 (multi-floor), 4 (helper tests) and 6 (suite order) resolved. 1 (silent skip), 3 (slot numbers) and 5 (budget) partially resolved: the flag, binding rule and budget were not written into the gate or enforced. New findings and their repairs, all in the R12g commit:

| # | Finding | Repair |
|---|---|---|
| 1 | The compare script's fixed base has no rebase rule | Rebase rule in the script header; Gate R text names `MESH_REFERENCE_REQUIRED=1`, the script and the rule |
| 2 | The 500,000-triangle requirement is not enforced; the dynamic mesh and soldiers are not mentioned | `make test` runs `build/mesh_reference --triangles 5 --max 500000`; the R12f record lists what the count excludes |
| 3 | A killed run plus `make clean` leaves a registered, missing worktree | `git worktree prune` before `worktree add` |
| 4 | The flag gate compares make-time flags, not object flags; `build/mesh_reference` lacked the `Makefile` prerequisite | Prerequisite added; Makefile comment says to `make clean` before a check with other flags |
| 5 | An out-of-range `modelTex` would be hashed raw, bringing build order back silently | `mesh_reference` rejects any vertex whose `modelTex` is not -1 or a registered layer |
| 6 | `bit(kFoliage) << 1` stands for `kBark`; a redundant `kPlastic` test | Written as `bit(kBark)`; duplicate removed; a comment states when the pinned numbers may change |
| — | Binding rule from finding 3 missing from the plan | W02 now says to bind by `texturePaths()[layer]` and never treat layers as IDs |

Verification: `make -j8 test MESH_REFERENCE_REQUIRED=1` passed (421 + 12 + 3 tests, 2,124,813 checks; manifest, build-order and triangle-cap checks passed). `--triangles 1 --max 440000` exited 1 naming the three ESTATE cases over the cap. With a registered worktree whose directory was deleted, `tools/mesh_reference_compare.sh` pruned it and reported 36 cases matching dcdbbc0.

Correction to the R11 inspection above: the cause of pair 5's empty first log was not established. Attributing it to the end of the previous session was an inference; the display had also gone to sleep around that time, and a later launch with the display asleep failed with "Could not open a window".
