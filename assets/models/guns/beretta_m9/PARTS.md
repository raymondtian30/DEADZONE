# Beretta M9: model parts

One `.glb` (or `.gltf`) per part, named as below. Parts marked optional can be left out.

| File | What it is |
|---|---|
| `frame.glb` | Frame, grip and the barrel seen in the open-top slide. |
| `slide.glb` | Slide with sights. Kicks back when firing. |
| `mag.glb` | Magazine. Drops out down the grip on reload. |
| `mag_extended.glb` | Optional. The extended magazine. |
| `hammer.glb` | Optional. Turns about `hammer_y` / `hammer_z` in `align.txt` (metres). |
| `trigger.glb` | Optional. |

**Handgun frame:** handgun files are used as they are, in the game's pistol frame: metres, +Y up, +Z toward the muzzle, +X the gun's left, bore 9 mm up, slide back face at z = -0.044, the grip axis leaning back 14 degrees from (y -0.0219, z -0.023), front sight tip at y = 0.047 (pistols) or 0.036 (revolver). `tools/modelgen/assets/guns/_pistol.py` has the grip outline.

See `assets/models/README.md` for axes, units, `align.txt` keys and how parts line up. The files here are made by
`tools/modelgen/assets/guns/beretta_m9.py` (run `tools/modelgen/run.sh beretta_m9`); to use a file of your own, put it in place
of the generated one (two files for the same part are drawn together).
