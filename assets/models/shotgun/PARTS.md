# PUMP SHOTGUN: parts to put in this folder

One file per part, named exactly as below (`.glb` preferred; `.gltf`, `.obj` or `.stl` also work).
Parts marked optional can be left out: they then stay fixed as part of the body.

| File | What it is |
|---|---|
| `body.glb` | Receiver, stock, barrel, magazine tube: everything that never moves. |
| `pump.glb` | Forend. Slides back and forward to rack. |
| `shell.glb` | One shotgun shell, on its own. Shown going into the loading port during reloads. |
| `trigger.glb` | Optional. Pivot (origin) at the trigger pin. |

See `assets/models/README.md` for how to export them so they line up.
