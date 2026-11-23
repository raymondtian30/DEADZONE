# V08 · The review tools on OGRE

The three offline review tools render with the legacy CPU code (`gfx/Raster3D`, the CPU raycaster and a CPU copy of
the lens shader). Each now has an OGRE port in `build/fpsgame-ogre` that takes the same arguments and writes the same
files. The legacy tools are unchanged in output and keep working until V15.

| Legacy tool | OGRE port | Shared set-up |
| --- | --- | --- |
| `build/gunview DIR [options] [ids]` | `build/fpsgame-ogre --gunview DIR [options] [ids]` | `gfx/GunViews.h`: arguments, views, poses, file names, background, crosshair, muzzle marker |
| `build/soldierview [OUT.png [YAW]]` | `build/fpsgame-ogre --soldierview [OUT.png [YAW]]` | `game/SoldierSheet.h`: the 8 x 5 poses, look, layout, ground lines |
| `build/lensview OUT.png [options]` | `build/fpsgame-ogre --lensview OUT.png [options]` | `game/LensPreview.h`: the lens and injury options and the lens parameters they make |

`tools/gunview.cpp` and `tools/soldierview.cpp` now take their set-up from the shared headers. Their output is
byte-identical to before the change (6 gun views and the soldier sheet compared with `cmp`, and the printed lines).

## V08a · The ports

`src/platform/ogre/Viewers.mm` holds the gun and soldier viewers; `main.mm` dispatches the three modes.

- **Gun viewer.** Each view is drawn with the game's held-item path (`OgreWorld::setHeldItem`, the viewmodel camera,
  the legacy viewmodel light) over an empty world, read back, and composited: every frame pixel the gun covers keeps
  OGRE's colour, the rest take the tool's background, box-filtered from the 2x Retina frame to 1200 x 800. Then the
  shared crosshair and muzzle marker. Unlike the legacy tool it creates the output directory.
- **Soldier viewer.** Each of the 40 cells is one frame of a single GPU-skinned soldier (`soldiergpu::actor`, with
  the rifle as the dynamic attachment the game sends) seen along +x from the feet's height, three model units away
  at the tool's focal length, lit like the tool (ambient 0.5, the key light from the left, above and in front);
  the cell is cropped and composited onto the sheet.
- **Lens viewer.** Runs the game on OGRE with lensview's game options (its defaults first: layout 3, seed 7,
  30 frames, no enemies or traffic, fixed step) and draws the frame through the Metal lens with the parameters
  `lenspreview::params` builds from `--lens --health --hit --dmg --pulse --age --sweat --ads --nvg` (as
  `Game::lensParams` does), then box-filters it to `--scale`. It prints the tool's status line. `--in` is refused:
  the port draws the real GPU frame, which `--in` stood in for.
- `tools/build_ogre.sh` compiles `Viewers.mm`; the E07 read-back audit test allows it (a viewer reads its frames).

## V08b · Gun viewer verified

All 30 weapons, hip / aimed / side (90 pictures), both tools: the printed lines (file, polygon count, muzzle screen
point) are identical. Gun outline against the background, OGRE vs legacy: intersection over union 0.983–1.000
(median 1.000; lowest `gun_3_ads` 0.983, `gun_10_side` 0.990); mean brightness of the gun's pixels within 0.15
levels. [Side by side](V08-gunview.jpg) (M4 hip, aimed, side; legacy left). Difference: OGRE lights each corner of a
face, not each pixel, so the legacy raster's surface grain and per-pixel highlights are missing (the known C06 limit).

## V08c · Soldier viewer verified

Same sheet layout, poses, facing (yaw 1.5708 walks to the right), ground line and scale: feet on the ground line in
every cell and the figure 205 px tall against legacy's 195–200 px. [Side by side](V08-soldierview.jpg) (top two rows
legacy, bottom two OGRE). The figure is OGRE's GPU-skinned body as the game draws it, not the CPU model: slimmer,
with region colours instead of the CPU model's camouflage blotches and face, so outline overlap per cell is
0.39–0.73 (row means 0.68 walk, 0.43–0.49 running, 0.67 standing). The sheet shows what OGRE renders, which is what
the tool is for once legacy is gone.

## V08d · Lens viewer verified

`--outside --health 40 --hit 90 --sweat 4` and `--time 2 --nvg 1` on both: both print `wrote … (lens 2, health 40,
20 drops)` / `(… health 100, 0 drops)`; the OGRE frames show the blood drops on the right and sweat at the top,
the hurt desaturation, and the night-vision tube. [Side by side](V08-lensview.jpg) (legacy left). The scenes differ
by design: the legacy tool's frame is the CPU raycaster's (its doc says so), OGRE's is the game's GPU frame with the
held gun.
