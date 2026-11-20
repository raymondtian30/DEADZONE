# W01 — Units, axes, winding and projection

The rules are in [OgreSpace.h](../../src/platform/ogre/OgreSpace.h). The headless suite tests them, and the axis/size reference fixture checks them on Metal.

## Rules

| Item | Rule |
| --- | --- |
| Units | One OGRE unit is one map unit. |
| Axes | Game (x, y, z), Z-up, becomes OGRE (x, z, y), Y-up. |
| Handedness | The game's space is mirrored: at yaw 0 the legacy camera looks along +x, and its screen right is game +y. Mapping (x, z, y) is a reflection. It keeps screen right on screen right. The S07 spike rule (x, z, −y) is a rotation, so it mirrored the picture left to right, which is why S15 flipped its captures. Do not use it. |
| Winding | The reflection reverses every triangle's winding. The builders also mix windings: `MeshData::box` gives opposite faces opposite orders, and S10 measured 32,303 disagreeing triangles in layout 0. `orient()` orders each triangle counter-clockwise as seen from the side its three vertex normals point to, which is OGRE's front face. It drops zero-area triangles and counts both kinds of change. |
| Culling | Off (`CULL_NONE`), as in legacy (`glDisable(GL_CULL_FACE)` in `Renderer::submit`). Some builders leave one-sided faces that are seen from behind. Turning culling on needs a capture comparison first. |
| Normals | Mapped with the same (x, z, y). They are not renormalised, because the mapping keeps lengths. |
| Camera | OGRE's local axes are right = map(legacy right), up = map(legacy up) and back = −map(legacy forward), using the same yaw/pitch formulas as `w3d::Renderer::submit`. The basis is a proper rotation (det +1) for every yaw and pitch tested. |
| Projection | The legacy pinhole has focal length `focal` in pixels, and its axis meets the screen at (`cx`, `cy`), measured from the top left. OGRE gets the same frustum as tangent extents with `FET_TAN_HALF_ANGLES`: left −cx/f, right (w−cx)/f, top cy/f, bottom −(h−cy)/f. Near and far are copied. `fovY()` is 2·atan(h/2f) for a centred view of the same height. |

## Evidence (2026-11-20, Apple M3, OGRE-Next v3.0.0 Metal)

- The headless tests `ogre_space_maps_game_z_up_to_ogre_y_up_without_mirroring`, `ogre_space_camera_basis_is_a_proper_rotation_for_any_yaw_and_pitch`, `ogre_space_projects_like_the_legacy_pinhole` (off-centre axis and pitch, three points, 1e-6 px), `ogre_space_orients_each_triangle_by_its_normals_and_drops_degenerates` and `ogre_axis_fixture_checker_accepts_the_legacy_picture_and_rejects_a_mirror` cover the rules. `make test MESH_REFERENCE_REQUIRED=1` passed: 427 tests and 2,124,176 checks with 0 failures, UI 13/0 and sound 3/0, and the mesh manifest is unchanged. `make ogre-ui-test` passed 2/0.
- Fixture: `build/fpsgame-ogre --axis-fixture build/w01-axis.png` renders three 40-unit boxes ([AxisFixture.h](../../src/platform/ogre/AxisFixture.h)). Red is displaced along game +x, green along +y and blue is raised along +z. The view uses yaw 0.6, pitch 0.1, focal 781.935, an axis at (640, 380) and 1200 × 800 logical pixels (a 2400 × 1600 drawable). The check compares each silhouette's bounding box in the captured frame with the legacy projection of the box's corners. All three boxes passed with a maximum error of 0.23 logical px against a tolerance of 2 px. 36 triangles were drawn, 18 were reoriented and none were degenerate. The capture was inspected: red on the left, green on the right, blue above. The run exits non-zero if any box fails.

The world material is a placeholder: HlmsUnlit with vertex colour. The Hlms templates load from `$OGRE_SOURCE/Samples/Media`, which `tools/build_ogre.sh` compiles in as `DEADZONE_OGRE_MEDIA`. Packaging these templates is V12's job.
