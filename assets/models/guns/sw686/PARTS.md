# Smith & Wesson Model 686 .357 revolver: parts to put in this folder

One file per part, named exactly as below (`.glb` or `.gltf`).
Parts marked optional can be left out: they then stay fixed as part of the body.

| File | What it is |
|---|---|
| `frame.glb` | Frame, barrel and grip: everything that never moves. |
| `cylinder.glb` | Six-shot cylinder. Spins when firing. Pivot (origin) on the cylinder axis. |
| `crane.glb` | The arm the cylinder swings out on for a reload. Pivot (origin) at its hinge pin. |
| `round.glb` | One .357 cartridge, on its own. Shown going into the cylinder on reload. |
| `hammer.glb` | Pivot (origin) at the hammer pin. Cocks back before each shot. |
| `trigger.glb` | Optional. Pivot (origin) at the trigger pin. |

See `assets/models/README.md` for how to export them so they line up.
