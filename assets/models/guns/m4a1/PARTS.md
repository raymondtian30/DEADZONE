# M4A1 carbine: model parts

One `.glb` (or `.gltf`) per part, named as below. Parts marked optional can be left out.

| File | What it is |
|---|---|
| `body.glb` | Receiver, stock, barrel, handguard, rails, front sight: everything that never moves. |
| `mag.glb` | 30-round magazine. Drops out of the bottom and a new one goes in on reload. |
| `mag_extended.glb` | Optional. Drawn instead of `mag` when the extended magazine is fitted. |
| `charging_handle.glb` | T-handle at the back of the upper. Racks back at the end of a reload and kicks with each shot. |
| `muzzle.glb` | Optional. The gun's own flash hider; taken off when another muzzle device or the suppressor is fitted. |
| `trigger.glb` | Optional. Lines the gun up lengthwise: the trigger goes where the hand is. |

See `assets/models/README.md` for axes, units, `align.txt` keys and how parts line up. The files here are made by
`tools/modelgen/assets/guns/m4a1.py` (run `tools/modelgen/run.sh m4a1`); to use a file of your own, put it in place
of the generated one (two files for the same part are drawn together).
