# W07 — Sun and time of day

## What changed

- **Mapping.** `worldlighting::fromView` ([WorldLighting.h](../../src/platform/ogre/WorldLighting.h)) turns the game's `w3d::View` (from `Game::fillWorldView`: time of day, weather, lamps) into OGRE lights:
  - *Sun:* the light travels opposite `sunDir`, mapped to OGRE space (W01). Its colour is `sunCol` linearised (^2.2).
  - *Hemisphere ambient:* upper `ambOut`^2.2 and lower (0.24·`ambOut`)^2.2. Legacy's `hemi = 0.62 + 0.38·N.z` and OGRE's blend `0.5 + 0.5·N.up` are both linear in N.z, so they match.
  - *Shadow strength:* `sunShadow` is passed through for W09.
- **Each frame.** `OgreWorld::setLighting` replaces W04's fixed test light from `setCamera`. OGRE folds 1/π into the diffuse colour (kD) for direct light, so the sun's power scale carries π, giving legacy's `albedo × light`. The ambient path does not fold in 1/π, so the ambient is applied ×1. The captures settled this: ×π made the ground far too bright at dusk and night.

## Why each light is linearised on its own

Legacy adds light in display space and PBS in linear space. Linearising each term on its own is exact for a surface lit by one term. Where the sun and sky add, it is an approximation; F04 settles exposure and output conversion.

## Not in W07

- Indoor ambient, and the zone grid's lit/dim cells: W08.
- Cast shadows: W09.
- Sky colour, sun disc and stars: F02.
- Weather fog: F01.

## Evidence

Headless test `ogre_world_light_follows_the_games_time_of_day` (layout 0, seed 1, clear weather). It checks the light direction against `sunDir` and the linearised colours, and that the sun's luminance falls from day to dusk to night. Recorded values (sun towards, in game space; linear sun colour; linear sky):

| Time | Sun towards | Sun colour | Sky (upper) |
| --- | --- | --- | --- |
| Day | (−0.39, 0.43, 0.81) | 0.995, 0.854, 0.674 | 0.194, 0.218, 0.258 |
| Dusk | (−0.65, 0.73, 0.20) | 0.433, 0.253, 0.140 | 0.145, 0.110, 0.091 |
| Night | (−0.41, 0.46, 0.78) | 0.002, 0.002, 0.003 | 0.038, 0.055, 0.118 |

Metal fixtures (2026-11-20, Apple M3). Layout 0, seed 1, clear weather, `--fixed-step --frames 60`, `--time 0/1/2`, legacy on the left, OGRE on the right. All were inspected. Exposure is recorded as the mean RGB of the lower-left ground region:

| Time | Legacy | OGRE, ambient ×π | OGRE, ambient ×1 (chosen) |
| --- | --- | --- | --- |
| Day | 106, 95, 76 | 131, 121, 107 | 108, 95, 77 |
| Dusk | 39, 30, 23 | 89, 72, 57 | 58, 44, 32 |
| Night | 22, 22, 23 | 41, 47, 62 | 21, 24, 33 |

Day and night now match legacy within a few levels. Dusk is still brighter: the low sun lights open ground that legacy darkens with cast shadows (W09) and corner occlusion (W08). The sky, sun disc, stars and clouds are F02; OGRE shows the flat clear colour.

![Legacy and OGRE at day, dusk and night](W07-time-of-day.jpg)

The merged suite passed (439 tests and 4,579,367 checks with 0 failures, UI 13/0, sound 3/0, mesh manifest unchanged), and `ogre-ui-test` passed 2/0.
