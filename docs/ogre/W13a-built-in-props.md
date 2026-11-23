# W13a — Keep generated props in the static mesh

Keep the existing material batches for built-in props. The family with the most geometry, sandbags, had no exact mesh reuse in the sampled layouts. Lamps had the most reuse, but each repeated lamp saved only about 65 triangles of mesh storage. Moving those lamps into scene nodes and material-specific Items would add scene management for geometry already drawn in shared batches. Reconsider lamps if profiling identifies static rebuilds or mesh storage as a bottleneck.

## Seed-1 ground-floor census

A headless probe constructed each layout (0–8, enemies and reinforcements disabled) at its spawn position. For each wall of the listed materials it called `Game::appendWorldWall` with an empty mesh and an active `worldmodel::Recorder`. The five families emitted only built-in triangles at these viewpoints. For each nonempty mesh the probe subtracted the wall rectangle's x/y origin from every vertex, then compared the vertex records and indices byte for byte within the same family and layout. The last column counts triangles in placements after the first copy of each exact mesh.

| Family | Placements | Distinct meshes, summed across layouts | Baked triangles | Duplicate triangles |
| --- | ---: | ---: | ---: | ---: |
| Desk | 110 | 100 | 22,852 | 2,000 |
| Sandbag | 51 | 51 | 141,270 | 0 |
| Lamp | 158 | 35 | 10,404 | 8,046 |
| Barrier | 237 | 169 | 10,902 | 3,128 |
| Rack | 96 | 96 | 34,014 | 0 |

Exact translation reuse accounts for 13,174 of 219,442 triangles (6.0%) in the sample. This measures potential geometry storage savings. Frame time and draw calls with an alternative implementation were not measured. Different seeds, viewpoints, rotations, or a tolerance for floating-point differences could yield different reuse.

In `GameWorld3D.cpp`, sandbag course counts and clipped bag lengths change with dimensions, and individual bag tints vary with position and wall index. Desk legs and handles use fixed widths, racks vary their cartons, and lamp heads carry state-dependent glow. Scaling one exemplar would change these details. Barriers have a regular sloped profile and offer a plausible scaled prototype, but each generated barrier costs only 46 triangles here. Nearby scanned versions of qualifying props already enter the W10 model path.

The existing W10 instancing parity test passed on layouts 0 and 5 (1,096 checks).
