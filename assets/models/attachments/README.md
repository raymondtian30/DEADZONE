# Attachment models

One folder per attachment, each with a `PARTS.md` saying where its origin goes. Put one file per attachment in its
folder (any name ending in the folder's name works, e.g. `scope_6x.glb` or `my-scope_6x.gltf`). An attachment with
no file keeps its built-in model. The game does not read these yet: the loader for attachments still has to be
written (guns already load from `assets/models/guns/<gun>/`).

| Folder | Group | Where the origin goes |
|---|---|---|
| `red_dot`, `holo`, `acog`, `scope_4x`, `scope_6x`, `scope_8x` | optics | bottom of the mount, centred, mount middle at z = 0 |
| `compensator`, `flash_hider`, `muzzle_brake`, `suppressor` | muzzle | on the bore axis at the back end |
| `vertical_grip`, `angled_grip`, `bipod` | under the handguard | top of the clamp, centred, clamp middle at z = 0 |
| `laser`, `flashlight` | handguard side rails | bottom of the clamp as if on top of a rail; the game turns it to the side or bottom |

- **Axes:** +Y up, front toward +Z (the glTF default).
- **Units:** metres, centimetres, millimetres or inches are all fine: the game picks the one that gives the part a
  sensible size. If it guesses wrong, put `scale_cm <number>` (centimetres per model unit) in an `align.txt` next to
  the file.
- **One piece:** attachments do not need moving parts. The bipod should be modelled folded.
- **Extended magazines** belong to each gun: put `mag_extended` in that gun's folder (`assets/models/guns/ak74/` etc.).
- **Size:** keep each attachment under about 3,000 triangles.
- **Credits:** add where each file came from to `assets/models/CREDITS.md`.
