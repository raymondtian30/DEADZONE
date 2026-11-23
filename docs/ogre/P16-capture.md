# Game capture on Metal

Build both native backends with the P02 environment. The game executables share the parser, initial screen, loadout and scene setup, and scripted frame inputs. A plain Metal screenshot now starts in play and advances 120 frames. Use `--menu` for the map menu. The earlier `--hud PATH` diagnostic still captures the classic **HUD** on Metal at frame 120. The game option `--classic` selects the CPU **world renderer** and executes the sibling legacy game before opening a Metal window.

```sh
make all ogre
build/fpsgame-ogre --screenshot build/town.png --seed 7 --layout 3 --frames 62 --fixed-step --perf
python3 tests/check_ogre_capture.py screens
python3 tests/check_ogre_capture.py camera
python3 tests/check_ogre_capture.py simulation
python3 tests/check_ogre_capture.py readback
```

Use Python with Pillow. Each batch writes its PNGs and logs to `build/p16/`. The 23 scene cases exercise the A03 game flags. The setup test in `build/uitests scripted_capture` checks state before rendering, including the selected floor, weapon, camera, utility stock, NVG, smoke, and held inputs over eight frames. W, E, C and F own the eventual world, effect, character and compositor imagery. This platform test covers their setup calls. The six menu, inventory and settings cases also check distinct images.

The readback batch checks default and minimum frame counts, short and warmed performance reports, and an asymmetric production HUD. Its ammo bars are amber at the lower left, the minimap is at the upper right, and the clear color is RGBA (89,108,121,255). `--hud-recovery` reads frame 119 and deliberately attempts to write under `/dev/null`. The same drawable, workspace and listener object then capture frame 120. Its decoded pixels must equal an independent frame-120 capture. An ordinary export to an invalid path exits 1.

Metal reports main-thread CPU time using the thread CPU clock. Per-frame wall samples include submission and presentation, plus synchronous readback on the final frame. PNG encoding is outside these intervals. The scale samples describe the placeholder drawable relative to the logical viewport. A12 world-performance comparisons belong to the integrated renderer.
