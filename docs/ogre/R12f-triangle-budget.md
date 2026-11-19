# R12f triangle budget on the drawn world mesh

Triangle counts from `build/mesh_reference --triangles 5` (seeds 1–5, layouts 0–8). Cases as in the mesh manifest:

- `ground`: the level alone, at spawn.
- `ground-adjacent`: what the game draws on the ground standing on the first flight up. That is the level, the floor up the well (`belowMesh`) and the live upper floors near it (`uppers_`).
- `upper` / `basement`: up or down the first flight that reaches such a floor, with the floor beyond it.

A dash means the layout and seed have no such floor. Bold maxima are at or above 400,000 triangles.

| Layout | Case | Seed 1 | Seed 2 | Seed 3 | Seed 4 | Seed 5 | Max |
|---|---|---:|---:|---:|---:|---:|---:|
| 0 | ground | 286,769 | 284,332 | 275,255 | 299,848 | 338,557 | 338,557 |
| 0 | ground-adjacent | 298,565 | 316,529 | 279,327 | 298,647 | 344,208 | 344,208 |
| 0 | upper | 301,970 | 309,027 | 271,963 | 299,252 | 333,198 | 333,198 |
| 0 | basement | 297,804 | 308,926 | 273,862 | 309,422 | 348,915 | 348,915 |
| 1 | ground | 234,790 | 295,212 | 300,282 | 275,735 | 241,335 | 300,282 |
| 1 | ground-adjacent | 246,728 | 320,208 | 320,240 | 298,620 | 247,121 | 320,240 |
| 1 | upper | 242,921 | 319,865 | 317,655 | 297,525 | 242,105 | 319,865 |
| 1 | basement | 242,545 | 329,526 | 301,775 | 297,238 | 249,513 | 329,526 |
| 2 | ground | 250,586 | 250,022 | 266,596 | 245,060 | 278,529 | 278,529 |
| 2 | ground-adjacent | 272,254 | 276,895 | 271,262 | 276,403 | 288,965 | 288,965 |
| 2 | upper | 261,295 | 263,018 | 265,411 | 262,595 | 272,014 | 272,014 |
| 2 | basement | 261,734 | 276,801 | 268,758 | 256,731 | 287,355 | 287,355 |
| 3 | ground | 276,796 | 396,636 | 257,566 | 325,290 | 247,518 | 396,636 |
| 3 | ground-adjacent | 285,450 | 405,245 | 268,174 | 343,328 | 265,923 | **405,245** |
| 3 | upper | 274,911 | 395,875 | 272,327 | 336,600 | 264,458 | 395,875 |
| 3 | basement | 285,799 | — | 266,914 | — | 262,136 | 285,799 |
| 4 | ground | 351,854 | 335,164 | 283,646 | 318,410 | 309,626 | 351,854 |
| 4 | ground-adjacent | 370,411 | 298,846 | 306,191 | 349,651 | 326,489 | 370,411 |
| 4 | upper | 368,655 | 301,503 | 299,485 | 349,046 | 323,554 | 368,655 |
| 4 | basement | 353,954 | 289,896 | 292,656 | 329,245 | 329,550 | 353,954 |
| 5 | ground | 433,970 | 425,810 | 397,982 | 440,046 | 461,551 | **461,551** |
| 5 | ground-adjacent | 456,750 | 436,062 | 431,058 | 456,125 | 481,743 | **481,743** |
| 5 | upper | 454,616 | 437,572 | 423,759 | 452,831 | 472,210 | **472,210** |
| 5 | basement | 446,118 | 436,385 | 417,536 | 446,787 | 473,065 | **473,065** |
| 6 | ground | 316,330 | 304,487 | 262,696 | 301,869 | 337,289 | 337,289 |
| 6 | ground-adjacent | 334,549 | 319,339 | 278,496 | 328,415 | 360,085 | 360,085 |
| 6 | upper | 331,387 | 312,811 | 273,456 | 324,115 | 356,938 | 356,938 |
| 6 | basement | 337,918 | 317,507 | 269,832 | — | 348,821 | 348,821 |
| 7 | ground | 407,885 | 319,121 | 365,556 | 371,467 | 358,611 | **407,885** |
| 7 | ground-adjacent | 437,732 | 348,053 | 399,937 | 400,647 | 396,363 | **437,732** |
| 7 | upper | 428,938 | 336,913 | 388,729 | 390,903 | 385,297 | **428,938** |
| 7 | basement | 430,522 | 328,489 | 396,699 | 397,881 | 365,536 | **430,522** |
| 8 | ground | 235,859 | 240,123 | 281,255 | 263,084 | 269,777 | 281,255 |
| 8 | ground-adjacent | 258,732 | 245,846 | 286,939 | 278,818 | 280,234 | 286,939 |
| 8 | upper | 252,218 | 240,590 | 278,870 | 272,264 | 278,803 | 278,870 |
| 8 | basement | 250,039 | 248,559 | 297,915 | 281,884 | 293,886 | 297,915 |

## Findings

- 25 of the 177 cases are at or above 400,000 triangles. All of them are on layout 5 (ESTATE, every case and every seed) or layout 7 (BORDER), apart from one case: layout 3, seed 2, `ground-adjacent` at 405,245.
- The largest drawn mesh is 481,743 triangles (ESTATE, seed 5, `ground-adjacent`). Merging the adjacent floors adds up to about 30,000 triangles to the level alone (BORDER seed 1: 407,885 to 437,732).
- `gpu_world_mesh_stays_within_triangle_budget` holds the level-only mesh under 400,000 on seed 3, which ESTATE meets at 397,982. It stays as a regression guard. It does not bound the frame.

## Not counted

These counts cover only the static world mesh. The dynamic mesh (`buildDynamicMesh`: door leaves, glass, debris), the skinned soldiers, the held weapon and the effects are drawn on top of it and are not included. They count against the A10 frame-time budgets, not this triangle cap, and W/E/C blocks record them separately.

## OGRE requirement

The production world frame (W blocks) must draw the full static world mesh, adjacent floors included, at up to **500,000 triangles** (481,743 measured, plus about 4 % headroom) within the A10 frame budgets on the reference Mac. `make test` enforces the cap: it runs `build/mesh_reference --triangles 5 --max 500000` and fails if any case reaches 500,000 triangles (added in R12g). W blocks that change the mesh re-run `build/mesh_reference --triangles 5` and update this table. Reducing the triangle count (LOD on scanned models, culling the floors you cannot see) is optional optimisation work. It is not needed before the OGRE frame.
