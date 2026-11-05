# Remington 870: model parts

One `.glb` (or `.gltf`) per part, named as below. Parts marked optional can be left out.

| File | What it is |
|---|---|
| `body.glb` | Receiver, stock, barrel with rib and bead, magazine tube. |
| `pump.glb` | Forend with its action bars. Moves back and forward with each pump. |
| `trigger.glb` | Optional. Lines the gun up lengthwise. |

See `assets/models/README.md` for axes, units, `align.txt` keys and how parts line up. The files here are made by
`tools/modelgen/assets/guns/remington870.py` (run `tools/modelgen/run.sh remington870`); to use a file of your own, put it in place
of the generated one (two files for the same part are drawn together).
