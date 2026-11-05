# Gun models

**Every model here is generated** by the Python scripts in `tools/modelgen/` (see its README): guns, attachments,
melee weapons (`melee/`) and grenades (`grenades/`). Run `tools/modelgen/run.sh` to rebuild them all, or
`tools/modelgen/run.sh <name>` for one. The rest of this page is the file format the game reads, for anyone adding
files by hand.

Each gun has its own folder under `guns/`, named after the real gun it is, with a `PARTS.md` that lists the files
it needs: `m4a1`, `ak74`, `mp5a3`, `remington870`, `m24` (M24 SWS), `m249`, `beretta_m9`, `sw686` (S&W 686) and
`glock18`. A gun with no files keeps its built-in model. Attachments are under `attachments/` (their own README).

- **Long-gun parts:** `body`, `mag`, `mag_extended` (drawn when the extended magazine is fitted), `charging_handle`
  (or `bolt`, `bolt_carrier`, `slide`: racks on reload, kicks on each shot), `pump` (moves with the shotgun pump),
  `muzzle` (the gun's own flash hider or brake, taken off when another device or a suppressor goes on; a fitted device
  starts where it started) and `trigger`.
- **Handguns** (`beretta_m9`, `glock18`, `sw686`) are made in the game's pistol frame and used without any scaling or
  lining up: `frame`, `slide`, `mag`, `mag_extended`, `hammer` (pivot from `align.txt` `hammer_y` / `hammer_z`),
  `trigger`, and for the revolver `cylinder` (cylinder and crane, swinging out left). The frame is described in each
  handgun's `PARTS.md`.
- **Melee and grenades:** one file per folder, `melee/<knife|machete|crowbar|tomahawk>/` (built in the knife's frame:
  metres, +Z along the blade, +Y the spine, the grip from z = -0.09 to 0) and `grenades/<frag|flashbang|decoy>/`
  (centred on the origin, +Y up). They replace the built-in melee model and the 2D grenade sprite.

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
- **Rails and mounts** (`align.txt`, in the turned file's units): `rail_z0` / `rail_z1` (where the handguard rails
  start and end along the bore), `rail_side` and `rail_under` (distance of the side rail faces from the bore, and the
  under rail face, negative), `rail_top` (top of the optic mount above the bore, when sights stand taller over the
  action). Lasers, lights and foregrips slide along these rails; without them the built-in rail positions are used.
- **Size:** about 2,000 to 10,000 triangles for the whole gun. Heavier files still work: the body is cut down to
  12,000 triangles and each other part to 3,000 when read (a 60 MB file takes about a second, in the background).
  Faces in a CAD program's default light grey take the part's colour. Colours come from the materials' base colour;
  textures are not used yet (the generated files carry UVs and a small texture each, for other engines).
- **Licence:** keep a note of where each model came from and its licence (CC-BY needs a credit) in
  `assets/models/CREDITS.md`.
