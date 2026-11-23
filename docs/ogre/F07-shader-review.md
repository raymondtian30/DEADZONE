# F07 · Shader and compositor review

Reviewer: the `game-reviewer` subagent (read-only), 2026-11-23, on `fc57ee4..a1d1441` (F01–F06a). It read the
current tree; it did not run builds. It did not check `MetalScreenshots.cpp`, the legacy persistence constant,
`WeatherCheck.mm`, `LensCheck.mm`, `GlChecks.mm`, `appendRain` or `GameFx.cpp`.

## Found clean

Pass-buffer layout (312 floats, 78 `float4` in the same order in C++, MSL and GLSL; std140 stride 16), the lens
uniforms (2,176 bytes, under Metal's 4 KB), every encode/decode round trip (fog, rain, wet, glow, glass and water,
effects, veils, sky, lens, copy and focus passes, held item), texture orientation and the unflipped dirt map,
display-value mipmaps, LOD bias, night-vision history, clamped texel fetches, the GLSL swaps, the aim focus before the
first-person pass, the lens before the Canvas, lightning through the tube, and teardown.

## Findings and dispositions

| # | Severity | Finding | Disposition |
| --- | --- | --- | --- |
| 1 | P2 | Smoke veil and screen vignette both in first-person sub-group 0: their order is undefined (legacy: veil, then vignette) | F07a |
| 2 | P2 | The vignette mesh is rebuilt (Item, Mesh, VAO, buffer) every frame while aiming in or out | F07b |
| 3 | P2 | Lightning outside night vision blends in linear light on the Canvas: about 35 levels brighter than legacy, and over the gun | F07c |
| 4 | P2 | The bright pass reads 2 x 2 of the 4 x 4 drawable pixels under each texel on Retina: small highlights skipped or flicker | F07d: not changed. Legacy does the same: `LensPass.cpp` keeps the picture at `GetRenderWidth()` (drawable size) and the bright copy at half the logical size, drawn with one bilinear tap per texel. Supersampling it would make the glare smoother than legacy's |
| 5 | P2 | Mist veils have no sub-group of their own: their order against effects behind glass follows AABB depth | F07a |
| 6 | P3 | The sky box is drawn first without depth: every covered pixel still runs the sky (two fbm, rain) and PBS | F07e: sky after the opaque level, depth tested; blended things in a later queue. Gain not yet measured (noisy machine), V07 |
| 7 | P3 | The vignette's `1 - (1 - a)^2.2` uses the power curve where the target uses exact sRGB | F07f: kept. For black over a display value `d`, legacy gives `d (1 - a)`; the linear blend gives `lin(d) (1 - a')`. With `lin(x) = x^2.2`, `a' = 1 - (1 - a)^2.2` is exact; exact sRGB is not multiplicative, so no cover could match it at every `d` |
| 8 | P3 | A stale comment calls glass premultiplied (it is Fade) | F07f |
| 9 | P3 | The GLSL converter does not guard `fmod`, `rsqrt`, `.sample(`, `half`, `thread` | F07f |
| 10 | P3 | World rain is drawn under the first-person vignette; legacy draws its streaks after it (corners slightly darker) | Accepted: the streaks are world geometry now, in the scene's depth; the difference is a few levels in the corners with the optics off |

Verdict: acceptable with repairs 1–5.

## F07g · Re-review of F07a–f

The same reviewer, on `3b2c0ec..427ba61`: findings 1, 2, 3, 5 and 6 are repaired without regressions it could trace
(sub-group order, vignette buffer on first frame, resize and hide/show, the sky only behind uncovered pixels with
every opaque group, cutout and other-floor geometry writing depth in queue 10 and every blended group in queue 12, the
sphere inside the far plane, the converter guards, `flash` and `flashOver` never both set). It withdrew finding 4
(legacy samples the bright copy the same way). Remaining:

| Item | Severity | Finding | Disposition |
| --- | --- | --- | --- |
| A | P2 | With the lens optics off and not hurt, legacy draws lightning under the held item; `flashOver` whitens the gun too | Accepted for now: a white first-person layer under the item with a cover correction would match; noted as a gap |
| B | P3 | `flashOver` mixes over an unclamped colour (glare can exceed 1); legacy blends over a clipped picture | F07h |
| C | P3 | The Canvas's hip muzzle flash, laser and shell now sit over the lightning; legacy draws them under the lens | Accepted: small, brief |
| D | P3 | `setVignette` maps a dynamic buffer with no once-per-frame guard (`setHeldItem` has one) | F07h |
| E | P3 | `WorldSky.h` header comment still describes the box drawn first | F07h |

F07h repaired B, D and E, and one more found while checking them: the F07e queue change had left blended groups in
the static mesh (fixtures put effect quads there; the game sends only glass) in queue 10, under the depth-tested sky.
All blended static groups now go to queue 12 with their sub-groups.
