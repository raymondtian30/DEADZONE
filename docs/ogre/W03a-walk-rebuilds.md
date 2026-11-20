# W03a — The level re-sent while walking

## Why it happens

`Game::worldSignature()` includes the player's 400-unit cell (`GameWorld3D.cpp`, added in v11.65.0 with the scanned world models). Scanned models choose their level of detail from the player's distance (`scanned()` and `appendPerimeter()`): the full model within 350 units, a lighter LOD within 1000, and the built-in box beyond that. The static mesh therefore really changes as the player walks, so the position term stays. Legacy rebuilds and re-uploads at the same moments.

## Measured (2026-11-20, Apple M3)

`build/fpsgame-ogre --walk-check` walks back and forth across every cell, twice over layout 0 and once over layout 5, starting at seed 1. Each cell entered triggers a static re-send. Times are medians per re-send, with p95 in brackets. "Before" is the W03 code and "after" is this block.

| Part | Layout 0 before | Layout 0 after | Layout 5 before | Layout 5 after |
| --- | --- | --- | --- | --- |
| Game `buildWorldMesh` and floors (legacy pays this too) | 4.5 (5.0) | 4.4 (4.9) | 6.6 (6.9) | 6.6 (7.0) |
| OgreWorld release (now: compare and release) | 0.03 | 1.2 (1.4) | 0.03 | 1.8 (2.3) |
| OgreWorld grouping (`worldgroups::split`) | 7.9 (8.6) | 3.0 (3.3) | 11.8 (12.4) | 4.9 (5.7) |
| OgreWorld GPU upload | 2.2 (2.9) | 0.4 (1.5) | 3.2 (4.0) | 0.35 (2.2) |
| **OGRE side in total** | **10.1** | **4.5** | **15.0** | **7.1** |
| Groups re-uploaded | all, about 45 | 9 (max 49) | all, about 42 | 7 (max 40) |

824 re-sends (layout 0) and 664 (layout 5). Before the change, the OGRE side alone took 10–15 ms. Added to the game's 4.5–6.6 ms, that overran a 16.7 ms frame on every cell crossing. Now the OGRE side costs about the same as the game's own build: 9 ms in total on layout 0 and 14 ms on layout 5.

VaoManager pool use stays level: 41,059 → 41,790 KB on layout 0 and 53,755 → 53,500 KB on layout 5. Pool capacity grew by one 32 MB pool on each layout across all those rebuilds, because kept meshes sit between freed blocks. The check fails if capacity more than doubles. Max times include the first re-send, when the game loads `.mdl` files from disk (316 ms and 540 ms for the game build).

## What changed

- `worldgroups::split` ([WorldGroups.h](../../src/platform/ogre/WorldGroups.h)) runs both passes on the game's worker pool (`core/Parallel.h`). Orientation and the packed group key are computed per triangle chunk. Groups are compacted one per task, each worker keeping its own stamp/remap tables between calls; stamps are unique per group, so the tables never need clearing. Group naming stays serial and in order, so the output is identical. On its own, `split` went from 7.5 to 2.5 ms (layout 0) and from 11.1 to 4.2 ms (layout 5), measured best of 8 in a headless benchmark.
- `OgreWorld::setStatic` keeps each group's uploaded CPU data. A group that comes out byte for byte the same (`memcmp`) keeps its Mesh and Item. Changed and vanished groups are released and only new ones are uploaded. Keeping the CPU copies costs about 52 bytes per group vertex plus 12 bytes per triangle: about 15–25 MB per level.

## Decision

Keep the position term: LOD depends on it. Keep the full re-send through `Game::syncStaticMesh`, but make it cheap on the OGRE side as described above. If V07's warmed frame-time cases still show a spike at cell crossings, the next step is to build the game mesh and the split off the frame thread and swap the result in a frame later. That is not planned as a block until V07 measures it.

## Checks

The `--rebuild-check`, `--world-check` and `--axis-fixture` checks still pass. The headless `ogre_*` tests pass unchanged; the grouping output did not change. `make test MESH_REFERENCE_REQUIRED=1` passed: 429 tests with 0 failures, UI 13/0 and sound 3/0, and the mesh manifest is unchanged. `make ogre-ui-test` passed 2/0.
