# MP5A3: model parts

One `.glb` (or `.gltf`) per part, named as below. Parts marked optional can be left out.

| File | What it is |
|---|---|
| `body.glb` | Receiver, stock, barrel, cocking tube, handguard, sights. |
| `mag.glb` | Curved 9 mm magazine. |
| `mag_extended.glb` | Optional. Longer magazine for the extended-magazine attachment. |
| `charging_handle.glb` | Cocking lever at the front of the tube. Racks on reload. |
| `muzzle.glb` | Optional. Three-lug barrel tip; taken off when a device or the suppressor is fitted. |
| `trigger.glb` | Optional. Lines the gun up lengthwise. |

See `assets/models/README.md` for axes, units, `align.txt` keys and how parts line up. The files here are made by
`tools/modelgen/assets/guns/mp5a3.py` (run `tools/modelgen/run.sh mp5a3`); to use a file of your own, put it in place
of the generated one (two files for the same part are drawn together).
