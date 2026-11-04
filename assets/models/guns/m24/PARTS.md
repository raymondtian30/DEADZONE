# M24 SWS bolt-action sniper rifle (Remington 700 action): parts to put in this folder

One file per part, named exactly as below (`.glb` or `.gltf`).
Parts marked optional can be left out: they then stay fixed as part of the body.

| File | What it is |
|---|---|
| `body.glb` | Receiver, stock, barrel, scope mount: everything that never moves. |
| `bolt.glb` | Remington 700 bolt with its handle. Lifts (turns about the bore) then slides back. Pivot (origin) on the bore axis. |
| `mag.glb` | Box magazine. |
| `trigger.glb` | Optional. Pivot (origin) at the trigger pin. |
| `mag_extended.glb` | Optional. The extended magazine, placed like `mag`. |

See `assets/models/README.md` for how to export them so they line up.
