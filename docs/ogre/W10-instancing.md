# W10 — Instancing repeated props (family: scanned world models)

## Why this family

Legacy bakes every scanned model placement (crates, barrels, rocks, trees, the field truck, chain-link panels, mountain sides) into the static level mesh. The headless test below counts them:

| Layout | Placements | Model files | File and size shapes | Model triangles in the level |
| --- | --- | --- | --- | --- |
| 0 | 383 | 16 | 306 | 141,353 of 286,769 (49%) |
| 5 | 610 | 12 | 477 | 178,032 of 433,970 (41%) |

Each placement is fitted into its own collision box, so few share an exact size. Instancing per model file, with a scale per placement, shares a mesh across up to 383 placements. It also roughly halves the static mesh that is re-split and compared on every 400-unit cell (W03a).

The other repeated props (built-in boxes, cylinders and quads: walls, desks, sandbags, lamps and so on) are generated per placement with varying sizes and baked materials. They stay in the static mesh until a later W10 instance takes them on.

## What changed

- **Recording.** `worldmodel::Recorder` (thread-local) makes `worldmodel::append` record a `w3d::ModelPlacement` instead of baking triangles: the file with its level of detail already chosen, its box, and whether cut-out parts are left out.
- **The seam.** `w3d::WorldMeshSink` gains `wantsModelInstances()` and `setModels()`, both defaulting to "no". `Game::syncStaticMesh` records placements only for a sink that wants them and sends them alongside a static mesh without them. Legacy, the mesh hashes and the mesh-reference manifest are unchanged.
- **The OGRE world.** `OgreWorld::setModels` builds each model's meshes once, at the model's own size standing on the origin, split by datablock as the level is. Every placement is a scene node positioned at its box's floor centre and scaled by box ÷ model size, with one Item per model mesh.
  - Model meshes that are no longer placed are released.
  - OGRE batches Items that share a mesh and datablock into instanced draws.
  - Bounds come from each Item's transformed mesh box, so each placement is frustum-culled on its own.
- **Normals.** Placements are scaled non-uniformly. The world listener sets PBS's `accurate_non_uniform_scaled_normals` (the adjugate normal matrix), matching legacy's inverse-scale normals.

## Evidence

- **Headless test.** `ogre_instanced_models_put_back_the_same_triangles_the_baked_level_has` (layouts 0 and 5): the instanced static mesh plus every placement baked back gives exactly the baked level's triangles. The triangle counts match per material key, and the position checksums match within 1e-9.
- **Metal checks.** `--world-check` now runs with instancing and prints placements, model meshes and Items, plus OGRE's draw and instance counts per frame. `--rebuild-check` counts static, dynamic and model meshes and Items separately.
- **Suite.** `make test MESH_REFERENCE_REQUIRED=1` passed: 441 tests with 0 failures, UI 14/0 and sound 3/0, and the mesh manifest is unchanged. `make ogre-ui-test` passed 2/0.
- **Metal (2026-11-20, Apple M3, rebased onto W08).**
  - **`--world-check`** passes on all nine layouts with instancing. Layout 0: 383 placements of 16 models in 31 meshes and 485 Items, with 141,353 triangles instanced; its static mesh fell to 145,416 triangles. OGRE's metrics accumulate over the run, so the per-frame draw and instance counts per layout are the differences between successive layouts:

    | Layout | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
    | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
    | Draws | 54 | 38 | 42 | 43 | 35 | 46 | 44 | 38 | 37 |
    | Instances | 422 | 334 | 182 | 345 | 266 | 464 | 272 | 251 | 127 |

  - **`--rebuild-check`** passes: GPU pools 53,909 → 53,909 KB, textures 111 → 111, Items 511 → 511, Meshes 57 → 57.
  - **`--walk-check`**: the OGRE side of a static re-send fell from 5.4 to 3.3 ms (layout 0) and from 8.2 to 4.6 ms (layout 5). The game's build, which now also places the instances, stays at 4.0 and 6.1 ms.
  - **Visual.** Layout 3's field of rocks, barrels, crates and trees against legacy: placement, size, shading of tops and sides, and cast shadows all match.

![Scanned models, legacy left](W10-models.jpg)
