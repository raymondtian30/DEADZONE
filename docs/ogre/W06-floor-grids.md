# W06 — Floor paint and zone grids

## What changed

- **Seam.** `setPaint` and `setZones` moved from `w3d::WorldRenderer` into `w3d::WorldMeshSink`, with default no-ops. Legacy's `Game::uploadFloorGrids` (renderer side, `GameWorldGpu.cpp`) became `Game::syncFloorGrids(sink)` on the mesh side (`GameWorld3D.cpp`). It is unchanged otherwise: each grid is this floor's half with the other floor's half stacked below, and a grid is re-sent only when its inputs change. Legacy now calls `syncFloorGrids(*gpu)`.
- **OGRE input.** OGRE-Next's PBS has no slot for the grids. `platform::WorldListener` ([WorldListener.mm](../../src/platform/ogre/WorldListener.mm)) is an `HlmsListener` built on the pattern of OGRE's Terra shadows sample:
  - it binds the paint and zone textures as two extra pass textures (RGBA8 data, nearest filtering, clamped, as legacy's `GL_NEAREST`);
  - it registers them as `dzPaint` and `dzZones` at the end of texture set 0;
  - it adds the world size each half covers, and the storey height, to the pass buffer.
- **Shader.** `assets/ogre/hlms` ports legacy's floor-paint code to Metal:
  - which ground gets paint: this floor's ground at z ≈ 0, and the other floor's ground at ± the storey;
  - colours: paint is mixed over the albedo, scaled by the material texture's own red channel as legacy does, and linearised;
  - path cells get soft edges against non-path neighbours;
  - blood is drawn as ragged pools from the four nearest cells of that floor's half only.

  The vertex shader now also passes the game-space position, normal and raw material (64 and up means the other floor). The zone grid is bound, but its lighting effect (indoor/outdoor ambient, dark cells) belongs to W08.

## Evidence

- **Headless:** `ogre_floor_grids_stack_each_floor_without_bleeding_and_resend_only_on_change`.
  - Layout 0 sends both grids stacked.
  - With no other floor, that half is clear paint and its zones repeat this floor's.
  - Nothing is re-sent when nothing changed.
  - Upstairs on layout 0, the lower half is exactly the grid the ground floor sends as its own: the ground's 22,387 painted cells stay there, while the upper floor paints 2,922 cells in its own half.
- **Suite:** `make test MESH_REFERENCE_REQUIRED=1` passed: 436 tests with 0 failures, UI 13/0 and sound 3/0, and the mesh manifest is unchanged. `make ogre-ui-test` passed 2/0. `make ogre` builds.
- **Metal (2026-11-20, Apple M3, after rebasing onto W04b, W04c and W05).** The merged shader pieces compile and run.
  - The first comparison set below (legacy left, OGRE right; `--fixed-step`, seed 1) was inspected:
    - an open-field view on layout 3 (no paint in frame);
    - upstairs on layout 0 looking down the stairwell (`--floor --pitch -0.9`): the upper floor shows its own sand carpet paint, and the well shows the ground floor's own tiles with nothing of the carpet bleeding in;
    - a layout 0 alley with a downed soldier (`--frame-enemy --kill`): the white road dashes and a ragged blood pool match legacy's shape.
  - Lighting differences are W07 and W08, and the soldier is C.
  - `--axis-fixture`, `--world-check` and `--rebuild-check` pass. Rebuild: GPU pools 61,371 → 61,371 KB, textures 110 → 110, Items and Meshes 57 → 57.
  - Merged suite: 439 tests and 4,579,367 checks with 0 failures, UI 13/0, sound 3/0, and the mesh manifest is unchanged. `ogre-ui-test` passed 2/0.

![Legacy and OGRE: open field, upstairs over the stairwell, blood and road paint](W06-paint.jpg)
