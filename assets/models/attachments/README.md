# Attachment models

One folder per attachment, each with a `PARTS.md` saying where its origin goes. Put one file per attachment in its
folder (`.gltf` or `.glb`, any name; with several, the first by name is used). An attachment with no file keeps its
built-in model. The game reads them once at start-up (in the background), cuts each down to at most 3,000 triangles
and places it by the table below (`src/gfx/AttachModels.cpp`).

| Folder | Group | Where the origin goes |
|---|---|---|
| `red_dot`, `holo`, `acog`, `scope_4x`, `scope_6x`, `scope_8x` | optics | bottom of the mount, centred, mount middle at z = 0 |
| `compensator`, `flash_hider`, `muzzle_brake`, `suppressor` | muzzle | on the bore axis at the back end |
| `vertical_grip`, `angled_grip`, `bipod` | under the handguard | top of the clamp, centred, clamp middle at z = 0 |
| `laser`, `flashlight` | handguard side rails | bottom of the clamp as if on top of a rail; the game turns it to the side or bottom |

- **Axes:** +Y up, front toward +Z (the glTF default). A file made another way round gets an `align.txt` with
  `rotate_x`, `rotate_y`, `rotate_z` (degrees, applied in that order to the file's axes). `acog` and `suppressor`
  use `rotate_y 180`; `laser` (the AN/PEQ-15, made with its lenses toward +Y and its rail clamp toward +Z) uses
  `rotate_x -90`.
- **Units:** metres, centimetres, millimetres or inches are all fine: the game picks the one that gives the part a
  sensible size. If it guesses wrong, put `scale_cm <number>` (centimetres per model unit) in an `align.txt` next to
  the file.
- **One piece:** attachments do not need moving parts. The bipod should be modelled folded.
- **Extended magazines** belong to each gun: put `mag_extended` in that gun's folder (`assets/models/guns/ak74/` etc.).
- **Size:** any; heavier files are cut down to 3,000 triangles when read (the ACOG file has 970,000 and loads in
  about a second).
- **Credits:** add where each file came from to `assets/models/CREDITS.md`.
