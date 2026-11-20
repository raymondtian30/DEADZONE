# W02 — World geometry as OGRE v2 meshes

## What changed

- **Seam:** `w3d::WorldRenderer` now derives from a smaller `w3d::WorldMeshSink` (`setStatic`, `setDynamic`). The Metal build's `platform::OgreWorld` implements only the sink, and the legacy GPU renderer still implements both. `Game::syncStaticMesh(sink)` holds the rebuild logic that used to sit inside `renderWorldGpu`: below-floor and upper-floor refresh, the `worldSignature()` check and `buildWorldMesh`. The legacy path now calls it unchanged. It lives in `GameWorld3D.cpp`, on the mesh side of the R04 split, so the headless suite links it. `Game::worldView()` exposes `fillWorldView`.
- **Groups:** [WorldGroups.h](../../src/platform/ogre/WorldGroups.h) splits the level into one vertex/index set per future datablock. Each triangle's first vertex decides its group, as in `Renderer::setStatic`. The groups are `world/glass`, `world/foliage`, `world/model-cutout/<texturePaths()[layer]>`, `world/model/<path>` and `world/mat/<Mat>`. Texture layers are named by path and never by slot number (R12d). Each group compacts its vertices with one shared stamped remap, converts them to OGRE space and orients its triangles (W01). A vertex is 52 bytes: position, normal, RGBA8 colour, model UV, and `mat`/`glow`/`modelTex` kept unchanged for W04/W05.
- **Upload:** [OgreWorld.mm](../../src/platform/ogre/OgreWorld.mm) creates one immutable vertex buffer, one 32-bit index buffer and one VAO per group. Each goes into a manual v2 `Mesh` with explicit bounds, and each mesh gets one `Item`. The submesh names its datablock. Without that name, `Item` asks the default Hlms (PBS), which is not registered until W04, and the program crashed. Every group has its own HlmsUnlit vertex-colour datablock under its final name, with culling off. The live loop and screenshot captures call `syncStaticMesh` and set the camera from `worldView` before every frame.

## Evidence (2026-11-20, Apple M3, OGRE-Next v3.0.0 Metal)

`build/fpsgame-ogre --world-check` loads layouts 0–8 at seed 1. For each one it uploads the level and reads every mesh back from OGRE's own objects: vertex and index buffer element counts, the mesh AABB, and the datablock bound to the SubItem. It compares them with the CPU split of the same `MeshData`. All nine layouts passed. The AABB matched within float rounding, because OGRE stores the box as centre and half-size.

| Layout | Meshes | Source triangles | Uploaded | Degenerate | Reoriented | Mixed-material |
| --- | --- | --- | --- | --- | --- | --- |
| 0 | 51 | 286,769 | 286,769 | 0 | 255,869 | 2,240 |
| 1 | 42 | 234,790 | 234,790 | 0 | 217,037 | 640 |
| 2 | 39 | 250,586 | 250,586 | 0 | 229,153 | 0 |
| 3 | 44 | 276,796 | 276,796 | 0 | 243,745 | 1,520 |
| 4 | 44 | 351,854 | 351,852 | 2 | 325,027 | 1,200 |
| 5 | 42 | 433,970 | 433,970 | 0 | 410,090 | 320 |
| 6 | 38 | 316,330 | 316,328 | 2 | 299,727 | 400 |
| 7 | 42 | 407,885 | 407,885 | 0 | 366,838 | 2,080 |
| 8 | 32 | 235,859 | 235,859 | 0 | 211,367 | 0 |

Every layout is under the R12f budget of 500,000 triangles. About 90% of triangles are reoriented. Most builders wind clockwise as seen from the normal in game space, and the W01 reflection reverses that, so this count is expected.

The headless test `ogre_world_groups_keep_every_triangle_vertex_and_bound_of_the_level` runs layouts 0 and 5. It checks that no triangle is lost, that every index stays in its group's range, that the union of group bounds equals the mapped source bounds, that every key is registered and that an unchanged level is not sent again.

Visual check: `build/fpsgame --screenshot build/w02-legacy.png --layout 0 --seed 1 --frames 120` against the same command on `build/fpsgame-ogre`. In the comparison below, legacy is on the left and OGRE on the right. Both were inspected: the bush, sandbags, steps, tree, fences and buildings sit in the same places on screen.

![Legacy and OGRE, layout 0](W02-compare.jpg)

`make test MESH_REFERENCE_REQUIRED=1` passed: 428 tests and 4,286,690 checks with 0 failures, UI 13/0 and sound 3/0, and the mesh manifest is unchanged.

## Not yet expected to match

Materials and textures come in W04, so scanned models and the leaf cards' untextured quads are white. Foliage cutouts come in W05, floor paint in W06, sun and lighting in W07–W09, sky and fog in F, the weapon and soldiers in C, and doors, cars and bullet holes in W03. Glass is drawn opaque until F03.
