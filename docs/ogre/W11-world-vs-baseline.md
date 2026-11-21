# W11 — The generated world against the baseline

## Method

[tools/ogre_w11_compare.sh](../../tools/ogre_w11_compare.sh) captures each layout's A07 day/clear view at seed 1 (`--center --yaw 0.6 --pitch 0 --frames 240`) on the legacy and Metal builds, with `--fixed-step` for both, and scores them with [tools/ogre_edge_alignment.py](../../tools/ogre_edge_alignment.py):

- Each frame is blurred and reduced to 300 × 200, so the photo textures drop out, and the strongest 5% of edges are kept.
- The score is the share of legacy's structural edges that have an OGRE edge within 4 px. Legacy's weapon is masked out.
- **Control:** the same score with the OGRE frame shifted 12 px, so aligned geometry scores clearly above it. A first, full-resolution version scored texture noise (its control often matched or beat the real pair) and was replaced.
- **Categories:** terrain is the lower half of the frame; buildings and vegetation are the upper half.

The comparison is not left to the score alone: all nine pairs were inspected.

![Layouts 0-8, legacy left of each pair](W11-layouts.jpg)

## Results (2026-11-20, Apple M3; margin = matched − control)

| Layout | Terrain: matched / control / margin | Buildings and vegetation: matched / control / margin |
| --- | --- | --- |
| 0 compound | 0.666 / 0.443 / +0.223 | 0.557 / 0.211 / +0.346 |
| 1 warehouse | 0.815 / 0.430 / +0.385 | 0.599 / 0.169 / +0.429 |
| 2 office | 0.637 / 0.526 / +0.110 | 0.640 / 0.311 / +0.329 |
| 3 town | 0.636 / 0.582 / +0.054 | 0.529 / 0.406 / +0.123 |
| 4 harbor | 0.558 / 0.489 / +0.069 | 0.579 / 0.286 / +0.293 |
| 5 estate | 0.808 / 0.595 / +0.213 | 0.656 / 0.176 / +0.480 |
| 6 refinery | 0.380 / 0.383 / −0.003 | 0.222 / 0.121 / +0.101 |
| 7 border | 0.796 / 0.541 / +0.255 | 0.340 / 0.096 / +0.244 |
| 8 complex | 0.997 / 0.827 / +0.170 | 0.989 / 0.885 / +0.104 |

- **Buildings and vegetation** are above the control in every layout, by +0.10 to +0.48. On inspection, walls, roofs, window frames, containers, shelving, trees, hedges and lamps sit in the same places.
- **Terrain** margins are smaller (+0.05 to +0.39). The ground half is mostly ground texture and shadows, and those still differ in lighting (legacy's darker, warmer ground, and the band noted in W13d).
- **Layout 6** looks indoors at a shelving hall. Its ceiling is dark in legacy but lit and stripy in OGRE, so lighting edges dominate both halves. Its geometry lines up on inspection.

## Collision alignment

- **OGRE draws exactly the game's mesh.** The static buffers read back from the GPU match an independent pass over `Game::buildWorldMesh`'s triangles (W03b). The instanced models plus their placements equal the baked level (W10).
- **The mesh matches the collision.** Its alignment with the collision footprints is the builder's, pinned by `world_mesh_material_helpers_cover_the_wall_footprint`, `world_mesh_perimeter_panels_follow_the_wall`, `world_mesh_openings_and_ceiling_light_bounds` and `world_mesh_openings_carry_the_storey_and_gutter` (R12e). All of them pass on this branch.

No OGRE-specific collision drift is possible while those hold.

## Findings, each with its own repair block (moved to W13)

- **W13b** (was W11a) The car tyres (`kRubber`, colour 0x18181a) are white on OGRE and black on legacy, while rubber shows dark on the W04 material board. Something about the dynamic car wheels: trace it.
- **W13c** (was W11b) Layout 6's indoor ceiling is lit and stripy on OGRE and dark on legacy. Check W08's indoor ambient and room lights on ceilings.
- **W13d** (was W11c) A lighter rectangular band crosses layout 0's near ground on OGRE with shadows off too. Check W04c's per-vertex variation and gravel weights on large ground triangles.
- Window glass is lighter than legacy's tinted panes: that is F03 (already planned).
