# W12c — Path predicates match the generated paint

## Cause

`Game::syncFloorGrids` writes dirt-track cells as RGBA (110, 95, 72, 85). It has done so since v11.70.0 (`3bc65d8`), which softened the track. Both renderers' path tests still checked the earlier (122, 98, 70, 150): legacy's `isPath` in `World3D.cpp` and the Metal piece's `dzIsPath`. So no generated path ever took the soft-edge branch, in either renderer.

## Repair

- `src/gfx/FloorPaint.h` holds `w3d::kPathPaint`, the one definition of the colour. `GameWorld3D.cpp` writes path cells from it.
- Both predicates now test (110, 95, 72, 85).
- The CPU raycaster's ground shading (`GameFx.cpp`, `kPaintPath`) blends toward (122, 98, 70) on purpose. It is a tint, and no predicate compares it with anything. Leave it out of `kPathPaint`. The shaders still write the numbers out, so the new test checks them against the table.

## Evidence

- New test `path_paint_matches_both_renderers_path_predicates` covers layout 0, seed 9 (more than 60 path cells). Every path cell's texel equals `kPathPaint`, and the predicates in both shader sources name the same four values. It failed against the old predicates (8 failures) and passes now. The full `make test` suite passes: 444 tests, 0 failures.
- Captures were taken at a generated path boundary (layout 0, seed 9, `--pos 2600 2632 --yaw 3.14159 --pitch -0.9`, `--fixed-step`), once with the old predicates and once with the new ones. In both renderers the difference lies only in a band inside the path's boundary cells, where the edge now fades. Path centres and the ground beside the path are unchanged.

![Legacy, its old-vs-new difference, OGRE, its old-vs-new difference](W12c-path-edges.jpg)

## Re-review

The game reviewer traced the paint from `kPathPaint` through `syncFloorGrids` to both predicates and checked the test's parsing and failure modes. Verdict: accept, with no defects. The `GameFx.cpp` note above comes from that review.
