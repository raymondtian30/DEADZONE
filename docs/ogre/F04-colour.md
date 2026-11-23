# F04 · Linear lighting, exposure and output conversion

Decided 2026-11-23 for the OGRE-Next Metal backend. Checked by `build/fpsgame-ogre --ramp-check out.png`.

## The pipeline

| Stage | What it is | Conversion |
| --- | --- | --- |
| Frame | The window's 8-bit BGRA **sRGB** target (`options["gamma"] = "true"`, main.mm) | The GPU encodes linear values to sRGB on write and blends in linear light |
| Photo textures | Colour maps loaded as sRGB textures | The GPU decodes on sampling |
| Data grids | Paint and zone grids (W06), normal and roughness maps | `PFG_RGBA8_UNORM`: none |
| Lighting | OGRE PBS, linear light | Legacy light values (sun, sky, lamps, room light) are linearised term by term with `x^2.2` (W07); F04a corrects the sum to legacy's (below) |
| Tints and factors | Vertex colour, zone light, ambient occlusion, de-tiling variation | `x^2.2`. It is multiplicative (`(ab)^2.2 = a^2.2 b^2.2`), so legacy's products of display values stay products |
| Legacy display-space mixes | Fog (F01), rain sheets (F02c), wet ground (F02d), lamp glow (F02e), glass and water (F03) | Exact sRGB encode, mix as legacy does, exact sRGB decode |
| Direct display colours | Sky (F02a/b), veils (F02f), effects (E04), the held item (C06), the Canvas HUD (P10) | Exact sRGB decode, so the target's encode returns the value drawn |

## Exposure

Fixed at 1. There is no HDR target, no tone map and no automatic exposure: legacy has none, its display values clip
at 1, and A10's brightness check (V3) compares against those frames. A value above 1 clips on the 8-bit target as it
does in legacy. Bright-light effects that legacy has (lens glare and halos, the lightning white) are screen effects
of the lens pass (F05), not exposure. Revisit only with an owner decision to change the game's look.

## What still differs from legacy

- **Blending happens in linear light.** Legacy blends display values. Glass, effects, veils and the smoke veil (V04a: the Metal Canvas no longer does; it draws through a non-sRGB view and blends display values.)
  therefore blend a little differently: a pane at legacy's 0.22 cover takes a pure green from 255 to 231 here, where
  legacy's blend would give about 217 (F03). Blending in display values would need a UNORM target with the encode
  done in every shader, including PBS's lighting output; not done.
- **Sums of light terms (repaired in F04a).** W07 linearised each legacy light term alone and let PBS add them,
  which is far darker than legacy wherever two terms overlap: sky 0.3 plus a lamp 0.5 gives 0.61 linear in legacy
  and 0.29 that way. By day the sunlit pavement came out grey where legacy's is near white. The world piece now adds
  `albedo x (lin(A + S + L) - (ambient + lin(sun) N.L shadow + lin(lamps)))` to each opaque level pixel: legacy's sum
  of the sky light A, the sun S and the lamps and torch L in display values, linearised, less the terms PBS added.
  PBS's highlights are untouched. `OgreWorld::setLegacyLightSum` (the game turns it on; fixtures keep W-phase
  numbers). Leaf cards, glass and blended surfaces are left out.

## The reference ramp

`--ramp-check` draws 32 grey steps (0 to 255) as world effect geometry and with the Canvas, captures the composed
frame and reads every step back. A step must come back within one level. The log also prints what a missing decode
(the display value treated as linear: 128 reads 188) and a doubled one (128 reads 55) would give; mid-ramp both are
at least 5 levels away, so either mistake fails the check.

Before this block the effects path decoded with `x^2.2`: the ramp read back up to 9 levels dark in the shadows
(8 → 2, 16 → 7, 32 → 26). It now decodes exactly: every world and Canvas step reads back exactly.
