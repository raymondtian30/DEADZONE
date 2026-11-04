# Beretta M9 pistol: parts to put in this folder

One file per part, named exactly as below (`.glb` or `.gltf`).
Parts marked optional can be left out: they then stay fixed as part of the body.

| File | What it is |
|---|---|
| `frame.glb` | Frame and grip: everything that never moves. |
| `slide.glb` | Slide with barrel and sights. Kicks back when firing, racked on reload. |
| `mag.glb` | Magazine. Drops out of the grip on reload. |
| `hammer.glb` | Optional. Pivot (origin) at the hammer pin. |
| `trigger.glb` | Optional. Pivot (origin) at the trigger pin. |
| `mag_extended.glb` | Optional. The extended magazine, placed like `mag`. |

See `assets/models/README.md` for how to export them so they line up.
