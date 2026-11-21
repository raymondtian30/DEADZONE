# W04 — World materials as PBS datablocks

## What changed

- **One material table.** `kScale`, `kMatName`, `kPhotoScale`, `kPhotoPainted` and `kDetile` moved from `World3D.cpp` into [gfx/WorldMaterialTable.h](../../src/gfx/WorldMaterialTable.h). The legacy renderer and the Metal build read the same values. The legacy build and the mesh manifest are unchanged.
- **Vertices** ([WorldGroups.h](../../src/platform/ogre/WorldGroups.h) `gpuVert`, 68 bytes):
  - *UVs:* the UVs the legacy fragment shader projects (position along the normal's largest axis ÷ the photo's size), computed per vertex. Scanned models keep their own UVs, and leaf cards carry theirs in glow and alpha.
  - *Tangent:* the legacy T, with `w` chosen per vertex so OGRE's `cross(N, T) × w` is the legacy B under the W01 reflection.
  - *Colour:* white for unpainted photos and scanned models. Legacy shows those textures untinted.
  - *Groups:* glowing parts get their own `+glow` group.
- **Vertex colour and glow in PBS.** OGRE-Next 3.0's PBS ignores vertex colours; only Unlit reads `hlms_colour`. Three pieces in [assets/ogre/hlms](../../assets/ogre/hlms) fix that:
  - the vertex shader passes the colour and glow through, with glow zeroed for leaf cards, whose glow is a UV;
  - `custom_ps_posSampleNormal` multiplies the diffuse colour by the linearised vertex colour;
  - `custom_ps_preLights` adds `diffuse × glow × 1.7`, legacy's emission term.
- **Datablocks** (`OgreWorld::ensureDatablock`): metallic workflow with metalness 0.
  - *Photo families:* `<name>_color.png` (or a painted family's grey version), `_normal.png` and `_rough.png`, wrapped with 8× anisotropy, roughness 1 × map.
  - *Painted families:* the grey versions use legacy's processing (`MaterialImages.h`) and are written once to `build/ogre-textures/`.
  - *Scanned models:* their texture, clamped, roughness 0.7, and alpha test 0.45 for cutouts.
  - *Glass:* transparent 0.35, roughness 0.05.
  - *Families with no photo:* vertex colour and a fixed roughness.
- **Texture loading.** Textures load through OGRE's resource system, as S11 did. Manual `Image2` uploads came out as a single uniform colour on world materials (the photo's mean), even though the same texture was correct on models. The S11 path works, so the manual path was dropped. Screenshot captures now call `waitForStreamingCompletion()` before the final readback, so the frame never shows textures that are still streaming.
- **Light.** A fixed test light stands in until W07: the legacy View defaults, with the sun towards (0.4, 0.3, 0.85), power 2.6, and a hemisphere ambient.
- **Material board.** `build/fpsgame-ogre --material-board out.png` ([MaterialBoard.h](../../src/platform/ogre/MaterialBoard.h)) draws one labelled box per family, plus a glowing box, a scanned barrel and a scanned chain-link cutout.

## Original W04a evidence per family (2026-11-20, Apple M3)

The material board below was inspected; it is per-family evidence and is not compared with legacy. Layouts 0–3 were compared with legacy at seed 1 with `--fixed-step`, outdoors and from the first staircase.

![Material board](W04-board.jpg)

| Family | Albedo | Normal and roughness | Tint, alpha, glow | Status |
| --- | --- | --- | --- | --- |
| brick, planks, grass, asphalt, diamond, tiles, gravel, pavers, rubber, bark, rocksoil | photo, own colour | maps bound; relief visible on brick mortar, tile joints and rocksoil stones | untinted, as legacy | done |
| concrete, corrugated, fabric, carpet, ceiling, plaster | grey photo detail | maps bound | the game's colour tints it, as legacy | done |
| scanned models | model texture (barrel, truck, trees, rocks, crates) | none (legacy: flat normal, gloss 0.3) | untinted | done |
| scanned cutouts | model texture | none | alpha test 0.45; chain-link fences show their mesh | done (W05 tunes the threshold with distance) |
| glow (`+glow`) | vertex colour | none | emission = diffuse × glow × 1.7; light panels and lamp heads lit | done |
| glass | vertex colour | roughness 0.05 | transparent 0.35 | partial: legacy's Fresnel alpha and the glass pass are F03 |
| plastic, studs, leaves, water | vertex colour only | fixed roughness | tinted | not done: legacy draws procedural textures (`World3D.cpp` `buildMaterials`), not ported (W04b) |
| foliage (leaf cards) | vertex colour only | fixed roughness | glow zeroed (its UV) | W05 |

