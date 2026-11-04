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
- **Axes and units:** metres, +Y up, muzzle toward +Z, bore along the Z axis. If yours differ (Onshape often
  exports millimetres), say so and it will be scaled or turned on loading.
- **Size:** about 2,000 to 10,000 triangles for the whole gun. Colours come from the materials' base colour;
  textures are not used yet.
- **Licence:** keep a note of where each model came from and its licence (CC-BY needs a credit) in
  `assets/models/CREDITS.md`.
