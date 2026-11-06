# Model generator (no Blender)

Every 3D model the game draws from files (guns, attachments, melee weapons, grenades) is built here by a Python
script. Scripts describe the part with solid modelling (build123d on OpenCascade: extrude, revolve, loft, fillet,
chamfer, boolean cuts), and the pipeline turns it into game-ready binary glTF (`.glb`) in `assets/models/`.

```
tools/modelgen/run.sh                  # build every model
tools/modelgen/run.sh m4a1 acog        # only these scripts
tools/modelgen/run.sh guns             # one group: guns, attachments, melee, grenades, vehicles
tools/modelgen/run.sh --list           # what exists
```

The first run installs what it needs: `uv` (Homebrew, or its installer), then a Python 3.12 environment in
`tools/modelgen/.venv` with the packages pinned in `requirements.txt` (build123d, trimesh, numpy, fast-simplification,
xatlas, Pillow, scipy). Nothing else on the machine changes. The game does not need any of this to build or run: the
generated `.glb` files are committed.

## What the pipeline does (`mg/asset.py`)

1. Each part's solids are tessellated per material. CAD faces keep their own vertices, so creases stay sharp and
   curved faces stay smooth.
2. If a part is over its triangle budget, the tessellation is coarsened (up to 8 times); if still over, the part is
   simplified with fast-simplification and its creases are split again.
3. Each material's mesh is UV-unwrapped with xatlas and given a small tileable texture baked with numpy (brushed metal,
   anodizing, stipple, wood grain), near white so the base colour sets the colour.
4. The modelling frame (mm, +X forward, +Y left, +Z up) is turned into the game's glTF axes (metres, +Z forward,
   +Y up, +X left) and written as one `.glb` per part, with an `align.txt` when the script sets one, and a
   `_generated.json` with the triangle counts.
5. Old `.glb` / `.gltf` / `.bin` files in the output folder are removed first, so stale parts never mix in.

The game reads base colours, not textures, today. The UVs and textures are there for other engines and for later.

## Budgets

The viewmodel is drawn in software every frame, so models stay light: a gun body about 3,000 to 9,000 triangles,
moving parts 300 to 1,500, attachments up to 3,000. The game cuts anything heavier down when it reads it (12,000 for
a gun body, 3,000 for other parts).

## Adding or changing a model

1. Copy the closest script in `assets/<group>/` and edit it. Helpers: `mg/shapes.py` (box, slab from a side profile,
   slab_yz from a cross-section, lathe for turned parts, cyl, frustum, loft_x, picatinny rail, rounded/bevel edges,
   union/cut) and `mg/gunbits.py` (curved box magazines, flash hiders, AK brake, folded bipod, sling swivel).
   Materials are in `MATERIALS` in `mg/asset.py`.
2. Keep the frame each group uses: long guns have the bore on the X axis and the trigger at x = 0; handguns use the
   built-in pistol frame (`assets/guns/_pistol.py`); optics have the mount bottom at z = 0; muzzle devices start at
   x = 0 on the bore; melee weapons hold at the grip from x = -90 to 0; grenades are centred on the origin.
3. Set `a.align` for anything the game cannot work out (`sight_y`, rail keys, hammer pivot: see
   `assets/models/README.md`).
4. Run `tools/modelgen/run.sh <name>`, then look at it with the game's own renderer: `make gunview && build/gunview
   out_dir --bare <weapon ids>` (add `--fit optic,muzzle,grip,mag,laser,rail,light` for attachments), or in the game
   with `build/fpsgame --screenshot out.png ...` (`--melee K`, `--grenade --utils A B`, `--menu --tab 1`).
5. `make test` checks every gun, attachment, melee weapon and grenade has a model within budget and that the moving
   parts move.

A new kind of item (a new gun, say) also needs its folder name in the game code: `modelFolder` in
`src/gfx/GunModels.cpp` for guns, `attachmodel::folder` in `src/gfx/AttachModels.cpp` for attachments.

## Why not AI text-to-3D or Blender

Free text-to-3D models (TRELLIS, Hunyuan3D and the like) need an NVIDIA GPU with 16 GB or more and give one fused,
lumpy mesh with poor UVs and no separate moving parts, which a gun with a magazine, slide and bolt cannot use. Scripts
give exact real-world dimensions, clean hard-surface shapes, named parts with the right pivots, and the same result
every run.
