# M249: model parts

One `.glb` (or `.gltf`) per part, named as below. Parts marked optional can be left out.

| File | What it is |
|---|---|
| `body.glb` | Receiver, feed cover with rail, stock, barrel, carry handle, handguard, folded bipod. |
| `mag.glb` | 200-round box under the receiver. Swapped on reload. |
| `mag_extended.glb` | Optional. The larger box. |
| `charging_handle.glb` | Right side. Racks on reload. |
| `muzzle.glb` | Optional. Flash hider; taken off when another device or the suppressor is fitted. |
| `trigger.glb` | Optional. Lines the gun up lengthwise. |

See `assets/models/README.md` for axes, units, `align.txt` keys and how parts line up. The files here are made by
`tools/modelgen/assets/guns/m249.py` (run `tools/modelgen/run.sh m249`); to use a file of your own, put it in place
of the generated one (two files for the same part are drawn together).
