# M249 SAW light machine gun: parts to put in this folder

One file per part, named exactly as below (`.glb` or `.gltf`).
Parts marked optional can be left out: they then stay fixed as part of the body.

| File | What it is |
|---|---|
| `body.glb` | Receiver, stock, barrel, bipod: everything that never moves. |
| `box.glb` | 200-round ammunition box (or soft pouch) under the left side. Swapped on reload. |
| `feed_cover.glb` | Top cover over the belt. Hinges open on reload. Pivot (origin) at its hinge. |
| `charging_handle.glb` | On the right side of the receiver. Slides back at the end of a reload. |
| `belt.glb` | Optional. The short length of belt between box and feed tray. |
| `trigger.glb` | Optional. Pivot (origin) at the trigger pin. |

See `assets/models/README.md` for how to export them so they line up.
