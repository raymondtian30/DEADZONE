# AK-74: parts to put in this folder

One file per part, named exactly as below (`.glb` or `.gltf`).
Parts marked optional can be left out: they then stay fixed as part of the body.

| File | What it is |
|---|---|
| `body.glb` | Receiver, stock, barrel, handguard, dust cover: everything that never moves. |
| `mag.glb` | Curved magazine. Rocks out and a new one rocks in on reload. |
| `bolt_carrier.glb` | Bolt carrier WITH its charging handle (on an AK they are one piece, on the right side). Slides back on reload and when firing. |
| `trigger.glb` | Optional. Pivot (origin) at the trigger pin. |
| `safety.glb` | Optional. Long safety lever on the right. Pivot (origin) at its hinge. |
| `mag_extended.glb` | Optional. The extended magazine, placed like `mag`. |

See `assets/models/README.md` for how to export them so they line up.
