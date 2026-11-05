# Glock 18: model parts

One `.glb` (or `.gltf`) per part, named as below. Parts marked optional can be left out.

| File | What it is |
|---|---|
| `frame.glb` | Polymer frame with rail and grip. |
| `slide.glb` | Slide with sights, compensator cuts and selector. Kicks back when firing. |
| `mag.glb` | 33-round magazine below the grip. Drops out down the grip. |
| `mag_extended.glb` | Optional. Longer magazine. |
| `trigger.glb` | Optional. |

**Handgun frame:** handgun files are used as they are, in the game's pistol frame: metres, +Y up, +Z toward the muzzle, +X the gun's left, bore 9 mm up, slide back face at z = -0.044, the grip axis leaning back 14 degrees from (y -0.0219, z -0.023), front sight tip at y = 0.047 (pistols) or 0.036 (revolver). `tools/modelgen/assets/guns/_pistol.py` has the grip outline.

See `assets/models/README.md` for axes, units, `align.txt` keys and how parts line up. The files here are made by
`tools/modelgen/assets/guns/glock18.py` (run `tools/modelgen/run.sh glock18`); to use a file of your own, put it in place
of the generated one (two files for the same part are drawn together).
