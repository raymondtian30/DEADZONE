# W03b — An independent world upload check

The game-reviewer subagent found that `--world-check` (W02) mostly compared `worldgroups::split` with itself. Its "triangles + degenerate = source" rule held by construction, and nothing read back the data OGRE actually stored.

## What changed

- `worldgroups::reference(mesh)` ([WorldGroups.h](../../src/platform/ogre/WorldGroups.h)) is a separate, serial pass over the source triangles. It shares only `key()` with `split()`. For each group key it records the number of non-zero-area triangles and a weighted sum `x + 3y + 7z` of their corner positions in game space. It also counts triangles whose game-space cross product is exactly zero.
- `worldgroups::checksum(verts, idx)` computes the same sum from OGRE-space data, mapped back to game space. An out-of-range index makes it never match.
- `OgreWorld::readBackChecksums()` reads every static group's vertex and index buffers back from the GPU (`BufferPacked::readRequest` and `AsyncTicket::map`) and sums them.
- `build/fpsgame-ogre --world-check` now also requires, per layout:
  - every group's GPU triangle count equals the reference count;
  - every group's GPU checksum is within 1e-9 (relative) of the reference;
  - the set of groups is the same;
  - the dropped triangles are exactly the zero-area ones.

## Evidence (2026-11-20, Apple M3)

- `--world-check`: all nine layouts pass. The worst checksum error on any layout was 1.0e-15 relative, which is float summing order. Layouts 4 and 6 each drop 2 triangles, and both are of exactly zero area. The others drop none.
- Headless test `ogre_world_groups_match_an_independent_count_and_position_checksum_per_key` (layouts 0, 4, 5) runs the same comparison on `split`'s CPU output.
- Mutation checks:
  - mapping OGRE space back to game space with the wrong axes gives 137 failures;
  - raising the degenerate threshold in `orientTriangle` from 1e-12 to 1e-6 gives 23 failures (slivers dropped);
  - with the code restored, there are 0 failures.
- `make test MESH_REFERENCE_REQUIRED=1` passed: 430 tests with 0 failures, UI 13/0 and sound 3/0, and the mesh manifest is unchanged. `make ogre-ui-test` passed 2/0.
