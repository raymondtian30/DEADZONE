# A08 · Native baseline captures

Each sheet groups one layout's 12 cases. Rows show day, dusk and night. Columns
show clear, rain, storm and fog. The captions match the case IDs in the
[A07 manifest](../A07-capture-manifest.md).

The desktop GPU game ran serially on the [A01 host](../A01-environment.md) using
the native binary from `e423eba`. Every case uses seed 1, center placement, yaw
0.6, pitch 0 and 240 frames with profiling. The game reports section means
across its 210-frame measurement window after 30 warm-up frames. Case
`layout0-compound-day-clear` reuses the [A06 capture](../A06-capture.md).

The [per-case evidence index](cases.jsonl) contains the exact shell command,
PNG and log paths relative to the repo root, original PNG SHA-256, sheet cell,
CPU update/render average and every profiler section printed for that case.
The original 2400 × 1600 PNGs and raw logs reside under
`build/ogre-baseline/e423eba/` in the baseline workspace. The PR includes
compact review images and the section timings for use in other checkouts.

## Batch inspection

| Layout and capture sheet | Visible landmarks and observations |
| --- | --- |
| [Compound](layout0-compound.webp) | Wooden cover and a blue car flank the courtyard. Lamps and building windows brighten at dusk and night. Dusk fog brightens the lamp halos and ground. |
| [Warehouse](layout1-warehouse.webp) | A green container and concrete pillars frame a yard with a figure on the right. Night leaves much of the yard in silhouette. Fog softens the far wall. |
| [Office](layout2-office.webp) | Interior partitions stay aligned with the central pillar and ceiling lights. A soldier's position varies between cases. Fog is visible as a pale veil inside the office. |
| [Town](layout3-town.webp) | The center camera faces a brick wall and a single window at close range. The pane turns bright yellow at dusk and night. This view captures near materials but has little distant scenery for judging fog. |
| [Harbor](layout4-harbor.webp) | A concrete wall with a yellow stripe dominates the center view. Rain streaks and ground rings are most visible in the storm column. Night scenes are dark, with the stripe and weapon still visible. |
| [Estate](layout5-estate.webp) | A hedge, green container and lamp bracket the same yard. Wet paving has bright highlights in the dusk/night rain and storm cases. Fog washes out the distant hedge. |
| [Refinery](layout6-refinery.webp) | Orange and blue racks lead into the interior past a concrete pillar. The fog column has a pronounced horizontal band that obscures the distant shelving, including at night. |
| [Border](layout7-border.webp) | A wooden container fills the left foreground in front of a brick checkpoint building. A soldier patrols by the doorway. Windows light up at dusk and night. Stars show in the clear night sky. Fog greys out the distant fence line. |
| [Complex](layout8-complex.webp) | The center camera faces a plain interior wall with a framed sign at close range. All 12 cases look nearly identical. Time of day and weather barely affect this view, so it is a poor reference for environment changes. |

## Frame-time summary

The `frame (wall)` mean of each case, in ms per frame over the 210-frame window.
One run per case on a single host. These figures show spread, not a statistically
stable budget. A10 uses them to draft thresholds.

| Layout | Min | Median | Max | Slowest case |
| --- | ---: | ---: | ---: | --- |
| Compound | 16.187 | 18.203 | 20.469 | `layout0-compound-night-storm` |
| Warehouse | 15.446 | 17.697 | 20.791 | `layout1-warehouse-day-fog` |
| Office | 16.710 | 17.153 | 18.132 | `layout2-office-day-storm` |
| Town | 17.611 | 23.301 | 26.891 | `layout3-town-day-storm` |
| Harbor | 15.859 | 22.922 | 25.169 | `layout4-harbor-night-storm` |
| Estate | 19.103 | 21.669 | 27.494 | `layout5-estate-night-fog` |
| Refinery | 21.533 | 23.230 | 25.779 | `layout6-refinery-dusk-storm` |
| Border | 20.175 | 25.067 | 28.792 | `layout7-border-night-storm` |
| Complex | 17.059 | 20.990 | 31.505 | `layout8-complex-day-storm` |

Across all 108 cases the median is 20.830 ms. The fastest case is
`layout1-warehouse-dusk-clear` and the slowest is `layout8-complex-day-storm`.
Town, Harbor and Complex face a near wall from the center placement. Their images
say little about distant scenery, fog or sky, so later comparisons need extra
camera positions for those layouts.

The images and timings came from the captures. The sheets were inspected by eye.
The per-case PNGs themselves are not committed.
