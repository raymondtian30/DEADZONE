# W08 · Clustered world lights

Metal uses the same nearest 32 fixtures as the legacy renderer. OGRE bins their unsigned radii into a 16 × 8 × 24 Forward+ grid with 32 light slots per cluster. The Metal pass reads the indoor, lit and dim channels from the surface's floor grid, offset toward the face normal. It uses the signed-radius convention to select room or street lamps, and applies the view's indoor ambient and wall-corner darkening. The flashlight uses the view direction, strength, cone and 1,200-unit reach independently of the lamp slots.

## Doorway check

The camera moved from 26 units outside the doorway to 26 units inside. Two fixed floor patches on opposite sides of the threshold were sampled before and after each lighting change. The room lamp increased the indoor patch's mean green by 63–64 levels on a 0–255 scale. The street lamp increased the outdoor patch by 80–81 levels. Each opposite patch stayed at its baseline in both views. The flashlight brightened both patches, and switching everything off restored both baselines.

![Doorway from outside and inside with fixtures off, room lamp, street lamp and flashlight](W08-doorway.jpg)

## Cluster occupancy and frame timings

The night Compound fixture (layout 0, seed 1) received 32 game lamps. GPU grid readback found 127 occupied clusters out of 3,072, with a peak of 13 lamps. Placing the 32 lamps together in front of the camera gave a peak of 32 across 748 occupied clusters. [Counts for every cluster in both fixtures](W08-cluster-counts.txt).

Metal command-buffer timings on Apple M3 at 2400 × 1600, in milliseconds. Each condition used 30 warm-up frames followed by 90 serial frames. Frame completion was checked before reading its GPU timestamps. The fixed world geometry includes cutouts and glass. The lights-on case enabled the 32 lamps and the flashlight. The shadow benchmark used three directional PSSM cascades. Distance fog and shadow toggles here are diagnostic fixtures for the later shadow and atmosphere blocks.

| Shadows | Fog | Lights off p50 / p95 | Lights on p50 / p95 |
| --- | --- | ---: | ---: |
| Off | Off | 7.51 / 10.94 | 8.16 / 11.23 |
| Off | On | 4.71 / 8.90 | 7.80 / 11.16 |
| On | Off | 7.25 / 10.44 | 8.06 / 10.48 |
| On | On | 7.62 / 11.07 | 7.90 / 10.36 |

These are whole-frame GPU times from one run per condition on AC power with headless tests running concurrently. The diagnostic also writes per-frame GPU and thread CPU submit times for repeat measurements.

## Reproduce

With the Metal build available, run the following from the repository root. The diagnostics write their captures, cluster counts and timing samples under the supplied directory.

```sh
build/fpsgame-ogre --light-check build/w08
build/fpsgame-ogre --light-shadow-check build/w08
```
