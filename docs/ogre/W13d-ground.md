# W13d — Layout 0's ground band is legacy's own variation

## Decision

No change to the renderer. The lighter band is legacy's broad light/dark variation term. OGRE reproduces it faithfully, and it is visible on OGRE because legacy clips most of this ground to white in daylight. The exposure difference belongs to F04.

## Findings

- **What makes it:** the band is the per-pixel variation `0.88 + 0.24 * noise(...)` with a 476-unit lattice. Value noise cells are axis-aligned, so a bright cell reads as a soft rectangle. It is not per-vertex, so the size of the ground triangles does not matter. The OGRE formula (W04c) matches legacy's term for term.
- **Gravel:** it applies to grass only (`detail_map0`), and the layout 0 ground is not grass, so it plays no part here.
- **Experiments** (OGRE, layout 0, seed 1, A07 day view, `--fixed-step`; blurred luminance on a 240 × 160 grid, columns 96–156):
  - As built, the band rows read 192–199 and the near rows 185–189.
  - With the variation term set to 1, the band and near rows both read 187–193: the band is gone.
  - With the de-tiling sample off, there was no change.
  - With `precise::sin` in the hash, the output was pixel-identical. Metal fast-math is not the cause.
- **Legacy shows it too.** At day, 80% of legacy's near-ground pixels are clipped at 255, which hides the band. At dusk (`--time 1`), legacy's band rows read 250 and its near rows 182–186. OGRE's read 187–192 and 143–155. The pattern is the same, in the same place.

## Evidence

From left: legacy at dusk, OGRE at dusk, OGRE by day, and OGRE by day with the variation term off (the experiment only).

![Layout 0 ground: legacy dusk, OGRE dusk, OGRE day, OGRE day without variation](W13d-ground.jpg)
