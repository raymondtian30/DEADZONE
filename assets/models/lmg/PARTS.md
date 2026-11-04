# LMG: parts to put in this folder

One file per part, named exactly as below (`.glb` preferred; `.gltf`, `.obj` or `.stl` also work).
Parts marked optional can be left out: they then stay fixed as part of the body.

| File | What it is |
|---|---|
| `body.glb` | Receiver, stock, barrel, bipod: everything that never moves. |
| `box.glb` | Ammunition box under or beside the gun. Swapped on reload. |
| `feed_cover.glb` | Top cover over the belt. Hinges open on reload. Pivot (origin) at its hinge. |
| `charging_handle.glb` | Slides back at the end of a reload. |
| `belt.glb` | Optional. The short length of belt between box and feed tray. |
| `trigger.glb` | Optional. Pivot (origin) at the trigger pin. |

See `assets/models/README.md` for how to export them so they line up.
