# AK-74: model parts

One `.glb` (or `.gltf`) per part, named as below. Parts marked optional can be left out.

| File | What it is |
|---|---|
| `body.glb` | Receiver, stock, barrel, gas tube, handguards: everything that never moves. |
| `mag.glb` | Curved magazine. Drops out on reload. |
| `mag_extended.glb` | Optional. The 45-round magazine, drawn when the extended magazine is fitted. |
| `charging_handle.glb` | Bolt carrier with its handle (one piece on an AK, right side). Racks on reload and kicks when firing. |
| `muzzle.glb` | Optional. The muzzle brake; taken off when another device or the suppressor is fitted. |
| `trigger.glb` | Optional. Lines the gun up lengthwise. |

See `assets/models/README.md` for axes, units, `align.txt` keys and how parts line up. The files here are made by
`tools/modelgen/assets/guns/ak74.py` (run `tools/modelgen/run.sh ak74`); to use a file of your own, put it in place
of the generated one (two files for the same part are drawn together).
