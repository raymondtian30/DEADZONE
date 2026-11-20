# W03c — Orientation edge cases and a moving door

These are the game-reviewer findings left over from W01–W03.

## Undecided windings

`ogrespace::orientTriangle` ([OgreSpace.h](../../src/platform/ogre/OgreSpace.h)) orders each triangle so that it faces the side its three vertex normals point to. When the summed normal is zero, or lies within 0.06° of the face's plane (|cos| ≤ 0.001), the normals cannot decide. Such a triangle keeps its source order and is counted as `undecided` in `OrientStats` and `worldgroups::Stats`. Before W03c, these triangles were silently "not flipped". `--world-check` now reports the count per layout:

| Layout | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Undecided | 3 | 3 | 1 | 1 | 2 | 2 | 2 | 2 | 2 |

Culling is off (W01), so they draw either way. Any block that turns culling on must inspect them first. The OGRE-PLAN W07 entry now says so.

## Thresholds

The degenerate test is relative: the doubled area squared must exceed 1e-12 × (largest edge component)⁴. New headless tests (`ogre_space_keeps_thin_and_tiny_triangles_and_counts_undecided_windings`) check five cases:

- a 900 × 0.05 sliver at x ≈ 9000 is kept;
- a 0.002-unit triangle near the origin is kept;
- a collinear triangle at x ≈ 9000 is dropped;
- normals that cancel out are kept in source order and counted as undecided;
- normals in the face's plane are kept in source order and counted as undecided.

W03b showed that on all nine layouts only triangles of exactly zero area are dropped.

## A door that moves

`ogre_world_dynamic_mesh_follows_a_door_as_it_opens` takes the first closed door on layout 0, syncs the dynamic mesh, sets the door to fully open and syncs again. The triangle count stays the same: it is the same leaf, moved. The position checksum changes. The W03 test only compared two identical frames.

## Notes carried into the plan

- W04: `world/foliage` carries leaf-card u in `glow` and v in alpha. Do not read `glow` as emission for that group.
- W05: leaf cards are one quad with one normal. They stay double-sided and lit on the face toward the eye, as legacy does.
- W07: glass, leaf cards and one-sided faces rely on culling being off. Compare captures before turning culling on.

## Checks

`make test MESH_REFERENCE_REQUIRED=1` passed: 432 tests and 4,287,129 checks with 0 failures, UI 13/0 and sound 3/0, and the mesh manifest is unchanged. `make ogre-ui-test` passed 2/0. `--world-check`, `--rebuild-check` and `--axis-fixture` pass.
