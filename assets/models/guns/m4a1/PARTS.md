# M4A1 carbine: parts to put in this folder

One file per part, named exactly as below (`.glb` or `.gltf`).
Parts marked optional can be left out: they then stay fixed as part of the body.

| File | What it is |
|---|---|
| `body.glb` | Receiver, stock, barrel, handguard, sights: everything that never moves. |
| `mag.glb` | Magazine. Drops out of the bottom and a new one goes in on reload. |
| `charging_handle.glb` | T-shaped handle at the back of the upper receiver. Pulled back at the end of a reload. |
| `bolt_carrier.glb` | Optional. The bolt seen through the ejection port; kicks back when firing. |
| `trigger.glb` | Optional. Pivot (origin) at the trigger pin. |
| `mag_extended.glb` | Optional. The extended magazine, placed like `mag`. |

See `assets/models/README.md` for how to export them so they line up.