Comparisons with legacy (left: legacy, right: OGRE):

![Layout 0](W04-compare.jpg)

![Layouts 2 and 3 from the first staircase](W04-indoor.jpg)

Ground, sandbags, steps, rocks, trucks, crates, the scanned trees' trunks and crowns, chain-link fences, ceiling tiles, painted plaster, brick, concrete treads, window frames and glowing light panels all match legacy's materials. Still different, and planned elsewhere:

- legacy's extra shader terms: the second, larger sample that hides the repeat (`kDetile`), the broad light/dark variation, and gravel mixed into grass (W04c);
- lighting: the fixed test light is brighter indoors and flatter outdoors (W07–W09);
- sky and fog (F);
- the weapon and soldiers (C);
- leaf cards (W05).

## Checks

- **Headless tests:**
  - `ogre_world_vertices_project_uvs_and_tangents_like_the_legacy_shader`: all six face directions, plus painted, model and leaf-card colour and UVs, and glow keys;
  - `ogre_painted_photo_albedo_is_grey_detail_around_0_82_like_the_legacy_loader`;
  - `ogre_material_board_shows_every_family_in_view_with_its_own_datablock`.
- `--axis-fixture` passes with a maximum error of 0.23 px. Its boxes now glow, and its pixel match goes by dominant channel, so lighting does not affect it.
- `--world-check` passes.
- `--walk-check` passes. Per re-send, the OGRE side takes 5.4 ms (layout 0) and 8.2 ms (layout 5), up from 4.5 and 7.1 because vertices grew from 52 to 68 bytes. One upload took 126 ms: the first time a texture-heavy group loaded.
- `--rebuild-check` now warms up over layouts 0–8, then compares layout 0 before and after ten more rebuilds. Before W04, level 1 against level 10 counted texture-cache fill as growth (+13.7%). Results: GPU pools 61,371 → 61,371 KB, textures 98 → 98, Items and Meshes 57 → 57, footprint −4.2%.
- `make test MESH_REFERENCE_REQUIRED=1` passed: 435 tests and 4,287,410 checks with 0 failures, UI 13/0 and sound 3/0, and the mesh manifest is unchanged. `make ogre-ui-test` passed 2/0.

## W04b

The legacy and Metal renderers share the procedural albedo and normal/gloss generator. Metal extracts roughness as one minus gloss. Compared every output byte for plastic, studs, leaves and water against the pre-extraction implementation at 512 × 512. Both native builds passed. The Metal material board showed the stud relief and leaf texture (build/w04b-board.png).

## W04c

Metal PBS now samples eligible materials at two scales, varies brightness in world space, and blends gravel into upward-facing grass below z = 1. Scanned models bypass the surface terms. Captured the material board and layout 0 in Metal. On the board, independently disabling each term changed the readback. Disabling only gravel changed 239,422 pixels, all on the ground swatch, leaving the raised grass box unchanged.

## W05

Decoded leaf-card UVs during upload, cleared the packed emission and opacity, and applied the shared foliage albedo and alpha mask. The Metal camera pass uses the legacy distance-dependent cutoff and orients the normal toward the eye. The shadow caster uses the fixed 0.45 cutoff. Inspected opposite-facing cards and the holes in both cast shadows with `--foliage-fixture`. The fixture uses a directional shadow map. Gameplay shadow setup and cascade tuning belong to W09. GPU world-upload checks passed for all nine layouts.

![The same leaf card facing in opposite directions, with both cutout shadows on a flat receiver](W05-leaf-shadows.jpg)

![Updated material board with a foliage card and ground-level grass and gravel](W05-material-board.jpg)
