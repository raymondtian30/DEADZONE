# M24 SWS: model parts

One `.glb` (or `.gltf`) per part, named as below. Parts marked optional can be left out.

| File | What it is |
|---|---|
| `body.glb` | Action, scope rail, barrel, stock, folded bipod. The scope is drawn by the game on the rail. |
| `bolt.glb` | Bolt shroud and handle. Slides back on reload and when cycling. |
| `mag.glb` | Five-round box magazine. |
| `mag_extended.glb` | Optional. Ten-round magazine. |
| `trigger.glb` | Optional. Lines the gun up lengthwise. |

See `assets/models/README.md` for axes, units, `align.txt` keys and how parts line up. The files here are made by
`tools/modelgen/assets/guns/m24.py` (run `tools/modelgen/run.sh m24`); to use a file of your own, put it in place
of the generated one (two files for the same part are drawn together).
