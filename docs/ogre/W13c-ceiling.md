# W13c — Layout 6 ceiling: no ambient specular

## Cause

The bright stripes came from the hemisphere ambient term, not the room lights or the indoor ambient colour.

- The world piece's `DoAmbientLighting` added the hemisphere colour to both `envColourD` (diffuse) and `envColourS` (specular). OGRE PBS weights the specular ambient by Fresnel, and Fresnel approaches 1 at grazing angles. A large ceiling seen nearly edge-on therefore picked up most of the ambient light as a sheen. The ceiling photo's normal and roughness ridges turned that sheen into stripes, which got brighter toward the horizon.
- Legacy has only diffuse ambient: `mix(uAmbOut, uAmbIn * dim, indoor) * hemi * lit * ao`. Its only specular is the sun's.
- The room-light and indoor-ambient formulas were checked against legacy and already match (W08). The doorway checks are unaffected because floors are seen at ordinary angles.

Experiment: with only the `envColourS` line removed, the stripes disappeared and the ceiling went dark, as in legacy. Nothing else changed.

## Repair

`DeadzoneWorld_piece_ps.metal` no longer adds ambient specular. The sun's direct specular from PBS is unchanged. Glass and water reflections belong to F03.

## Evidence

Layout 6, seed 1, A07 day view, `--fixed-step`. From left: legacy, OGRE before, OGRE after. The ceiling is now dark with faint panel lines, as in legacy. The headless suite is unaffected (shader only). The layout 0 day capture still shows its outdoor surfaces, car and crates as before, apart from the W13b tyres.

![Layout 6: legacy, OGRE before, OGRE after](W13c-ceiling.jpg)
