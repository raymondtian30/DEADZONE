# A03 · CLI and screenshot compatibility checklist

Source baseline `2f3ac25`. These are the interfaces a replacement renderer or viewer must preserve. The boxes are for future runtime parity checks. A03 verified their coverage against the four argument parsers.

## fpsgame

Run `build/fpsgame` to open the interactive menu. Adding a screenshot path selects scripted mode, uses an isolated profile and settings, and starts in play by default. A game screenshot requires a working display. [Parser and frame loop](../../src/main.cpp)

- [ ] `--screenshot PATH`, `--frames N`, `--perf` — export the final frame and print the path, frame count and mean CPU update/render time. Default 120 frames, minimum 1. Performance mode reports per-section timings and skips 30 warm-up frames only for runs longer than 60 frames. Verify the exported image as well as stdout: the game can print an export failure and still exit zero.
- [ ] `--layout N`, `--seed N` — choose the map and decimal seed. Layouts 0–8 are compound, warehouse, office, town, harbor, estate, refinery, border and complex.
- [ ] `--time N`, `--weather N`, `--classic` — day/dusk/night (0–2), clear/rain/storm/fog (0–3), and the classic CPU renderer.
- [ ] `--menu`, `--tab N`, `--rail-menu SPOT` — capture the menu, select map/loadout/character/gunsmith (0–3), or preview a rail menu. Pair the preview with menu tab 3. It uses the weapon supplied to the attachment option or weapon 0.
- [ ] `--settings`, `--pack` — select the settings or backpack screen. Backpack takes precedence when both are supplied.
- [ ] `--stairs`, `--floor`, `--outside`, `--car`, `--truck`, `--center` — position the camera by the first staircase, on its destination floor, outside a storey building, by traffic, by the field truck, or in the map center. Use a layout containing the feature under test.
- [ ] `--pos X Y`, `--yaw RAD`, `--pitch RAD`, `--frame-enemy` — set map position, heading, elevation or face the nearest enemy. Explicit position is applied after the preset locations. Explicit yaw is applied after enemy framing.
- [ ] `--third-person`, `--orbit RAD`, `--crouch`, `--air H` — switch camera, set its third-person orbit, crouch or hold an airborne height during scripted play.
- [ ] `--darken`, `--shatter` — break every other light or window pane.
- [ ] `--primary ID`, `--secondary ID`, `--weapon SLOT` — change the loadout weapon IDs or select the held slot (0 primary, 1 secondary).
- [ ] `--utils A B`, `--throw`, `--grenade`, `--smoke D` — select two utility types (0 frag, 1 flash, 2 decoy, 3 smoke), throw the selected utility, drop a live grenade, or place spread smoke D units ahead (0 at the player).
- [ ] `--fit-suppressor`, `--attach W A B C D E F` — fit a compatible primary suppressor or supply a weapon ID plus **six** part IDs (optic, muzzle, grip, magazine, laser, rail). Use 0 for an empty slot. Supply all seven numeric arguments: the current guard checks for six, but the parser consumes seven.
- [ ] `--skin ID`, `--mount OPTIC_CM LASER_CM SIDE` — apply the finish and mount positions to the specified attachment weapon. Laser sides include 0 right, 1 left and 3 under.
- [ ] `--uniform ID`, `--helmet ID`, `--gloves ID`, `--nvg ID`, `--money N` — override the profile's cosmetics, night-vision equipment and funds.
- [ ] `--nvg-on`, `--lens N` — toggle night vision at startup and select lens effects (0 off, 1 subtle, 2 full).
- [ ] `--holster`, `--aim`, `--fire` — holster the weapon, hold aim during scripted play, or hold fire for the final three frames.
- [ ] `--reload F`, `--inspect F`, `--melee K`, `--melee-ready` — stage reload or inspection at progress 0–1, swing melee weapon K, or equip melee. A two-frame capture preserves the staged reload/inspection pose.
- [ ] `--kill`, `--blast`, `--heli` — down the nearest enemy, stage a blast, or stage the reinforcement helicopter.

## gunview

- [ ] `build/gunview [OUT_DIR [options] [WEAPON_ID ...]]` — the first argument is always the output directory (default current directory). With no IDs the viewer iterates all weapons. Check `gun_<id>_hip.png`, `_ads.png` and `_side.png` and the per-image diagnostics. [Gun viewer](../../tools/gunview.cpp)
- [ ] `--bare`, `--can`, `--reload F` — omit hands and add top/back views, fit a suppressor, or render reload progress (0–1). Reload filenames append `_rl<int(F*100)>` before the extension.
- [ ] `--fit CSV`, `--slide SLOT SIDE CM` — pass comma-separated part IDs in optic, muzzle, grip, magazine, laser, rail, light, magnifier, mount order. Slide a laser (4), light (6) or grip (2). Side selects the mount face for laser/light.

## soldierview

- [ ] `build/soldierview [OUT.png [YAW_RAD]]` — positional arguments only. Defaults to `soldiers.png` and yaw 1.5708. Check the printed path and 1440 × 1250 animation sheet with eight columns and five pose rows. [Soldier viewer](../../tools/soldierview.cpp)

## lensview

- [ ] `build/lensview OUT.png [options]` — required output path. Check the exported image, status line and exit status. Missing output, unknown options, unreadable input and export failure return 1. [Lens viewer](../../tools/lensview.cpp)
- [ ] `--in FILE`, `--scale S` — use an existing image as the base and resize it to the game dimensions multiplied by S (default 1). The generated scene path uses the game dimensions directly.
- [ ] `--layout N`, `--seed N`, `--time N`, `--weather N`, `--outside`, `--center`, `--yaw RAD`, `--pitch RAD`, `--frames N` — configure the generated CPU scene. Defaults include layout 3, seed 7 and 30 updates at 1/60 second.
- [ ] `--lens N`, `--ads F`, `--nvg N` — lens intensity (0–2, default 2), aim fraction (0–1), and night vision (0 off, 1 green, 2 white).
- [ ] `--health H`, `--hit DEG`, `--dmg D`, `--pulse P` — health (default 100), repeatable hit bearings in degrees, damage per hit (default 25) and hurt pulse (0–1, otherwise derived from hits and age).
- [ ] `--age SEC`, `--sweat N` — age the drops (default 0.6 seconds) and add sweat beads (default 0).
