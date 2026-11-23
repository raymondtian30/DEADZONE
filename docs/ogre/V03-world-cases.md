# V03 · The 108 world cases

A07's cases (9 layouts x day/dusk/night x clear/rain/storm/fog), run on both renderers with `tools/ogre_capture.py
--match 'layoutN-*' --backend both --fixed-step` (V01) and compared with `tools/ogre_compare.py` (V02), one batch per
layout. Every case gets a result after looking at the frames, not only the scores:

- **pass**: the same map, landmarks, camera, time of day and weather (A10 V1, V2, V4), brightness within A10 V3's
  +-20 %, nothing missing or broken.
- **accepted**: a difference A10 lists as intended or one recorded earlier in the migration, named in the row.
- **fail**: something missing, broken or wrong; it becomes a repair block.

Differences seen in every batch, each recorded earlier and not repeated in the rows unless a case shows them strongly:

- Sun shadows: OGRE casts sharp cascaded shadows (W09) where legacy's are softer and lighter, so shaded faces (the
  big crate in layout 0) are darker.
- Lamp heads and other glowing parts: warm yellow on OGRE, burnt white on legacy (legacy adds its glow in display
  values and its lens glare clips it; W04, F05a).
- Small material differences: PBS highlights and roughness (A10's intended change for W04).

Frames, manifests and reports are under `build/v03/` (not committed); each batch's side-by-side sheet is here.

> The per-layout tables below record the first pass (before V03j). V03j changed dim surfaces; the recapture of all
> 108 cases after it is summarised in the V03j section (luma 0.903–1.026, none flagged).

## V03a · Layout 0, Compound

[Legacy and OGRE side by side](V03-layout0.jpg) (each pair: legacy left, OGRE right).

| Case | Luma ratio | Edges matched | Shift | Report flags | Result | Disposition |
| --- | ---: | ---: | --- | --- | --- | --- |
| `layout0-compound-day-clear` | 0.959 | 0.981 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 4 %. |
| `layout0-compound-day-fog` | 0.961 | 0.976 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 4 %. |
| `layout0-compound-day-rain` | 0.975 | 0.991 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 4 %. |
| `layout0-compound-day-storm` | 0.964 | 0.99 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 4 %. |
| `layout0-compound-dusk-clear` | 0.986 | 0.977 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 4 %. |
| `layout0-compound-dusk-fog` | 0.997 | 0.986 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 4 %. |
| `layout0-compound-dusk-rain` | 0.989 | 0.993 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 4 %. |
| `layout0-compound-dusk-storm` | 0.989 | 0.99 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 4 %. |
| `layout0-compound-night-clear` | 0.97 | 0.98 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 4 %. |
| `layout0-compound-night-fog` | 0.995 | 0.986 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 4 %. |
| `layout0-compound-night-rain` | 0.976 | 0.99 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 4 %. |
| `layout0-compound-night-storm` | 0.976 | 0.988 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 4 %. |

## V03b · Layout 1, Warehouse

[Legacy and OGRE side by side](V03-layout1.jpg) (each pair: legacy left, OGRE right).

| Case | Luma ratio | Edges matched | Shift | Report flags | Result | Disposition |
| --- | ---: | ---: | --- | --- | --- | --- |
| `layout1-warehouse-day-clear` | 0.949 | 0.967 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 14 %. |
| `layout1-warehouse-day-fog` | 0.959 | 0.962 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 14 %. |
| `layout1-warehouse-day-rain` | 0.978 | 0.991 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 14 %. |
| `layout1-warehouse-day-storm` | 0.971 | 0.988 | 0, -4 | none | **pass** | Same scene, camera and weather; brightness within 14 %. |
| `layout1-warehouse-dusk-clear` | 0.964 | 0.959 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 14 %. |
| `layout1-warehouse-dusk-fog` | 0.975 | 0.988 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 14 %. |
| `layout1-warehouse-dusk-rain` | 0.962 | 0.987 | 0, -4 | none | **pass** | Same scene, camera and weather; brightness within 14 %. |
| `layout1-warehouse-dusk-storm` | 0.947 | 0.987 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 14 %. |
| `layout1-warehouse-night-clear` | 0.87 | 0.96 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 14 %. |
| `layout1-warehouse-night-fog` | 0.953 | 0.989 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 14 %. |
| `layout1-warehouse-night-rain` | 0.906 | 0.981 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 14 %. |
| `layout1-warehouse-night-storm` | 0.878 | 0.974 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 14 %. |

## V03c · Layout 2, Office

[Legacy and OGRE side by side](V03-layout2.jpg) (each pair: legacy left, OGRE right).

| Case | Luma ratio | Edges matched | Shift | Report flags | Result | Disposition |
| --- | ---: | ---: | --- | --- | --- | --- |
| `layout2-office-day-clear` | 0.992 | 0.935 | 0, -4 | none | **pass** | Same scene, camera and weather; brightness within 4 %. |
| `layout2-office-day-fog` | 0.996 | 0.954 | 0, -4 | none | **pass** | Same scene, camera and weather; brightness within 4 %. |
| `layout2-office-day-rain` | 0.991 | 0.982 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 4 %. |
| `layout2-office-day-storm` | 0.986 | 0.99 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 4 %. |
| `layout2-office-dusk-clear` | 0.983 | 0.879 | 0, -4 | none | **pass** | Same scene, camera and weather; brightness within 4 %. |
| `layout2-office-dusk-fog` | 0.989 | 0.894 | 0, -4 | none | **pass** | Same scene, camera and weather; brightness within 4 %. |
| `layout2-office-dusk-rain` | 0.981 | 0.969 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 4 %. |
| `layout2-office-dusk-storm` | 0.976 | 0.993 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 4 %. |
| `layout2-office-night-clear` | 0.969 | 0.994 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 4 %. |
| `layout2-office-night-fog` | 0.978 | 0.987 | 4, 0 | none | **pass** | Same scene, camera and weather; brightness within 4 %. |
| `layout2-office-night-rain` | 0.966 | 0.996 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 4 %. |
| `layout2-office-night-storm` | 0.961 | 0.99 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 4 %. |

## V03d · Layout 3, Town

[Legacy and OGRE side by side](V03-layout3.jpg) (each pair: legacy left, OGRE right).

| Case | Luma ratio | Edges matched | Shift | Report flags | Result | Disposition |
| --- | ---: | ---: | --- | --- | --- | --- |
| `layout3-town-day-clear` | 0.912 | 0.919 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 9 %. |
| `layout3-town-day-fog` | 0.924 | 0.919 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 9 %. |
| `layout3-town-day-rain` | 0.973 | 0.988 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 9 %. |
| `layout3-town-day-storm` | 0.977 | 0.993 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 9 %. |
| `layout3-town-dusk-clear` | 0.999 | 0.982 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 9 %. |
| `layout3-town-dusk-fog` | 0.998 | 0.984 | 0, 0 | none | **pass** | Same scene and weather; the lit window glows whiter on OGRE (glow difference noted at the top). |
| `layout3-town-dusk-rain` | 0.993 | 0.997 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 9 %. |
| `layout3-town-dusk-storm` | 0.997 | 0.998 | 0, -4 | none | **pass** | Same scene, camera and weather; brightness within 9 %. |
| `layout3-town-night-clear` | 0.991 | 0.996 | 0, -4 | none | **pass** | Same scene, camera and weather; brightness within 9 %. |
| `layout3-town-night-fog` | 0.991 | 0.998 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 9 %. |
| `layout3-town-night-rain` | 0.996 | 0.993 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 9 %. |
| `layout3-town-night-storm` | 0.994 | 0.996 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 9 %. |

## V03e · Layout 4, Harbor

[Legacy and OGRE side by side](V03-layout4.jpg) (each pair: legacy left, OGRE right).

| Case | Luma ratio | Edges matched | Shift | Report flags | Result | Disposition |
| --- | ---: | ---: | --- | --- | --- | --- |
| `layout4-harbor-day-clear` | 0.901 | 0.902 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 11 %. |
| `layout4-harbor-day-fog` | 0.897 | 0.919 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 11 %. |
| `layout4-harbor-day-rain` | 0.963 | 0.932 | 0, -4 | none | **pass** | Same scene, camera and weather; brightness within 11 %. |
| `layout4-harbor-day-storm` | 0.956 | 0.939 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 11 %. |
| `layout4-harbor-dusk-clear` | 0.922 | 0.902 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 11 %. |
| `layout4-harbor-dusk-fog` | 0.932 | 0.901 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 11 %. |
| `layout4-harbor-dusk-rain` | 0.936 | 0.926 | 0, -4 | none | **pass** | Same scene, camera and weather; brightness within 11 %. |
| `layout4-harbor-dusk-storm` | 0.914 | 0.936 | 0, -4 | none | **pass** | Same scene, camera and weather; brightness within 11 %. |
| `layout4-harbor-night-clear` | 0.837 | 0.913 | -4, -4 | none | **pass** | Shaded walls darker on OGRE than legacy (the V03j difference); inside +-20 %. |
| `layout4-harbor-night-fog` | 0.892 | 0.929 | -4, -4 | none | **pass** | Shaded walls darker on OGRE than legacy (the V03j difference); inside +-20 %. |
| `layout4-harbor-night-rain` | 0.833 | 0.927 | 0, -4 | none | **pass** | Shaded walls darker on OGRE than legacy (the V03j difference); inside +-20 %. |
| `layout4-harbor-night-storm` | 0.763 | 0.919 | 0, 0 | luma 0.76 outside +-20 % | **fail** | Near wall in shade about half legacy's brightness (8.8 vs 16 of 255); floor and sky match. Repair block V03j. |

## V03f · Layout 5, Estate

[Legacy and OGRE side by side](V03-layout5.jpg) (each pair: legacy left, OGRE right).

| Case | Luma ratio | Edges matched | Shift | Report flags | Result | Disposition |
| --- | ---: | ---: | --- | --- | --- | --- |
| `layout5-estate-day-clear` | 0.965 | 0.969 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 8 %. |
| `layout5-estate-day-fog` | 0.981 | 0.983 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 8 %. |
| `layout5-estate-day-rain` | 0.978 | 0.991 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 8 %. |
| `layout5-estate-day-storm` | 0.968 | 0.988 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 8 %. |
| `layout5-estate-dusk-clear` | 0.967 | 0.981 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 8 %. |
| `layout5-estate-dusk-fog` | 0.986 | 0.983 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 8 %. |
| `layout5-estate-dusk-rain` | 0.973 | 0.991 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 8 %. |
| `layout5-estate-dusk-storm` | 0.968 | 0.986 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 8 %. |
| `layout5-estate-night-clear` | 0.924 | 0.98 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 8 %. |
| `layout5-estate-night-fog` | 0.979 | 0.993 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 8 %. |
| `layout5-estate-night-rain` | 0.947 | 0.988 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 8 %. |
| `layout5-estate-night-storm` | 0.943 | 0.98 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 8 %. |

## V03g · Layout 6, Refinery

[Legacy and OGRE side by side](V03-layout6.jpg) (each pair: legacy left, OGRE right).

| Case | Luma ratio | Edges matched | Shift | Report flags | Result | Disposition |
| --- | ---: | ---: | --- | --- | --- | --- |
| `layout6-refinery-day-clear` | 0.975 | 0.963 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 9 %. |
| `layout6-refinery-day-fog` | 0.986 | 0.986 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 9 %. |
| `layout6-refinery-day-rain` | 0.972 | 0.983 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 9 %. |
| `layout6-refinery-day-storm` | 0.963 | 0.977 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 9 %. |
| `layout6-refinery-dusk-clear` | 0.955 | 0.976 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 9 %. |
| `layout6-refinery-dusk-fog` | 0.975 | 0.985 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 9 %. |
| `layout6-refinery-dusk-rain` | 0.954 | 0.985 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 9 %. |
| `layout6-refinery-dusk-storm` | 0.948 | 0.976 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 9 %. |
| `layout6-refinery-night-clear` | 0.923 | 0.978 | 0, 4 | none | **pass** | Same scene, camera and weather; brightness within 9 %. |
| `layout6-refinery-night-fog` | 0.963 | 0.979 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 9 %. |
| `layout6-refinery-night-rain` | 0.925 | 0.978 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 9 %. |
| `layout6-refinery-night-storm` | 0.919 | 0.978 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 9 %. |

## V03h · Layout 7, Border

[Legacy and OGRE side by side](V03-layout7.jpg) (each pair: legacy left, OGRE right).

| Case | Luma ratio | Edges matched | Shift | Report flags | Result | Disposition |
| --- | ---: | ---: | --- | --- | --- | --- |
| `layout7-border-day-clear` | 0.949 | 0.963 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 12 %. |
| `layout7-border-day-fog` | 0.967 | 0.965 | 0, 4 | none | **pass** | Same scene, camera and weather; brightness within 12 %. |
| `layout7-border-day-rain` | 0.974 | 0.985 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 12 %. |
| `layout7-border-day-storm` | 0.966 | 0.986 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 12 %. |
| `layout7-border-dusk-clear` | 0.959 | 0.983 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 12 %. |
| `layout7-border-dusk-fog` | 0.974 | 0.987 | 0, -4 | none | **pass** | Same scene, camera and weather; brightness within 12 %. |
| `layout7-border-dusk-rain` | 0.964 | 0.991 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 12 %. |
| `layout7-border-dusk-storm` | 0.952 | 0.992 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 12 %. |
| `layout7-border-night-clear` | 0.888 | 0.991 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 12 %. |
| `layout7-border-night-fog` | 0.949 | 0.98 | 0, -4 | none | **pass** | Same scene, camera and weather; brightness within 12 %. |
| `layout7-border-night-rain` | 0.914 | 0.988 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 12 %. |
| `layout7-border-night-storm` | 0.893 | 0.979 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 12 %. |

## V03i · Layout 8, Complex

[Legacy and OGRE side by side](V03-layout8.jpg) (each pair: legacy left, OGRE right).

| Case | Luma ratio | Edges matched | Shift | Report flags | Result | Disposition |
| --- | ---: | ---: | --- | --- | --- | --- |
| `layout8-complex-day-clear` | 1.003 | 0.932 | -4, 4 | none | **pass** | Same scene, camera and weather; brightness within 2 %. |
| `layout8-complex-day-fog` | 1.003 | 0.93 | -4, 4 | none | **pass** | Same scene, camera and weather; brightness within 2 %. |
| `layout8-complex-day-rain` | 1.005 | 0.975 | 0, -4 | none | **pass** | Same scene, camera and weather; brightness within 2 %. |
| `layout8-complex-day-storm` | 1.003 | 0.975 | 0, -4 | none | **pass** | Same scene, camera and weather; brightness within 2 %. |
| `layout8-complex-dusk-clear` | 1.001 | 0.976 | 0, 0 | none | **pass** | Same scene, camera and weather; brightness within 2 %. |
| `layout8-complex-dusk-fog` | 1.0 | 0.976 | 0, -4 | none | **pass** | Same scene, camera and weather; brightness within 2 %. |
| `layout8-complex-dusk-rain` | 0.997 | 0.977 | 0, -4 | none | **pass** | Same scene, camera and weather; brightness within 2 %. |
| `layout8-complex-dusk-storm` | 0.996 | 0.97 | 0, -4 | none | **pass** | Same scene, camera and weather; brightness within 2 %. |
| `layout8-complex-night-clear` | 0.995 | 0.971 | 0, -4 | none | **pass** | Same scene, camera and weather; brightness within 2 %. |
| `layout8-complex-night-fog` | 0.995 | 0.966 | 0, -4 | none | **pass** | Same scene, camera and weather; brightness within 2 %. |
| `layout8-complex-night-rain` | 0.993 | 0.968 | 0, -4 | none | **pass** | Same scene, camera and weather; brightness within 2 %. |
| `layout8-complex-night-storm` | 0.99 | 0.961 | 0, -4 | none | **pass** | Same scene, camera and weather; brightness within 2 %. |

## V03j · Repair: walls lit by the sky alone

`layout4-harbor-night-storm` failed V03e (luma 0.763); every outdoor night case leaned the same way (0.83–0.92).
Measured by switching terms off in both shaders (local experiments, not committed), harbor night-clear, near wall
(of 255):

| Output | Legacy | OGRE before |
| --- | ---: | ---: |
| albedo x 0.3 | 42.7 | 39.3 |
| albedo x ambient x 0.62 | 25.6 | 20.1 |
| full | 30.4 | 25.0 |

The light model matched; the colour maths did not. F04a gave `albedo_linear x light^2.2`, and the frame's target
encodes exact sRGB. The two curves part near black (display 0.1 comes back as 0.073), so dim surfaces, walls under
the night sky most, lost up to a quarter. F04a (`DeadzoneWorld_piece_ps.metal`, GLSL regenerated) now forms legacy's
product in display values, `toLinear(toDisplay(albedo) x (ambient + sun + lamps))`, and adds the difference from what
PBS added as before.

All 108 cases recaptured on OGRE with `--fixed-step` and compared with V03's legacy frames: luma 0.903–1.026, edges
matched 0.88–1.0, **0 flagged**. Harbor: night-storm 0.762 to 0.971, night-clear 0.837 to 0.966, night-rain 0.832 to
0.974; the complex's interiors stay at 0.998–1.005. Lowest now `layout4-harbor-day-fog` (0.903): by day OGRE's sun
shadow lies on walls legacy's softer shadow leaves lit (with shadows switched off the far wall matched legacy to 0.01
levels), the W09 difference listed at the top, inside +-20 %.

OGRE fixtures after the change, all exit 0: `--light-check`, `--light-shadow-check`, `--instance-light-check`,
`--wet-check`, `--fog-check`, `--glass-check`, `--glow-check`, `--sky-check`, `--rain-check`, `--ramp-check`,
`--transparency-check`, `--viewmodel-check`, `--gun-check`, `--effects-check`, `--soldier-check`, `--lens-check`.
`tools/ogre_glsl_pieces.py --check` passes.

