# W03 — Level rebuilds, destruction and the dynamic mesh

## What changed

- `Game::syncDynamicMesh(sink)` (in `GameWorld3D.cpp`) rebuilds doors, cars and bullet holes with `buildDynamicMesh` and sends them every frame. Unlike the legacy GPU path, it does not append soldiers' rifles; those belong to C.
- `OgreWorld::setDynamic` groups the dynamic mesh like the level (`WorldGroups.h`). Each group owns a `BT_DYNAMIC_DEFAULT` vertex/index buffer pair, which OGRE multi-buffers, so a map never writes a region the GPU is reading. The pair is rewritten in full each frame and drawn with `setPrimitiveRange`. A group's buffers are recreated only when it outgrows them, at double the needed size with a minimum of 256 vertices and 768 indices. Groups absent from a frame are hidden. Each Item gets the frame's local AABB.
- Static rebuilds already destroyed the previous Items and Meshes (W02). Removing a Mesh destroys its VAO and both buffers through `SubMesh::destroyVaos`, and OGRE frees them after the frames in flight. The live loop and captures now call `syncDynamicMesh` every frame.

## Evidence (2026-11-20, Apple M3, OGRE-Next v3.0.0 Metal)

`build/fpsgame-ogre --rebuild-check` sends 11 levels through one `OgreWorld`: layouts 0–8, layout 0 again (level 10), then layout 0 with every other pane broken (`Game::shatterEveryOtherPane()`). That is 10 rebuilds. Each level runs 60 frames, and every frame advances the game by 1/60 s, syncs the static and dynamic meshes and renders. Cars drive, so in layouts 0 and 3 the dynamic mesh changes on every frame. The check fails in four cases:

- the last 30 frames of any level create a dynamic GPU buffer;
- the scene's Item count (`getMovableObjectIterator(Item)`), the MeshManager count and OgreWorld's own lists disagree after any level;
- level 10 does not have the same Item and Mesh counts as level 1, the same layout;
- VaoManager pool use at level 10, not counting the pooled dynamic buffers, is above level 1's, or the footprint grew more than 5% (A10 M3).

Result: Items 56 → 56 and Meshes 56 → 56. GPU pools were 41,170 → 41,283 KB, of which the pooled dynamic buffers were 2,820 → 2,935 KB. One dynamic group outgrew its buffers in layout 2 and kept the larger ones, so everything else in the pools is the same: 38,350 → 38,348 KB. The footprint was 854 → 873 MB (+2.2%). Process footprint varies by about ±10% between levels and runs, so the exact GPU and count checks are the leak test, and the footprint only guards against gross growth. Across all 11 levels, 6 dynamic buffer pairs were created, all in the first half of a level.

Review fixes (game-reviewer, 2026-11-20): the first version of this check compared OgreWorld's own lists with themselves, sent a mesh that never moved, and only printed GPU use. All three are now real checks. `setDynamic` throws if called twice in one rendered frame, because each map advances OGRE's frame copy of the buffer. A group whose buffers fail to grow no longer leaves a dangling Item.

The headless test `ogre_world_resends_the_level_after_a_pane_breaks_and_sends_doors_every_frame` checks three things on layout 0. Breaking panes makes `syncStaticMesh` send again, with fewer `world/glass` triangles. `syncDynamicMesh` sends door geometry. A second frame with nothing moving sends the same counts. `make test MESH_REFERENCE_REQUIRED=1` passed: 429 tests with 0 failures, UI 13/0 and sound 3/0, and the mesh manifest is unchanged.

Visual check: `--layout 0 --seed 1 --car --frames 60 --fixed-step` on both executables. In the comparison below, legacy is on the left and OGRE on the right. Both were inspected: the moving car, the road edge, the right-hand wall and the vanishing point are in the same places on screen. Without `--fixed-step`, wall-clock steps move the car to a different spot (A11). The chain-link fences are white panels until W05 adds cutouts.

![Legacy and OGRE, layout 0 with a car](W03-compare.jpg)
