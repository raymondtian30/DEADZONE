# H&K MP5A3: parts to put in this folder

One file per part, named exactly as below (`.glb` or `.gltf`).
Parts marked optional can be left out: they then stay fixed as part of the body.

| File | What it is |
|---|---|
| `body.glb` | Receiver, stock, barrel, handguard: everything that never moves. |
| `mag.glb` | Curved magazine. |
| `charging_handle.glb` | Cocking lever in the tube above the handguard (left side), the MP5 "HK slap" handle. Slides back on reload. |
| `trigger.glb` | Optional. Pivot (origin) at the trigger pin. |
| `mag_extended.glb` | Optional. The extended magazine, placed like `mag`. |

See `assets/models/README.md` for how to export them so they line up.
