# W12 — Independent material and lighting review

The game reviewer examined the production OGRE world path at `f794712` against legacy and the pinned OGRE PBS implementation. Verdict: **acceptable with fixes**. W12 records the review. The four accepted findings below each need a repair and independent re-review. The owner deferred W13b–d.

| Block | Finding | Repair verification |
| --- | --- | --- |
| W12a · P1 | `OgreWorld::setModels` places and scales model nodes. The custom Metal vertex piece passes the original mesh-local position and normal to the fragment shader. Instances at different locations therefore look up floor zones using the same coordinates, affecting room/street lighting and ambient occlusion. | Use the instance's world position and correctly transformed normal for world lookups. Compare two nonuniformly scaled instances of one mesh with their baked equivalents on opposite sides of a controlled zone boundary. |
| W12b · P2 | In OGRE PBS, `setDiffuse` folds 1/π into the material's diffuse coefficient before the custom pixel hook runs. The hook takes the resulting red channel as texture red and mixes paint and blood into the surface without applying the same normalization. | Compare unpainted, half-covered and fully covered swatches under fixed light, including nonwhite base textures and blood. Check the red modulation and PBS scaling independently. |
| W12c · P2 | `GameWorld3D.cpp` writes dirt paths as RGBA (110, 95, 72, 85). The Metal and legacy path predicates recognize (122, 98, 70, 150), so generated paths skip the soft-edge branch on both backends. | Align the predicates with the real game encoding. Sample the center and boundary of a generated path beside a clear cell in both renderers. |
| W12d · P2 | The lighting diagnostic configures the compositor from the default three shadow splits but labels its measurements from the command name. In the purported shadows-off run, the cluster logger accesses a camera grid the engine assumes exists and crashes during readback. The logger is diagnostic-only. | Derive compositor and reporting modes from one setting. Read a valid grid for the active camera and report missing data safely. Run both commands, check actual split counts and verify both shadows-off occupancy reports contain 3,072 cells, including a peak of 32 in the overlap fixture. |

## Coverage

- **Color spaces.** PBS selects sRGB for diffuse/detail color and linear sampling for normal and roughness. The Metal window requests gamma output. Floor paint and zone grids use nearest sampling and raw RGBA8 UNORM, preserving their encoded tags. W12b covers mixing those values into PBS. The end-to-end reference ramp remains F04.
- **Transparency.** Camera cutouts lower their alpha threshold from 0.45 to 0.18 with distance. Shadow cutouts use 0.45. Glass uses fixed 0.35 PBS transparency. F03 covers glass/water material behavior and E06 covers intersecting transparent surfaces.
- **Lighting units.** The lamp adapter permutes the game axes, preserves reach in map units and carries room/street classification separately from its magnitude. The torch reaches 1,200 game units. Directional sun power compensates for the PBS diffuse factor with π. W12a covers instance-space inputs to the zone lookup.
- **Per-frame work.** Static mesh resends compare material groups before uploading changed buffers. A static resend also recreates instance nodes. Moving mesh groups write their active vertex/index ranges into pooled dynamic buffers. Floor grids skip GPU uploads when their source key matches, though checking the key still copies CPU data. The custom PBS listener writes 64 bytes per non-shadow pass and zero per shadow-caster pass.

## Checks against the reviewed revision

- Rebuilt the Metal target and ran `build/tests ogre_`: 19 tests, 2,456,410 checks, zero failures.
- `build/fpsgame-ogre --light-check build/w12` completed both doorway sequences. The room lamp raised the indoor green sample by 63.48–64 levels and the street lamp raised the outdoor sample by 80–80.8. Each opposite sample stayed at baseline. The process then exited 139. The macOS crash report shows `ClusterLog::frameRenderingQueued` calling `Ogre::ForwardPlusBase::getGridBuffer`; the occupancy CSV was empty.
- `build/fpsgame-ogre --light-shadow-check build/w12/shadow-direct` exited successfully and wrote all 360 timed samples. The current run supplies no valid shadows-off timing comparison.
