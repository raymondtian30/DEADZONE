# W13b — Car tyres: mixed-material triangles take legacy's provoking corner

## Cause

`MeshData::wheel` closes each tyre with two fans. Every fan triangle starts at a hub centre vertex tagged `kPlastic` (colour 0x8c8c90) and ends on two rim vertices tagged `kRubber`. The triangle's corners carry different materials.

- **Legacy** reads the material through a `flat` varying. OpenGL's default provoking vertex is a triangle's last corner, so the whole cap is rubber. Rubber is an unpainted photo, so its own dark colour shows and the vertex colour is ignored.
- **OGRE** (`worldgroups::split`) keyed each triangle by its *first* corner, so the caps went into the plastic group. Plastic is untextured and takes the vertex colour, and `gpuVert` had already set the rubber rim vertices to white (an unpainted photo's corners are white). The caps drew as a grey-to-white gradient: white tyres.

The same rule affects every triangle with mixed corners: 2,240 on layout 0 and 320 on layout 5 (seed 1).

## Repair

- `worldgroups::provoking()` names a triangle's last corner. `split()` and the independent W03b `reference()` key each triangle by it.
- Within a group, every corner takes the group's material and texture layer before `gpuVert`, as legacy's flat varyings do. Metal's `[[flat]]` would take the first corner, so the values must already agree. A corner shared with a group of another material gets its own copy.

## Evidence

- New test `ogre_world_mixed_material_triangles_follow_the_legacy_provoking_vertex` builds one wheel. It failed before the repair: two groups, the caps in `world/mat/0` with colours 140,140,144 and 255. It passes after the repair: one rubber group, every corner rubber and white, and `reference()` agrees. The full `make test` suite passes.
- Layout 0, seed 1, A07 day view, `--fixed-step`, legacy (left) and OGRE after the repair (right). The tyres are dark on both. In the W11 capture they were white on OGRE.

![Layout 0 car, legacy left, OGRE right](W13b-tyres.jpg)
