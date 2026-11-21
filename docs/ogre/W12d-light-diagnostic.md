# W12d — Lighting diagnostic: one shadow setting, a safe cluster readback

## Causes

- **Shadow mode.** The compositor took `--shadow-splits` (default 3) for both commands, while the output was labelled by the command name. So `--light-check`, meant as the shadows-off run, actually rendered with three cascades.
- **Crash.** OGRE caches a Forward+ grid per camera and per *current shadow node*. `CompositorPassScene::execute` resets the current shadow node to none when the pass ends. `ClusterLog` looked the grid up in `frameRenderingQueued`, after the pass, so with shadows on the lookup found nothing. `getGridBuffer` then dereferenced a null entry (exit 139 in W12).

## Repair

- `main.mm` builds one shadow plan: 0 splits for `--light-check`, and the requested splits (default 3) for `--light-shadow-check`. The compositor and `checkLighting` both take `shadows.splits`. Every log line and file name is labelled from it: `splits=N`, `times.csv` or `shadow-times.csv`, `clusters.csv` or `shadow-clusters.csv`.
- `ClusterLog` is also a workspace listener. In `passSceneAfterFrustumCulling` for the player camera's pass, the grid has just been filled by `collectLights` and the pass's shadow node is current, so it takes the grid pointer there. It reads the grid back once the frame is queued. If no grid was taken, or the grid's byte size is smaller than 3,072 clusters of R16 headers, it throws a clear error instead of crashing. Metal tex buffers count elements in bytes, so the guard compares sizes in bytes. The cluster log now runs in both modes.

## Evidence (2026-11-21, Apple M3, 2400 × 1600, AC power)

| Command | Splits reported | Doorway | Cluster files (rows, peak) |
| --- | ---: | --- | --- |
| `build/fpsgame-ogre --light-check build/w12d/off` | 0 | passed: room lamp +65.6 indoor, street lamp +82 outdoor, opposite patches at baseline | `clusters.csv` 3,072 rows, peak 13 (127 occupied); `clusters-overlap.csv` 3,072 rows, peak 32 (748 occupied) |
| `build/fpsgame-ogre --light-shadow-check build/w12d/shadow` | 3 | (run only by the shadows-off command) | `shadow-clusters.csv` 3,072 rows, peak 13 (127 occupied) |

Both exited 0, and each timing file holds 360 samples. GPU ms, p50 / p95, from the final run on this branch (with W12a/b):

| Splits | Fog | Lights off | Lights on |
| ---: | --- | ---: | ---: |
| 0 | off | 5.33 / 11.11 | 5.90 / 9.59 |
| 0 | on | 8.40 / 8.58 | 9.16 / 9.34 |
| 3 | off | 6.05 / 7.21 | 5.81 / 6.68 |
| 3 | on | 5.92 / 11.43 | 5.99 / 12.18 |

There were three runs of each command today. Single conditions moved by up to 2–3 ms p50 between runs, so these numbers are noisy and do not rank shadows against no shadows. They replace W08's table only in labelling what was rendered. W08's "Off" rows actually had three cascades. The doorway deltas (+65.6 and +82) are about 2 levels above W08's (63–64 and 80–81). Two changes since W08 can account for that: shadows are now really off in this run, and W13c removed ambient specular.

## Re-review

The game reviewer checked the repair against OGRE-Next's pass order. The shadow node is set (OgreCompositorPassScene.cpp:232/259), `collectLights` runs inside `_cullPhase01` (SceneManager.cpp:1317), `passSceneAfterFrustumCulling` fires next, and the shadow node is reset after that (line 332). Verdict: accept with one fix, the byte-size guard above, which has been applied and rerun. The reviewer also noted that `--light-shadow-check --shadow-splits 0` runs and is labelled as a shadows-off check. That is accepted as honest labelling.
