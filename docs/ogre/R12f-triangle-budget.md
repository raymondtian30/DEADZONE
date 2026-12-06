# R12f triangle budget on the drawn world mesh

Triangle counts from `build/mesh_reference --triangles 5` (re-measured for v12.8.0, office furnishing, #195) (seeds 1–5, layouts 0–8). Cases as in the mesh manifest:

- `ground`: the level alone, at spawn.
- `ground-adjacent`: what the game draws on the ground standing on the first flight up. That is the level, the floor up the well (`belowMesh`) and the live upper floors near it (`uppers_`).
- `upper` / `basement`: up or down the first flight that reaches such a floor, with the floor beyond it.

A dash means the layout and seed have no such floor. Bold maxima are at or above 400,000 triangles.

| Layout | Case | Seed 1 | Seed 2 | Seed 3 | Seed 4 | Seed 5 | Max |
|---|---|---:|---:|---:|---:|---:|---:|
| 0 | ground | 315,365 | 267,009 | 268,785 | 253,610 | 261,160 | 315,365 |
| 0 | ground-adjacent | 328,523 | 288,120 | 272,484 | 264,864 | 278,639 | 328,523 |
| 0 | upper | 322,096 | 278,674 | 271,698 | 258,576 | 274,907 | 322,096 |
| 0 | basement | 330,629 | 302,846 | 291,431 | 267,978 | 285,493 | 330,629 |
| 1 | ground | 258,649 | 238,038 | 324,759 | 286,315 | 273,206 | 324,759 |
| 1 | ground-adjacent | 266,514 | 275,314 | 354,548 | 302,051 | 305,207 | 354,548 |
| 1 | upper | 266,136 | 268,330 | 352,419 | 309,208 | 297,268 | 352,419 |
| 1 | basement | 259,584 | 263,112 | 343,447 | — | 297,426 | 343,447 |
| 2 | ground | 245,459 | 251,587 | 289,182 | 235,720 | 213,852 | 289,182 |
| 2 | ground-adjacent | 258,075 | 277,836 | 300,422 | 259,745 | 238,060 | 300,422 |
| 2 | upper | 253,827 | 267,782 | 291,839 | 251,760 | 226,268 | 291,839 |
| 2 | basement | 267,418 | 267,739 | 300,742 | 256,059 | 221,201 | 300,742 |
| 3 | ground | 270,188 | 278,944 | 283,788 | 270,055 | 298,112 | 298,112 |
| 3 | ground-adjacent | 275,119 | 289,631 | 287,720 | 286,412 | 320,906 | 320,906 |
| 3 | upper | 270,788 | 286,280 | 285,225 | 281,570 | 307,822 | 307,822 |
| 3 | basement | 282,966 | — | — | — | 322,285 | 322,285 |
| 4 | ground | 302,597 | 310,320 | 294,517 | 352,510 | 300,454 | 352,510 |
| 4 | ground-adjacent | 317,505 | 317,450 | 315,183 | 382,867 | 329,247 | 382,867 |
| 4 | upper | 310,718 | 315,045 | 311,903 | 377,333 | 317,076 | 377,333 |
| 4 | basement | 309,411 | 312,436 | 307,248 | 371,045 | 312,103 | 371,045 |
| 5 | ground | 420,261 | 428,268 | 379,366 | 460,946 | 465,542 | **465,542** |
| 5 | ground-adjacent | 440,162 | 462,150 | 389,119 | 477,875 | 495,809 | **495,809** |
| 5 | upper | 434,177 | 453,768 | 390,229 | 475,723 | 487,745 | **487,745** |
| 5 | basement | 433,811 | 447,576 | 376,382 | 461,815 | 493,818 | **493,818** |
| 6 | ground | 300,268 | 289,232 | 272,485 | 333,720 | 358,253 | 358,253 |
| 6 | ground-adjacent | 329,932 | 299,969 | 288,644 | 357,323 | 378,635 | 378,635 |
| 6 | upper | 325,219 | 299,016 | 284,824 | 356,064 | 378,065 | 378,065 |
| 6 | basement | 326,156 | 301,683 | 291,177 | 354,564 | 374,026 | 374,026 |
| 7 | ground | 376,295 | 346,224 | 326,591 | 395,670 | 384,020 | 395,670 |
| 7 | ground-adjacent | 413,791 | 365,160 | 359,088 | 415,009 | 409,557 | **415,009** |
| 7 | upper | 405,068 | 352,776 | 352,894 | 408,429 | 400,695 | **408,429** |
| 7 | basement | 400,377 | 351,731 | — | 399,094 | 393,133 | **400,377** |
| 8 | ground | 224,938 | 253,449 | 252,264 | 250,194 | 260,487 | 260,487 |
| 8 | ground-adjacent | 251,957 | 257,346 | 261,092 | 284,821 | 290,828 | 290,828 |
| 8 | upper | 246,162 | 255,336 | 255,827 | 274,825 | 284,743 | 284,743 |
| 8 | basement | 239,895 | 260,573 | 256,185 | 263,239 | 275,522 | 275,522 |

## Findings

- 23 of the 177 cases are at or above 400,000 triangles, all on layout 5 (ESTATE) or layout 7 (BORDER).
- The largest drawn mesh is 495,809 triangles (ESTATE, seed 5, `ground-adjacent`). Merging the adjacent floors adds up to about 37,000 triangles to the level alone (BORDER seed 1: 376,295 to 413,791).
- v12.75.1 (post-merge of the 2026-12-06 batch): plastered room-side wall skins (#183), door casings (#185) and carpet floors (#182) together reach 500,925 (layout 5 seed 5, ground-adjacent). The cap rises to the 520,000 the owner approved earlier (see v12.8.0 below).
- v12.8.0 (#195, furnished offices) keeps the 500,000 cap, now with under 1 % headroom. The office dressing itself (chairs, bins, plants and the rest) adds about 3,000 triangles in the worst case. Most of the rise from 481,743 is the estate's outdoor hedges and rocks (about 290,000 of its mesh), which moved when the generator's shared random stream changed. Any generator change can move these counts by tens of thousands.
- `gpu_world_mesh_stays_within_triangle_budget` holds the level-only mesh under 400,000 on seed 3, which ESTATE meets at 379,366 with v12.8.0 (it swings with the map: 386,000 to 461,000 over seeds 1 to 6 on v12.7.4). It stays as a regression guard. It does not bound the frame.

## Not counted

These counts cover only the static world mesh. The dynamic mesh (`buildDynamicMesh`: door leaves, glass, debris), the skinned soldiers, the held weapon and the effects are drawn on top of it and are not included. They count against the A10 frame-time budgets, not this triangle cap, and W/E/C blocks record them separately.

## OGRE requirement

The production world frame (W blocks) must draw the full static world mesh, adjacent floors included, at up to **500,000 triangles** (481,743 measured when set; 495,809 with v12.8.0) within the A10 frame budgets on the reference Mac. `make test` enforces the cap: it runs `build/mesh_reference --triangles 5 --max 500000` and fails if any case reaches 500,000 triangles (added in R12g). W blocks that change the mesh re-run `build/mesh_reference --triangles 5` and update this table. Reducing the triangle count (LOD on scanned models, culling the floors you cannot see) is optional optimisation work. It is not needed before the OGRE frame.
