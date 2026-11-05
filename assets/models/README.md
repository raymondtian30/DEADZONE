# Gun models

Each gun has its own folder under `guns/`, named after the real gun it is, with a `PARTS.md` that lists the files
it needs: `m4a1`, `ak74`, `mp5a3`, `remington870`, `m24` (M24 SWS), `m249`, `beretta_m9`, `sw686` (S&W 686) and
`glock18`. A gun with no files keeps its built-in model. Attachments are under `attachments/` (their own README).

## Exporting

- **One file per moving part**, named as in that gun's `PARTS.md`. Everything that never moves goes in `body`
  (or `frame` for handguns).
- **Line the parts up.** Best: keep every part where it sits on the assembled gun and export each one on its own
  (Blender: File > Export > glTF 2.0, tick *Limit to: Selected Objects*, keep *Apply Transform*). They then fit
  together without any extra work.
- **If you centre each part at the origin instead**, add a `parts.txt` to the folder giving where each part's origin
  sits on the body, in metres:

  ```
  # part             x      y       z
  mag                0.0   -0.06    0.04
  charging_handle    0.0    0.03   -0.10
  ```

- **Pivots:** a part that turns (trigger, hammer, cylinder, crane, feed cover, sniper bolt) should have its
  origin at the point it turns about. Parts that only slide (magazine, charging handle, slide, pump) can have
  it anywhere.
- **Axes and units:** metres, +Y up, muzzle toward +Z, bore along the Z axis. Units are worked out from the length.
  If the bore runs along another axis, put an `align.txt` in the gun's folder with `rotate_x`, `rotate_y` and/or
  `rotate_z` in degrees (one `key value` per line, no comments), e.g. `rotate_y -90` for a muzzle toward +X.
- **Parts must line up with the body.** A part file that is not on the body (exported from its own part studio
  rather than from the assembly) is left out, with a note on the console.
- **Size:** about 2,000 to 10,000 triangles for the whole gun. Heavier files still work: the body is cut down to
  12,000 triangles and each other part to 3,000 when read (a 60 MB file takes about a second, in the background).
  Faces in a CAD program's default light grey take the part's colour. Colours come from the materials' base colour;
  textures are not used yet.
- **Licence:** keep a note of where each model came from and its licence (CC-BY needs a credit) in
  `assets/models/CREDITS.md`.
