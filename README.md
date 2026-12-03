# FPS Game

A tactical stealth 3D FPS written in **C++17** with
**OGRE-Next Metal on macOS** and **raylib on Linux**. What you make noise with matters as
much as what you shoot. Enemies hear you through the map, investigate,
radio each other, flank and set ambushes.

## Requirements

- A C++17 compiler (Apple clang, GCC or Clang)
- raylib 5.5+ (tested with 6.2)
  - macOS: `brew install raylib` (linked statically, so the built game runs without Homebrew)
  - Linux: install raylib so that `pkg-config raylib` works

## Build, run, test

```bash
./build.sh      # or: make
./run.sh        # builds if needed, then opens the start menu
make test       # headless test suite (AI, hearing, navigation, audio, maps)
build/fpsgame --unlock-all   # every rank lock open (testing; the profile is not written)
```

### macOS Metal build

Build the pinned OGRE-Next SDK using the [Apple Silicon recipe](docs/ogre/spike-inputs/README.md#command-line-tools-recipe), then install SDL2 and point the game at the SDK:

```bash
brew install sdl2
export OGRE_SOURCE="$HOME/Developer/deadzone-ogre-spike/engine"
export OGRE_BUILD="$HOME/Developer/deadzone-ogre-spike/metal-ninja"
make -j10 ogre
./run.sh
```

With the SDK configured, the launcher defaults to Metal. An interactive launch of `build/fpsgame` also selects Metal when `fpsgame-ogre` is beside it. For a scripted capture, start the desired executable with `--screenshot out.png`. To select a renderer explicitly, put `--renderer ogre` or `--renderer legacy` first. Linux uses the legacy renderer. The web build has been retired.

Run `make -j10 ogre-package` to stage `build/package/DEADZONE.app` with the engine, Metal plugin, SDL and assets. The app runs without the SDK. The legacy and classic options require the development build. [Package verification](docs/ogre/V12-macos-package.md)

The Metal review tools save images and exit:

```bash
build/fpsgame-ogre --gunview build/guns 0
build/fpsgame-ogre --soldierview build/soldiers.png
build/fpsgame-ogre --lensview build/lens.png --outside --health 40
```

The game opens on a start menu with four tabs (Tab or 1 / 2 / 3 / 4):

- **Map:** pick one of nine layouts (five standard, four large, all in one scrolling strip: mouse wheel, left/right arrows or drag the scrollbar), a time of day (day, dusk, night) and a weather (clear, rain, storm, fog), or leave any of them on Random. The map behind the menu is the one you play: it is built about a quarter of a second after you stop browsing, a new time or weather relights that same map, and DEPLOY starts the mission on it straight away (a Random map or sky is rolled once, when it is built). A short LOADING panel shows while a map is being built.
- **Loadout:** choose a primary, a secondary, how many of each utility to bring (as many as you like: the first three ride on your belt, every one after that takes a backpack slot), plus a backpack with spare magazines, ammo boxes and medkits. Every weapon row and the centre panel show the same shaded 3D gun model as the Gunsmith, with the parts you fitted. Each weapon shows stat bars, magazine, rate of fire and whether it takes a suppressor. A badge beside the PRIMARY and SECONDARY headings reports what the Gunsmith put on the muzzle of the chosen gun: SUPPRESSOR FITTED, NO CAN FITTED, or NO SUPPRESSOR for a gun that cannot take one.
- **Character:** pick a uniform, buy and wear helmets, and buy night-vision goggles.
- **Gunsmith:** buy attachments and scopes and fit them to any gun (see below). The gun lists in the Loadout and the Gunsmith scroll with the mouse wheel when there are more guns than fit (a slim gold bar beside each list shows where you are; the YOUR KIT summary sits under the middle panel, clear of the lists) (Up / Down in the Gunsmith keeps the picked gun in view).

Press **Deploy** to start. **Esc** in game opens the pause menu (resume / restart map / change loadout / settings / main menu / quit). Restart, loadout, main menu and quit ask "are you sure?" first (CANCEL is focused, Esc cancels). On the start menu Esc and QUIT ask before closing the game, and Enter / Space deploy only from the map and loadout tabs.

Screenshot and testing flags skip the menu:

| Flag | Effect |
|---|---|
| `--screenshot out.png [--frames N]` | Render N frames without input, save the last one, print CPU time per frame, exit |
| `--layout N` | 0 compound, 1 warehouse, 2 office, 3 town, 4 harbor, 5 estate, 6 refinery, 7 border, 8 complex |
| `--seed N` | Reproducible map and AI randomness: the same seed plays out the same with or without sound, and with gore on or off |
| `--pause` | Open on the pause menu over the game (with `--perf`: what a paused frame costs) |
| `--loading` | The start menu with the LOADING panel over it |
| `--yaw RAD`, `--frame-enemy`, `--fit-suppressor`, `--outside`, `--menu` | Camera / scene setup for screenshots |
| `--classic` | Draw the world with the old CPU raycaster instead of the 3D renderer |

## Controls

The held weapon dips with each footfall and sways side to side over two steps.

Base forward speeds are 160 world units per second walking, 280 sprinting and 80 crouched. Equipment weight and weapon handling modify these speeds.

Fast mouse flicks retain the full distance travelled, including on long frames.

(With Settings > HUD on CLASSIC, a hint line along the bottom of the screen follows your rebinds.)

Every key and mouse button below can be rebound in Settings > KEYBINDS (click a row, press the new key; Backspace restores one default). These are the defaults.

| Key | Action |
|---|---|
| WASD / mouse | Move / look (strafing is 85% and backpedalling 65% of forward speed, blended on diagonals) |
| Left mouse | Fire (with a gun in hand). With a utility in hand: **hold** to aim (the arc shows after a moment), **release** to throw. With a medkit in hand: click to use it |
| Right mouse | Aim down sights (hold) |
| B | Aim down sights (toggle): press once to look through the scope or sights, again to lower the gun |
| T | Check ammo: the gun comes round and the support hand slides the magazine part way out. Brass shows behind its witness holes down to where the rounds end, with the top round at the lips (or the bare orange follower when empty). A revolver shows its cylinder face, a shotgun the shells you can feel. Then you glance down at your rig: a pouch per spare magazine (a magazine top where it is full), your grenades and medkits. About 2.4 s; firing, aiming, a reload or a swap ends it. In HUD REALISTIC it also says a word for the magazine in the gun (FULL, NEARLY FULL, ABOUT HALF, LOW, LAST ROUNDS, EMPTY) and for the spare magazines with rounds in them (NO SPARES, ONE SPARE, A FEW SPARES, PLENTY OF SPARES), never a number; in HUD CLASSIC it says the exact counts. The words are in [src/core/MagWords.h](src/core/MagWords.h) |
| O | Hands up (shout): a 72 dB shout. Soldiers in front of you, in sight and within about 9 m, may drop their guns and kneel with their hands up; the lower his morale, the nearer, and the more he is flashed, alone or unaware, the likelier. The rest hear it. 3 s cooldown. Then **hold F** beside him (about 1.6 s) to restrain him |
| H | Inspect gun: the gun is brought up and turned to show both sides (about 4 s). Firing, aiming, reloading, a swap, a swing or sprinting ends it; H again puts it back |
| Shift / C | Sprint (loud; only while moving forward: W, W+A or W+D; S or sideways alone walks; holding aim ends the sprint and you walk aimed, letting go of aim with Shift still held sprints again; sprinting drops the B aim toggle) / crouch (quiet, lowers your eye so cover and walls tower over you, hides behind waist-high cover) |
| Q / E | Lean left / right: the head moves about 40 cm and tilts about 8 degrees. You move a quarter slower fully leaned, and sprinting straightens you up (leaning into a wall stops where the wall is; the view no longer jumps back) |
| Space | Jump (lands on top of low cover up to 0.62 of a wall - crates, barriers, sandbags, car roofs - and you stand there, can crouch, jump again or walk off the edge and drop; taller walls stay solid; no jumping from a crouch). **Jumps commit you:** you push off toward the keys you hold (at least walking pace), and in the air the keys only nudge that, so you cannot turn round mid-jump. Touching down slows you for about a third of a second (longer after a big drop) and you cannot jump again for 0.3 s, so hopping is no faster than running. **Landings have weight:** the eye dips on touchdown (about 0.06 of a wall for a jump, 0.1 at most, more for a higher drop, capped), the gun sinks with it and both ease back in about 0.4 s, your own foot lands on the surface under you (louder and lower for a harder landing, heavier after a fall out of a window), the view nods down a touch (that nod follows the Hit flinch comfort setting; 0% turns it off), and the landing still makes its noise for soldiers. (The dip is the real eye height: for 0.4 s your muzzle sits that much lower too.) Soldiers stay drawn while you stand up there: the prop under you never hides them. Up there, and in mid-jump, aiming down the sights keeps the sight on the crosshair (the gun only dips in the air when fired from the hip) |
| 1 / 2 | Take out the primary / secondary. Pressing the key of the gun already in hand **holsters** it (hands empty); pressing a gun key with empty hands draws that gun. A swap is not instant: the new gun comes up from below and cannot fire or aim until it is up (0.35 s for a pistol, 0.45 an SMG, 0.55 a carbine, 0.6 a shotgun, 0.7 a sniper rifle, 0.8 a light machine gun, 0.85 the M82); hold the trigger while it comes up and it fires as soon as it is ready. The holster key's draw takes the same time. Switching to your pistol is still much faster than reloading |
| 3 | Take out the melee weapon (as picked in the Loadout tab); **click swings** it and it stays out; the key again, or a gun key, puts it away. Z does nothing |
| 4 | Take out the next utility on your belt, cycling through the (up to three) you carry on it; past the last one it puts the utility away. Hold click to aim the throw, release to throw. The back-cycle key is unbound by default (Settings > Keybinds) |
| 5 | Take out a medkit (needs one and less than full health); click to use it, press 5 again to put it away |
| V | Fire mode (the modes your gun allows) |
| R | Reload. A magazine reload commits 84% of the way through (when the new magazine is seated, `bal::RELOAD_COMMIT`): cancelling before that, by swapping, a melee swing, a throw, a medkit or holstering, leaves the old magazine; cancelling after keeps the full one and skips only the rack |
| F | Context key. With a door in front of the crosshair it opens it quietly (**hold** to pick a locked door). Otherwise it picks up something you dropped from the backpack at your feet |
| (damage a door) | A door has **150 hit points**. Every round takes its damage off them (6 M4 rounds, 2 shotgun shells), and so do melee swings and explosions; at zero it bursts off its hinges. Sealed gates cannot be broken |
| J | Laser sight on / off (a laser that is off also drops its hip-fire bonus) |
| Y | Flashlight on / off |
| N | Night vision on / off (if goggles are fitted) |
| G | Backpack screen (pauses the mission): drag an ammo box onto a magazine to load it, drag an item off the pack or right-click it to drop it (see Backpack) |
| Middle mouse (or right mouse with empty hands) | Third person: drag to swing the camera round the soldier (ORBIT CAMERA, rebindable; it no longer also flips the magnifier) |
| Mouse wheel | Next / previous weapon: primary, secondary, melee weapon, then each utility on your belt, round and round. While aiming a variable scope or an LPVO, the wheel changes its power instead. The wheel can be bound to any action in KEYBINDS (WHEEL UP / WHEEL DOWN) |
| M | Map. With the REALISTIC HUD you hold up a rugged handheld GPS and the gun lowers. Its backlit screen shows the map around you, north up: your position as an arrow, walls, doors, stairs, sealed gates in red, the extraction waypoint (an arrow at the screen edge when it is off the map), and the objective on its top line. It knows nothing about the enemy. Firing, aiming or reloading puts it away. With CLASSIC it is the old full-screen map |
| L | Radio: once the last section is clear, call the extraction helicopter (see Stages). It lands on the extraction point after a delay and waits there for a while; you must be at the landing zone when it is down |
| K | Wrist compass: raise or lower your left wrist. The card turns under a fixed lubber line, swinging past a fast turn and settling in about a second. North is red, and the marks glow faintly in the dark or through night vision. North is up the map, as on the GPS. Firing, aiming or reloading lowers it |
| Z (hold) | Under-door mirror: crouch facing a closed door within reach and hold Z. A mirror slides under it (about a second, a bar shows the progress), then each soldier in a 45 degree cone up to about 9 m past the door, in view of the floor-level mirror, is marked with an amber diamond and his distance for four seconds after the mirror last saw him (the marks show in both HUD modes). It is silent, leaves the door shut, and the soldiers never notice it. Low cover blocks the view. Standing up, letting go or turning from the door pulls it back |
| Esc | Pause menu (resume, **restart map**, loadout, settings, main menu). Switching or restarting the map is only done from here (there is no new-map key) |

Door prompts display your current open and kick bindings.

Also bound, but not in the table: **X** kick door (fast, loud, staggers whoever is behind it), **P** first / third-person camera, **0** holster (an extra key; 1 / 2 also toggle it) and **U** load magazines (thumb loose rounds from an ammo box into an empty magazine, see Backpack). **Fire (alt)** is a second fire key that is unbound by default (bind it under Settings > KEYBINDS); unbound actions show as UNBOUND, and Backspace on a row restores its default. **Middle mouse** (FLIP MAGNIFIER) flips a fitted magnifier in and out while aiming. The suppressor has no key: it is a muzzle attachment, bought and fitted in the Gunsmith (below), and the gun deploys wearing it.

**Slot bar.** Along the bottom of the screen a row of small boxes shows what is on each key: **1** primary (with its rounds), **2** secondary, **3** your melee weapon, **4** your utility belt (three little pips show the slots; the one in hand is bright) and **5** medkits. The one in your hands is lit.

**Settings migration.** `~/.fpsgame_settings.txt` carries a `settings_version`. A file from before the current version keeps its sensitivity, volume and comfort options but takes the new default keys (its old bindings used a different action list).

Holding aim during a reload raises the sights once the reload finishes.

## Weapons and utilities

Every weapon's numbers (damage, fire rate, spread, recoil, noise, zoom) are in [src/core/Weapons.h](src/core/Weapons.h). Guns fire at exactly their table rate at any frame rate: the HK416 is 850 rpm and the P90 900 rpm, not both rounded to 720. The time between rounds runs on game time, and a fast gun drawn right after a slow one fires at its own rate. After a burst the muzzle settles part of the way back down and back across, but only by the part of the kick you did not pull against yourself: a burst you held on target stays on target. **The gun has weight.** At rest it drifts very slightly in your hands; turn sharply and it trails the turn, then swings back; step sideways and it tilts toward the step (all calmer down the sights, and the Head and gun bob setting scales the drift). The dark oval that used to sit under every gun is gone. **Sprinting carries the gun low.** At a run the gun drops and cants across the body. Pulling the trigger or aiming ends the sprint, and the gun takes a moment to come up before it fires or reaches the sights: 0.12 s for a pistol, 0.16 for an SMG, 0.2 for a carbine, 0.28 for a marksman rifle, 0.32 for a light machine gun, 0.35 for a bolt-action sniper and 0.4 for the M82. Keep the trigger held and the round goes as soon as the gun is up (let go first, or sprint on, and nothing fires). **Sights come up at the gun's own speed:** from the hip to full aim takes 0.15 s with a pistol, 0.18 with a machine pistol, 0.21 with an SMG, 0.25 with a carbine, 0.27 with an AK, 0.28 with a shotgun, 0.32 with a battle or marksman rifle, 0.40 with a light machine gun, 0.42 with a bolt-action sniper and 0.5 with the M82 (attachments still make it faster or slower), and the gun is lifted to the eye smoothly instead of snapping most of the way at once. **Spread blooms:** each round of a burst widens the next one's cone by 15% of the gun's base spread, up to two and a half times the first shot's cone, and the crosshair opens to show it; rest the trigger for a moment and it closes again in about half a second, so tapping and short bursts are more accurate at range. Single rounds cluster toward the middle of the cone with the odd flier at its edge (shotgun pellets still fill their pattern evenly).

| Primary | Notes |
|---|---|
| M4A1 | Balanced; auto, burst or semi |
| AK-74 | Harder hitting, more recoil |
| MP5A3 | Very fast, light, quieter, accurate on the move |
| Remington 870 (pump shotgun) | 9 pellets, deadly up close, very loud (takes a suppressor) |
| M24 SWS (bolt-action sniper rifle) | 95 damage, heavy zoom, poor from the hip. After every shot you work the bolt: the eye comes off the scope, the handle turns up, comes back (the empty case flies out), goes home and turns down (about 0.9 s, `bal::BOLT_*`); no shot until it is done. A swap or reload cuts the stroke short and it starts again with the rifle back in hand |
| M249 (light machine gun) | 100 rounds, auto only, heavy and loud |
| HK416 (assault rifle) | Piston AR, 850 rounds a minute, long quad rail, flip-up iron sights |
| SCAR-H (battle rifle) | 7.62 NATO, 20 rounds, hits hardest of the rifles, heavy kick |
| G36C (compact rifle) | Short and quick to the shoulder; comes with a red dot |
| AKM (assault rifle) | 7.62x39: harder hitting than the AK-74, climbs more; takes a mount and a handguard rail |
| Steyr AUG (bullpup) | Long barrel in a short gun, most accurate rifle; comes with a red dot, magazine behind the grip |
| MP7A1 (PDW) | 4.6 mm, 950 rounds a minute, tiny; the magazine is in the grip |
| UMP45 (SMG) | .45: slower, hits harder, quiet; 25 rounds |
| P90 (PDW) | 50 rounds in a magazine along the top, ring sight built in |
| KRISS Vector (SMG) | .45 at 1200 rounds a minute, almost no climb; empties fast |
| M110 SASS (marksman rifle) | 7.62 semi-auto with a scope: no bolt to work, 20 rounds |
| SVD Dragunov (marksman rifle) | 7.62x54R semi-auto, PSO scope, 10 rounds, stiff kick |
| Mk 14 EBR (marksman rifle) | M14 in a railed chassis: quickest of the scoped rifles, lower power scope |
| AWM (bolt-action sniper rifle) | .338 Lapua: 120 damage, five rounds, slow bolt, heaviest zoom |
| Barrett M82 (anti-materiel rifle) | .50 BMG semi-auto: 160 damage, huge kick, very loud, slows you down |
| Benelli M1014 (semi-auto shotgun) | 12 gauge as fast as you pull the trigger; loaded shell by shell; top rail |
| Saiga-12 (semi-auto shotgun) | 12 gauge on the AK action with eight-shell box magazines (reloaded like an AK, no pump); takes a mount |
| PKM (machine gun) | 7.62x54R belt-fed, 100-round box, heaviest to carry; takes a mount |
| RPK (light machine gun) | The AK's machine gun: long heavy barrel, 75-round drum; takes a mount |

| Secondary | Notes |
|---|---|
| Beretta M9 | Accurate sidearm |
| S&W 686 (.357 revolver) | 70 damage, six rounds, very loud. Reloads like the real thing: the cylinder swings out on its crane, the ejector punches out the spent cases (live rounds stay in), a round goes into each empty chamber one at a time, and it swings shut. Topping up two rounds is much quicker than six; firing mid-reload stops after the rounds already in, closes the cylinder and then fires |
| Glock 18 (machine pistol) | Fully automatic, 20 rounds |
| Desert Eagle (.50 AE) | 75 damage, seven rounds, brutal kick; its rail takes a red dot (no suppressor) |
| Five-seveN | 5.7x28: twenty light rounds, barely kicks |
| USP45 | .45: harder hitting than the M9, twelve rounds |

Guns and soldiers carry more detail than before: M-LOK slots, a gas tube, pins, release buttons and sling swivels on rifles; a takedown pin, release and lanyard ring on pistols; and on soldiers a radio and antenna, shoulder flag patch, name tape, hydration tube, thigh holster, dump pouch, chin strap, boom microphone and laced boots.

### Gunsmith

Spend your mission money on parts in the **Gunsmith** tab. Pick a gun on the left. There is no parts list: **click a gold dot on the gun** (on a rail, the muzzle or the magazine) and a dropdown lists only what can go there, with its price or OWNED. Picking a part you do not own asks **BUY <PART> FOR $X?** with BUY and CANCEL; nothing is paid until BUY (not enough money is said in red). A part you own goes on at once, on any gun it suits, and each gun remembers what it wears. **Click a fitted part on the gun** (optic, magnifier, laser, light or foregrip; the muzzle or magazine dot for those) for its own dropdown: **REMOVE** it, or pick a **finish** (as made, black, woodland, desert, urban or arctic camo, tan, olive drab). Every finish except "as made" costs **$250**, once per attachment type, and asks before buying. **Press on a fitted part and drag** to move it along its rail: parts snap **notch by notch** (1 cm, like a Picatinny rail), and a part in the way is **pushed along** if it has room (if it has none, nothing moves). The M4A1 and the M24 offer **IRON SIGHTS** (free) in place of the stock red dot or scope, and **STRIP ALL PARTS** puts them back on their iron sights; where a part sits changes the stats a little (optic position changes ADS view and sight speed, a foregrip or laser further forward is slower to aim). The middle shows the gun on the bench with the parts on it and what they change. **Right-drag** turns the gun, **middle-drag** moves it, the **mouse wheel** zooms (about 0.7x to 3x), and **RESET VIEW** puts it back; the drag handles are only shown side-on. Parts take effect when you deploy.

| Slot | Part | Price | Effect |
|---|---|---|---|
| Optic | Red dot | $150 | Quicker to the shoulder, a touch steadier |
| Optic | Holographic | $260 | Wide window, slight magnification, quick |
| Optic | ACOG 2.5x | $420 | Real zoom through a combat scope, slower to raise |
| Optic | 6x scope | $750 | Heavy zoom for rifles (about 2.7x the normal view); drifts like a sniper scope (hold Shift to steady) |
| Optic | 4x scope | $580 | Marksman scope: good reach, light on your feet |
| Optic | 8x scope | $520 | Sniper rifle only: even more zoom, in a short, stubby tube |
| Optic | Micro red dot | $130 | Tiny and light: the fastest sight to raise; a magnifier fits behind it |
| Optic | Reflex sight | $170 | Open reflex sight on a low riser: wide view, very quick; a magnifier fits behind it |
| Optic | 2x prism | $360 | Short prism scope with an etched reticle: a little zoom, light on the gun |
| Optic | 1-6x LPVO | $640 | Variable scope for rifles and machine guns: starts at no zoom, the mouse wheel steps it up to full power (just under the 6x) while aiming |
| Magnifier | 3x magnifier | $340 | Behind a red dot, holo or micro dot; **I** flips it in while aiming (a settings file that still had it on the middle button moves it to I; a key you chose is kept) |
| Muzzle | Compensator | $200 | Much less muzzle climb, slightly louder |
| Muzzle | Flash hider | $160 | Shooting gives you away less |
| Muzzle | Muzzle brake | $240 | Strongest recoil control; loud |
| Muzzle | Triple-port brake | $230 | Strong recoil control; loud and flashy to the sides |
| Muzzle | Linear comp | $190 | Throws the blast forward: less flash seen from the side, a bit less kick |
| Grip | Vertical grip | $180 | Less kick and sway |
| Grip | Angled grip | $180 | Faster to the shoulder |
| Grip | Bipod | $210 | Steadier aim and recoil, a bit heavier |
| Grip | Folding grip | $170 | Less kick, a little quicker than a fixed foregrip |
| Grip | Hand stop | $90 | A little quicker on target, a little less kick |
| Grip | Stubby grip | $150 | Most of a foregrip's control, less weight |
| Magazine | Extended mag | $220 | 50% more rounds, a little slower reload |
| Magazine | Drum magazine | $380 | Twice the rounds (rifles and SMGs), heavy and slow to change; drawn as a real drum under the magazine well |
| Magazine | Polymer magazine | $120 | Lighter: a touch quicker to reload and carry |
| Magazine | Coupled mags | $240 | About 28% quicker reloads |
| Laser | LAM | $260 | A laser and a light in one box: red beam, tighter hip fire |
| Flashlight | High-output light | $190 | A long, very bright weapon light; heavier up front |
| Laser | PEQ-15 | $320 | A laser box with a green beam: steadier hip fire, a little weight up front |
| Mount | Optic mount / handguard rail | $120 / $90 | Give a gun without rails a top rail / side and under rails |
| Laser | Red / green / IR laser | $140 / $210 / $260 | Tighter fire from the hip, with a visible beam and dot (IR only shows through night vision) |
| Flashlight | Flashlight | $120 | A white beam in its own slot (so a laser can go with it), on every gun: lights walls, floor and soldiers in a cone in front of you (a big help at night). Switch it with Y (a laser is switched with J). It also makes you easier to spot (about 40%) |

Procedural cliff faces, earth banks and large outcrops use the rock-soil texture.

Roof gutters stop at the ends of their facade.

**Every building its own.** Each building has a look and a use. The look is one colour of its wall material for the whole shell, upper floor included (seven brick colours from red to buff to whitewashed, seven concretes, seven plasters), never the same as the building generated before it, and different from map to map. The use is one of office, house, shop, clinic, bar, workshop or storehouse (on the OFFICE and COMPLEX maps only office, clinic or storehouse; open-plan halls stay offices). It decides the ground floor: a shop or a bar has a few big rooms (at most four), a workshop or a storehouse big rooms, a house smaller carpeted rooms with a table; a shop has rows of shelves and a counter, a clinic blue floors and beds, a bar a long counter and small tables, a workshop a marked floor with a bench and racking, a storehouse racks and stacked goods. Floors above or below stay offices. **Offices are furnished like places people work in:** desks stand against a wall (or two back to back in the middle of a big room), each with an office chair, some with a steel filing cabinet at one end and a bin at the other; a room has a plant or a copier in a corner and a whiteboard or a clock on a blank stretch of wall (never over a doorway or a window). Desks and filing cabinets are solid like any furniture. The chairs, bins, plants, copiers, whiteboards and clocks are dressing only: they never block you, a soldier, a path, a shot, a throw or a line of sight, so cover and routes are as before. Each room's dressing comes from its own seed, so the same map is always furnished the same way. The dressing is drawn by the 3D renderer only (not the `--classic` raycaster). The rooms are laid out round the staircase, never with a doorway in front of it. Cars, lamp posts, dumpsters, road barriers, sandbags, hedges and containers never stand inside a house, shop, office or other building with rooms (a garage or a warehouse hall can still hold cars and containers).

**Stairs that never block a doorway.** A staircase is only built where it leaves every door and opening 70 units of clear floor on both sides and does not cut the building's floor in two (a building too tight for that gets no stairs). On the floor above or below, the rooms are laid out round the stair hall, so no partition is cut open for the stairwell and no door opens onto its rail; every room on that floor can be walked to from the landing.

**Sights you can see through.** Rear aperture sights are thin ghost rings (SCAR-H, UMP45, MP7, Vector, M1014, MP5), not plates with a pinhole; the PKM's leaf has an open notch; the Remington's comb sits under the sight line. The holo, reflex and micro dot have open, taller windows and the 2x prism is a real see-through scope. Aiming through a fitted optic, the gun's own iron sights fold out of its sight line, and nothing of the gun (a front sight post, a gas block) shows inside a scope's picture. `tools/sightcheck.sh` screenshots every gun and optic aimed, and a test measures the open view above the aim point for each.

The laser's beam is hidden wherever the gun is in front of it: a module on the far side or under the barrel shines past the gun, not through it. The held gun now points down the line the bullets fly (at the crosshair). Looking through a scope opens a round-cornered window in the middle of the screen with the magnified picture; the rest of the screen stays the normal view, so you keep your surroundings. **Rails.** Each gun has the rails the real gun has. The **M4A1** and the **M249** are railed on top, both sides and underneath; the **HK416**, **SCAR-H** and **G36C** too; the **AUG** only on top; the **UMP45** all round, the **MP7** and **P90** on top and the sides, the **Vector** on top and underneath; the **M110** and **Mk 14** all round, the **AWM** on top and underneath, the **SVD** (its scope mount) and **M82** on top; the **M24** has a scope base and a rail under the fore-end; the **Glock 18** has a short rail under its frame (a laser *or* a light); the **AK-74**, **AKM**, **MP5A3**, **Remington 870**, **Saiga-12**, **PKM** and **RPK** have none (the **M1014** has a receiver rail), and the **M9** and **S&W 686** take no rail parts at all; the **Five-seveN** and **USP45** have an under rail and the **Desert Eagle** a top and an under rail. On those guns the top dot offers an **OPTIC MOUNT** ($120: a side-rail mount that gives the gun a top rail) and the side and under dots a **HANDGUARD RAIL** ($90: rails on both sides and underneath); take one off and the parts on its rails come off with it (still owned). A laser and the flashlight can each go on a side rail or the under rail; a foregrip or bipod goes underneath only. A rail carries several parts when they fit along it. **3X MAGNIFIER** ($340): it sits on the top rail behind a red dot or holo (or the M4's own dot), never with a scope or ACOG; while aiming, the **middle mouse button** (FLIP MAGNIFIER, rebindable) flips it in for 3x and out again (it swings aside on its hinge). Old profiles load onto the real rails: a part on a rail the gun no longer has comes off and stays owned, positions round to the nearest notch, and a finish you were wearing before finishes cost money is yours.

The M4 already wears a red dot, the sniper rifle a scope. What fits what is in `fits()` in [src/core/Attachments.h](src/core/Attachments.h), together with every number. The **suppressor ($300)** is a muzzle part like any other: it sits in the MUZZLE list beside the compensator, the muzzle brake and the flash hider, so a gun wears a can or a muzzle device, never both, and guns that cannot take one (the revolver) never offer it. Your parts, the can included, are saved in the profile file; a profile from before the change keeps its cans, already owned and fitted.

### Medkits

You bring **medkits** (0 to 3, pick them under the stat bars in the Loadout tab; two by default). Press **5** to take one out (you must be hurt) and click to use it: it takes two seconds, restores 75 health (never past 100), slows your walk to about three quarters, and you cannot fire, reload or sprint while you do it. Getting hit does not stop it: the full 75 is added to whatever health you have left when it ends (start at 50, get shot down to 10 while treating, finish at 85). Swinging a blade breaks off the treatment, and the medkit is kept. The count shows on the status card. Your health itself is not shown as a number: see Being hurt. Numbers in `bal::MEDKIT_*` in [src/core/Balance.h](src/core/Balance.h).

### Backpack, magazines and ammo boxes

In the Loadout tab, under the stat bars, you pick a **backpack** (none, small or large), medkits, **spare magazines** for each gun and **ammo boxes** for each gun. A pack holds a fixed amount of space (8 / 20 / 36 slots); a magazine takes 2-5 slots depending on its size, a medkit 2, and an ammo box holds three magazines of loose rounds in 60% of the space those magazines would take. Plus signs are refused when the pack is full, and picking a smaller pack drops what no longer fits. The summary line shows space used, load in kg and the resulting walking speed.

Spare magazines are loaded and ready: **R** swaps one in. **Tactical or empty:** swap a magazine while rounds are left and the round in the chamber stays, so the gun holds one more than its magazine (the ammo counter shows 30+1), and the reload is quicker because the action need not be worked. Run the gun dry and the reload takes a quarter longer and ends with the action racked. The belt-fed light machine gun has no chambered round to keep. The gun never reloads by itself: after the last round it stays empty until you act. Pulling the trigger on an empty gun plays a dry-fire click, and if you have spare ammo that same pull starts the reload (held full-auto fire clicks once, not every frame); with no ammo left it shows **NO AMMO** and does not reload. The **pump shotgun** has no magazine: **R** pushes shells into the tube one at a time, so the reload takes longer the more you fired (about 1.2 s for one shell, 2.7 s for four; from empty all six go in and the pump is racked, about 4.2 s). Each shell is added the moment it goes in, so the round count climbs during the reload. Pull the trigger during the reload to stop loading and fire; if the gun was empty the press cuts to racking it instead, and you press again to fire. A press before the first shell is in is ignored. Timings follow the gun's reload stat (`loadout::shellPlan` in [src/core/Weapons.h](src/core/Weapons.h)). Ammo boxes hold loose rounds that you must load by hand: press **U** with the gun in hand to thumb a magazine's worth of rounds into an empty magazine (one you have used up), or straight into the gun's own magazine when you have no empty one. It takes `0.8 s + 0.09 s per round`, slows you, and sprinting, firing, reloading, a melee swing or getting hit stops it. The status card shows ready/total magazines (`MAGS 3/4`), `LOOSE` rounds and the carried weight; the bar under it shows reload or load progress.

The loadout shows pack space, weight and speed above a separate ammunition summary.

**Backpack screen (G).** Opens an inventory that pauses the mission and lists each gun's spare magazines (with their rounds), its ammo boxes and your medkits, with the carried weight and walking speed at the top. Drag an ammo box onto a spare magazine to move rounds from the box into it: the amount is limited by the magazine's free room and the box's contents, and the box must be the same calibre (an M4 and an LMG share 5.56, the SMG and the pistols share 9mm; the AK is 5.45, the shotgun 12ga, the sniper .308, the revolver .357), so a wrong-calibre drop is refused. Drag an item off the pack or onto the DROP zone (or right-click it) to drop it and shed its weight (a magazine goes with its rounds). **Dropped items stay in the world:** each one lies on the floor a step in front of you (a dark magazine, an olive ammo box, a white medkit with a red cross, or the grenade itself). Walk up to within about 1 m (`bal::ITEM_PICKUP_RANGE`) and a prompt says **F  PICK UP** with its name; F puts it back in the pack. It is refused when no gun you carry takes that ammo (the slot holding that weapon, else one of the same calibre) or the pack already holds the maximum of magazines, medkits or that utility. A door in front of you still takes F first. Rules live in [src/core/Inventory.h](src/core/Inventory.h), the screen in [src/ui/InventoryScreen.cpp](src/ui/InventoryScreen.cpp).

Carry weight (pack, medkits, magazines, rounds, boxes) slows walking and sprinting once it passes 4 kg (sprinting is hit one and a half times as hard, never below 78% speed). There is no stamina in this game, so weight only affects speed. Your last loadout (guns, utilities, medkits and backpack contents) is saved in the profile file. All numbers are in `bal::PACK_*`, `bal::WEIGHT_*`, `bal::MAG_*` and `bal::BOX_*` in [src/core/Balance.h](src/core/Balance.h); the maths is in [src/core/Pack.h](src/core/Pack.h).

### Hands empty, and the third-person camera

Press the key of the gun in hand (**1** or **2**) again to put it away (or **0**): you cannot fire, reload or aim, and the soldier walks with arms hanging. In third person (camera key P), drag with the middle mouse button (or the right button when your hands are empty) to swing the camera right round the soldier. With empty hands it stays where you leave it; with a gun in hand it eases slowly back behind you. In the Gunsmith, **Strip all parts** takes every attachment off the selected gun in one click.

### Melee

Press **3** to take out the blade or bar (pick it in the Loadout tab) and **click** to swing it; it stays out between swings. Hits land in the middle of the swing on the nearest soldier in front of you within reach, and break any breakable props there too. You cannot fire mid-swing. **Every melee hit that lands kills outright**, from the front or behind; the weapons differ in reach, speed and noise. The damage column is what they do to props and doors.

| Melee | Damage | Reach | Swing | Noise | Notes |
|---|---|---|---|---|---|
| Combat knife | 45 | short | 0.42 s | 40 dB | Nearly silent |
| Machete | 70 | long | 0.72 s | 48 dB | A bit louder |
| Crowbar | 50 | long | 0.85 s | 70 dB | Slow, and it clangs |
| Tomahawk | 58 | medium | 0.55 s | 45 dB | Smashes props twice as hard |

Numbers in `melee()` in [src/core/Weapons.h](src/core/Weapons.h).

### Shooting through walls

Bullets go through cover. Each round carries a penetration power and each material has a resistance per unit of thickness (all in [src/world/Materials.h](src/world/Materials.h)); a round that gets through loses power and damage, leaves a hole on both faces, and carries on to whatever is behind. Enemies' bullets do the same to you, and they hit for about 5 to 10 per round (25% less than before) (`ENEMY_DAMAGE_MIN` / `ENEMY_DAMAGE_MAX` in [src/core/Balance.h](src/core/Balance.h)), so about thirteen hits kill you; helmets still cut it.

- **Drywall (interior walls), wood doors, crates, desks and racks:** most guns go through; the thicker, the weaker the hit.
- **Brick and thin steel:** rifles, the LMG, the AK and the revolver get through at a fraction of the damage; SMGs, pistols and shotguns do not.
- **Concrete, sandbags and barriers:** only the sniper rifle gets through.
- **Hedges:** hide you, stop nothing.

Rounds are now swept along their whole path each frame, so a low frame rate cannot make a bullet skip over a thin wall.

**Long shots.** Every gun except the shotgun now keeps its rounds flying about 4800 units (the SMG, pistols and machine pistol used to give up at 2900 to 3200, which made far-away enemies unhittable). Rounds fly three times faster than before (`PLAYER_BULLET_SPEED` 9600 units/s) and drop 60% less (`BULLET_DROP` in [src/core/Config.h](src/core/Config.h)); they are zeroed at 3000 units, so the sag is a tiny fraction of a body height even at the extreme end. The whole path a round covers each frame is swept for walls and targets, so speed never lets it skip through thin walls or enemies; and the hit width grows a little with distance flown (up to 14 units) because far targets are tiny. Rounds in flight leave a short glowing streak you can follow down range. **One trail per shot:** the only trail is the glowing streak behind the round itself, which starts at the muzzle and follows the round through the world (the instant line from the muzzle to the crosshair is gone); a round that strikes close by leaves the last of its streak for a tenth of a second, and shotgun pellets leave fainter ones.

## The maps

| Map | Size | What it is |
|---|---|---|
| Compound | 4800 x 3600 | Walled base: parade ground, barracks, motor pools |
| Warehouse | 4800 x 3600 | A racked hall, an office annex and a container yard |
| Office | 4800 x 3600 | Corridor grid, cubicle floors, an open-air atrium |
| Town | 4800 x 3600 | Brick streets and alleys; every building has a second storey |
| **Harbor** | 7200 x 4800 | A quay with three piers over the water, ships tied up, a container yard in rows, two racked warehouses and a dock office (two floors and a basement) |
| **Estate** | 7200 x 5400 | Walled grounds: gatehouse and drive, gardens with a tall hedge maze and guest houses, a garage block, and the manor (two floors and a basement) behind a fountain court |
| **Refinery** | 7200 x 4800 | A tank farm with bund walls, pipe racks and reactors, clusters of drums (the red ones explode), pump houses, and a control building with a bunker |
| **Border** | 9600 x 3600 | A long crossing in three sections: a checkpoint of barrier chicanes and booths, a two-storey village with a square, and a fortified compound with barracks and a bunker |

The sizes above are the compound itself. **Every map now sits in open country**, so the whole map is bigger: about 1000 units of outside on three sides and a 2400-unit **open field** on the fourth (a standard map is about 6850 x 7050 or 8250 x 5650 overall, depending on which side the field is on). **You start outside**, at the far edge of the field, and have to get into the compound yourself:

- **Perimeter.** The old map edge is now the compound's wall, about 2.9 m high (too high to jump), with **gaps** in it: three on the field side, fewer on the others. Each one opens onto open floor inside. On the Office the perimeter is the building's outer wall, with windows, and the gaps are doors. On a staged map only the first section's stretch of wall has gaps, so you still go through the sealed gates in order. A few **perimeter guards** (riflemen) walk up and down outside the wall. They do not belong to any stage, so you do not have to kill them to clear a section.
- **Bigger outside.** The open ground round the compound is about twice as big: 1600 units (about 37 m) on three sides and a field about 83 m deep on the fourth.
- **Ground detail and clutter.** The field uses scanned rocky soil with matching normal and roughness maps. Grass and dirt-track paint blend lightly into it; gravel patches and puddles break up the surface. Pallets, old tyres and rubble lie about (low enough to step or jump over), and a lamp post stands off each corner of the compound, lit at night. A textured six-wheel cargo truck stands off the field approach on every map, a prefabricated office stands nearby where space allows, and chain-link panels top the low compound wall. Small field rocks and the perimeter cliffs use scanned rock meshes where the map permits; the repeated distant cliffs use reduced geometry to stay within the world mesh budget. Their sources are listed in [assets/models/world/EXTERNAL_SOURCES.md](assets/models/world/EXTERNAL_SOURCES.md).
- **Mist, floodlights and dust.** At dusk, at night and in bad weather, six to nine low banks of ground mist lie in the open country (a clear day burns them off). They are drawn as soft, drifting layers, and a soldier looking through one is slower to pick you out (and fades into it to your eye just the same; stand on something above the mist and it no longer hides you) (up to about half as fast through the middle of a bank, at most 70% slower through several): tuning `MIST_DENSITY` and `MIST_MAX` in [src/core/Balance.h](src/core/Balance.h). A floodlight mast stands outside each side of the compound, a third of the way along: two hard white lamps on a cross arm that light the ground outside the wall after dark, further than a street lamp, and go out when shot like any lamp. Indoors, dust drifts and glints in the light of the nearest ceiling lamps. The mist and dust are drawn by the 3D renderer only (not the `--classic` raycaster).
- **Building fronts.** The outside face of every building wall (a wall with a room on one side and the open air on the other) carries a gutter under the coping and a drainpipe down one end with its brackets and shoe; each window has a stone lintel over it and a rain streak under its sill. Some walls also get an air-conditioning unit on brackets (grille, fan, drip pipe and stain, under a window where there is one), a sign board, or a crack or two in the render. These are drawn by the 3D renderer only and stand out a few units at most, so they never get in the way.
- **Hills.** Five or six hills stand out in the open country, at least one in each side margin as well as beyond the field. Each rises in ten low rings to a flat top, so you walk straight up the slope without jumping (any step up to about ankle height is walked onto; a crate still needs a jump), with trees round the foot. From the top (as high as a vantage ledge) you look over the cover and the perimeter wall into the compound: places to snipe from, and to be seen on. **Soldiers climb them too**: their routes go straight over a hill, a soldier on one stands (and is drawn, sees, shoots and is hit) up there, a sniper picks a nearby hilltop for his long view when there is one, and a search now and then sends a soldier up a hill near it for a look round.
- **Mountains** run all round the map edge: tall rock that cannot be climbed, drawn as overlapping crags with uneven peaks. At their foot are **rock ledges with a step in front**. Jump up on one (or on one of the outcrops in the field) and you look out over the bushes and over the perimeter wall into the compound, so you can snipe from there. Standing up there also lifts your head into view: soldiers can see you over low cover.
- **Cover for sneaking:** clumps of **bushes** (they hide you crouched, or standing behind a tall one), **trees**, **boulders** and **ditches** (a trench between two low earth banks with breaks in them; crouch in it and you are out of sight). A strip along the outside of the wall is kept clear, so you can walk all the way round.

The garrison size still goes by the compound's area, not the whole map, and machine-gun nests stay inside. The outside is built in [src/world/MapGeneratorOutside.cpp](src/world/MapGeneratorOutside.cpp).

### Stages

(With the default REALISTIC HUD the objective line, the through-wall markers and the cyan extraction beam below are not drawn. The objective, the gates and the extraction waypoint are on the GPS (M), and the stage news comes as a radio subtitle. The rest of this section describes the CLASSIC HUD.)

The four large maps are staged operations. Each is cut into three sections by walls with **sealed gates** (they show red on the big map and cannot be opened, picked or kicked). Every section has its own garrison, including the soldiers on the floors of its buildings. The line under the weather chip says where you are: `STAGE 1/3  BREAK THE CHECKPOINT  (14 LEFT)`, counting soldiers. When three or fewer are left they are marked in red through walls, with their distance (an arrow at the screen edge if they are off to the side); one on another floor, or on the stairs to it, is marked too, with **UP** or **DOWN** after the distance. Kill every soldier in the section and its gate is **unsealed, but stays shut**: walk up and open it yourself with the interact key (soldiers will not open it for you, so nobody rushes through), paying **$150 x the stage number**. When the last section is clear, **call the extraction helicopter** on the radio (**L**, rebindable). About 25 s later a friendly helicopter (the same model and rotor sound as the enemy one, but it cannot be shot down) flies in and sets down on the **extraction point**, the landing zone (moved to open ground outdoors where the point would be indoors). The rotor is a noise at the LZ: soldiers still alive hear it and come to look, so hold the zone. Be at the LZ (within about 4 m) while it is on the ground and the mission completes; if you are not there after about 50 s it flies off and you can call it again. The objective line counts the delay and the wait down. A cyan beam and diamond with `EXTRACTION  N m` stands there in the world (visible through walls), an arrow at the screen edge points the way when it is off to the side or behind you, the objective line shows the distance, and it is also a cyan marker on the corner map and the big map. (If you are upstairs or in a basement the objective line tells you to go back to the ground floor.) for **$500** and "MISSION COMPLETE". **Optional objectives:** some sections hold one (seeded per map, shown on the objective line and as an amber marker on the corner map, big map and GPS). **Intel** is a briefcase: press the interact key next to it, then carry it out; it pays **$300** only when you reach the extraction. A **weapons cache** (crate): hold the interact key beside it for 3 s to plant a charge, get clear, and it blows after 6 s (very loud: soldiers nearby are alerted, and the blast hurts you too); it pays **$400** at once. Each also gives XP and appears in the debrief as OPTIONAL OBJECTIVES.

The standard maps stay free-roam. Stage logic is in [src/game/GameStages.cpp](src/game/GameStages.cpp).
**Barricaded doors.** About one interior door in seven has planks nailed across it (three boards, drawn on the door; an orange mark on the corner map and the big map; the prompt reads BARRICADED). It has 360 hit points against a plain door's 150, cannot be lockpicked and does not open from the interact key: kick it (four kicks, each as loud as any kick, and the door stays put until the last), shoot it, or blow it. Soldiers whose route runs through one hack it down, noisily. None is near your start, and a barricade always breaks, so no route is ever cut. Placement is seeded: the same map has the same barricades. Rules in [src/world/Door.h](src/world/Door.h) and `bal::BARRICADE_*` in [src/core/Balance.h](src/core/Balance.h).

The four large maps are staged operations. Each is cut into three sections by walls with **sealed gates** (they show red on the big map and cannot be opened, picked or kicked). Every section has its own garrison, including the soldiers on the floors of its buildings. The line under the weather chip says where you are: `STAGE 1/3  BREAK THE CHECKPOINT  (14 LEFT)`, counting soldiers. When three or fewer are left they are marked in red through walls, with their distance (an arrow at the screen edge if they are off to the side); one on another floor, or on the stairs to it, is marked too, with **UP** or **DOWN** after the distance. Kill every soldier in the section and its gate is **unsealed, but stays shut**: walk up and open it yourself with the interact key (soldiers will not open it for you, so nobody rushes through), paying **$150 x the stage number**. When the last section is clear, go to the **extraction point**. A cyan beam and diamond with `EXTRACTION  N m` stands there in the world (visible through walls), an arrow at the screen edge points the way when it is off to the side or behind you, the objective line shows the distance, and it is also a cyan marker on the corner map and the big map. (If you are upstairs or in a basement the objective line tells you to go back to the ground floor.) for **$500** and "MISSION COMPLETE". The standard maps stay free-roam. Stage logic is in [src/game/GameStages.cpp](src/game/GameStages.cpp).

The large maps have a wall and a gate between each of their three sections, bigger garrisons (scaled to the map's area), their own surfaces (paving, gravel, lawns, water you can shoot over but not cross) and are built in [src/world/MapGeneratorLarge.cpp](src/world/MapGeneratorLarge.cpp).

## Floors above and below

The view eases up and down over kerbs and low ledges while your feet immediately follow the ground.

Standing on a prop or jumping raises the view by the full height of your feet. Indoor ceilings limit the rise.

Most maps have buildings with a **second floor**, a **basement**, or both. In **Town** every building is two storeys (and some have a basement too). Each is its own level: the building's footprint, a closed shell (so no way in except the stairs), rooms and doors (some locked), furniture or stored crates and drums, and its own garrison of two or three soldiers. Basements are dimmer and have no windows.
- **Upper-floor windows.** A brick or concrete upper floor has a row of windows in its outer walls, like the storey below. Shoot or smash a pane out and you look down on the street a storey below: the ground level is drawn under the window (buildings, cars, lamps, its own shadows), and the soldiers out there are drawn. **Windows work both ways between floors:** a soldier in the street who sees you at an upper window (through the glass too: glass does not hide you, but crouching under the sill does) shoots up at you, his rounds coming in through the window and breaking the glass, and a soldier at an upper window sees and shoots you down in the street the same way. From the street your rounds go in at an upper window (breaking the pane) and hit whoever is behind it; a round that meets the wall of the upper storey stops there. **Things go through windows:** a grenade (or flashbang, decoy, smoke) thrown out of an upper window falls into the street and goes off there, and one lobbed up in at a window lands inside; a blast near a window throws a man out of it, a body falling to the street, a living man landing hurt (a storey's fall), stunned, and fighting on down there; and you can **jump out of a broken upper window**, dropping a storey to the street (the fall costs about a third of your health; a normal jump never hurts). **Every floor near you is live:** the floors of your building and of any building within 40 m run every frame, soldiers, grenades and street traffic alike (farther floors run in coarser steps), and a loud shot out of a broken window is heard: up to three soldiers outside who hear it (measured through the nearest broken pane) look up and head for the stairs, walking there. A suppressed shot is heard over a much shorter distance. With the old raycaster (`--classic`) the view out of the window is flat and the soldiers below are not drawn.

- **From outside** a building with an upper floor stands two storeys tall. Within 40 m its upper floor is **drawn for real**: the walls, windows and rooms of that floor (the very windows you can look out of from inside), with the soldiers up there seen through the glass and hidden by the walls. Farther off the facade is drawn to its real height, with a second row of windows above the belt course, a pale cornice at the roofline and a darker ground-floor plinth, and it throws a shadow twice as long across the street. Every piece of the shell counts (the short bits beside doors and windows too), and the storey is drawn above doorways, so there is no sky showing through the second floor. Small buildings with no way upstairs stay one storey. Street lamps are slim poles (10 units wide), so they no longer hide a facade or its upper floor. Doorless openings (the wide archways in building walls) are no longer holes up to the sky: the wall above each one is drawn as a lintel, and on a two-storey building the upper storey runs across it, so a house reads as a closed box with entrances in it. The floor you can walk on up there is no longer invisible from the pavement. Buildings that stay one storey have no upper floor (basements, of course, do not show).
- **Stairs go all the way.** A flight is one real staircase climbing a whole storey: eight treads (alternate ones a shade apart) from the floor up to the floor above, under an open stairwell. Walk up it and the camera climbs with the treads: one footstep per tread, with a small dip of the view as each foot lands, slower going up (0.65 of your pace) than down (0.9); half way up you are simply on the upper floor, in the same spot, with no fade, jump or teleport, and walking back down returns you the same way. Basements work the same way down. The ceiling over a flight is open and the floor round it on the storey above is cut away, with a waist-high rail round the well; you cannot step off the side of a flight or fall into the well. Through the well you **see the other floor** (its rooms, its treads, its soldiers) and you can **shoot up and down it**: rounds go on into the floor above or below and hit the soldiers there (head shots count), and stop at that floor's walls, floor and ceiling. Soldiers on the other floor **shoot back through the well**: one who can see you through the opening (from the landing above, or from the floor below) notices you the same way as on your own floor (view cone, range cut by night and fog, crouching helps, blinded soldiers see nothing, a shut door blocks the view), turns, takes a moment to react and fires aimed shots, with magazine changes, heard on your floor, worse at range, against a moving target or a crouched one. Out of the line through the opening, the floor and ceiling protect you. The other floor is not frozen: its soldiers keep going about their business (patrolling, searching, answering noise) while you are elsewhere, but cannot see you except through the well. The landing at each end of every flight is always clear (nothing is placed there, on either floor), and the head of a flight upstairs always opens onto the rest of that floor, never into a closed room. The steps never block a shot or a line of sight. The corner map and the big map (M) show flights: gold up, blue down; the floor you are on is named under the map. The second storey outside belongs to the same buildings that have a flight up. With the GPU renderer you can look almost straight down into the well or up through it (see the camera note below); with `--classic` the view slides instead and a steep flight right below your feet can be out of the bottom of the view.
- **Soldiers follow.** Anyone alert who sees you take the stairs comes after you: he runs to the foot of the flight and climbs it, seen on the treads (and shot there: a man killed on the stairs falls where he is). Soldiers sent to another floor by a noise walk to the flight the same way instead of vanishing. Rounds fired up or down a stairwell are real rounds, from either side: they can miss, hit cover or hit you.
- **Noise carries up and down stairwells.** A gunshot or explosion near a staircase draws soldiers from the other floor to see what it was; quiet noises do not carry. Soldiers on floors you are not on keep patrolling, hearing and searching on their own.
- Everything else works on every floor: breakable props and lights, wallbanging (floors do not shoot through ceilings), doors, lockpicking.

How the floors are generated is in `addFloors()` and `makeFloor()` in [src/world/MapGenerator.cpp](src/world/MapGenerator.cpp); swapping between them is in [src/game/GameLevels.cpp](src/game/GameLevels.cpp).

## Destructible world

- **Windows.** Each exterior wall gets as many whole windows as fit between its ends, spaced evenly and centred on the wall, so no window is ever cut in half by a corner, a doorway or a wall end; where an inside partition meets the wall, the window it would have split is left out. Every window has two panes, and each pane can be shot out on its own (yours or the enemies' bullets). A hit breaks the glass in stages: pieces drop out one after another over about half a second (with shards and tinkles) until the pane is empty. The round carries on, losing only a little damage. A broken pane is a real opening: you can see (and be seen) through it, and the scene behind it is drawn in the gap. A melee swing breaks any pane within reach. **Throw arc.** Holding a utility to aim draws its arc with a dot at every bounce and a ring where it comes to rest (or goes off). The arc and the real throw run the one same simulation in fixed 1/60 s steps, so the utility lands exactly where the ring was. A throw bounces only off walls, doors, floors, the ceiling (indoors) and large solid props (crates, cars, containers, sandbags, desks, racks) below their top; it sails over a low prop, lands on top of one it comes down on, and passes straight by small props and decor (oil drums, cardboard, water coolers, lamp posts, anything under about 56 units across), bodies and people. Props are met **as they are drawn**, not as boxes: a throw passes over a car's bonnet and boot and only the cabin stops it, rolls under a desk (its top is solid; a filing cabinet is solid all the way down), and finds open air beside a crag's stepped-in upper tiers. A throw within a hand of a step's top rides up over it, so it rolls up and down the rings of a hill instead of bouncing off each one. **Thrown utilities go through windows:** a grenade, flashbang, decoy or smoke grenade that meets a pane at window height flies through it; an intact pane breaks (shards, noise) and slows the throw, a broken one lets it pass freely, and the aim preview shows the same path. A throw that is too low (below the sill) or too high still bounces off the wall. Breaking glass is a loud noise that enemies investigate. The window layout lives in [src/world/Windows.h](src/world/Windows.h).
- **Props.** Wooden crates, desks, cardboard stacks, water coolers and oil drums have hit points (see `hitPoints` in [src/world/Materials.h](src/world/Materials.h)). **Bullets no longer blow them apart:** every round leaves a bullet hole (a dark pit in a ring of chipped surface, on the face of the wall or prop it actually struck, at the height it struck; on an oil drum it sits on the round side; hedges and trees take none, and a door takes none) and knocks out splinters, and the prop stays where it is. Walls get the same holes. It takes a grenade or a bursting neighbour to break a prop apart; when one is gone it stops blocking movement, sight and bullets, and the enemies' navigation updates to match. Stone planters, containers, cars, sandbags and barriers are indestructible.
- **Your cover chips.** An enemy round that stops in a wall or prop leaves a bullet hole and a spray of chips at the height it struck, the same as yours. When the 400 holes a level keeps are used up, the oldest ones more than about 14 m from you go first, so the cover you are behind keeps its marks.
- **Red drums explode** (yellow band across the middle): a blast that hurts whoever is near, and sets off the next drum. Other colours are just drums. Every explosion (grenade, drum, car, helicopter) leaves a dark scorch mark on the floor around it for the rest of the round (not on road markings, stairs, manholes or drains) and a thin grey-black smoke cloud that hangs for about 8 seconds and thins out. Blast smoke is see-through: it does not block sight or grey the screen.
- **Lights.** Every room has ceiling lights and every street lamp is a light (lamps only matter after dark). Aim up and shoot a fixture, or catch it in a grenade or drum blast, and it goes out: the spot it lit gets darker, with the scene dimmed there, and standing in it makes you a little harder to spot (enemy sight range 8% shorter and detection 15% slower at the darkest). Light is blocked by walls, and a map with every light working looks exactly as it always did. Tuning: `SHADOW_RANGE` and `SHADOW_DETECT` in [src/core/Balance.h](src/core/Balance.h).

**Aiming down sights.** The gun sits closer to your eye so the receiver and rails fill the view around the sights, the world outside the sight picture goes soft (blurred) and the screen edges darken more the further the sights are up. Behind a magnifying scope (ACOG, 4x, 6x, 8x, the sniper's own) it is the same as a red dot with more zoom: the **whole screen is magnified** and you look through the real 3D scope. The eye sits a short way behind the ocular, the scope's tube is left out of the picture so you see the world through the eyepiece, with a reticle on its glass (mil dots, or a red chevron on the combat sight), and the rear of the gun, rail and your hands are in view. No black mask or cut. A small readout beside the picture shows magnification, range and (long scopes) the breath bar. The red dot's dot is small. The 4x, 6x and 8x scopes and the sniper's own scope are now short (about 19 to 28 cm), and optics are centred on the sight line so the reticle sits in the middle of the window.

**Bullets whizzing past.** A soldier's round that misses you by less than 1.3 m makes the supersonic flyby crack (once per round, from where it passed). Sound: Bullet_Flyby_3 by kMoon (CC-BY, see [assets/sounds/OPENVERSE_CREDITS.md](assets/sounds/OPENVERSE_CREDITS.md)).

**Cars have 500 HP.** Every car, driving or parked, takes damage from your rounds (`CAR_HP` in [src/core/Balance.h](src/core/Balance.h)) and from blasts. At zero it blows up (a blast of 260 units radius that hurts you and soldiers, and sets off cars next to it) and the burnt-out shell stays where it stands, dark and smoking, as cover; a thin plume keeps rising from it until the level changes. Traffic turns round rather than wait behind a wreck.

### Aiming up and down

Rounds follow the crosshair vertically as well as sideways: look down to hit waist-high cover, up to hit something overhead. Before this, pitch was only a view tilt and every round flew at chest height.

**Guns from model files.** Every gun is drawn from glTF models in `assets/models/guns/<gun>/`, one file per part (see `assets/models/README.md`), all made by the project's own model generator (below). Long guns: the body, the magazine, the extended magazine (shown when it is fitted), the charging handle or bolt (racks back at the end of a reload and kicks with each shot), the shotgun's pump (moves with each pump), the gun's own flash hider or brake (taken off when another muzzle device or a suppressor goes on, which then sits where it was) and the trigger. Handguns: frame, slide (kicks back), magazine and extended magazine (drop out down the grip), hammer, trigger, and the revolver's cylinder on its crane (swings out to the left to reload). The files are found by name, read once in the background at start-up, turned into the game's axes, scaled from their units and lined up on the bore with the trigger in the hand. An `align.txt` in the folder can turn the files and override the fit (`scale_cm`, `bore_y`, `trigger_z`, `sight_y`, `hand_z`), and tells the game where the handguard rails are (`rail_z0`, `rail_z1`, `rail_side`, `rail_under`) and how high the optic mount is (`rail_top`): lasers, lights, foregrips and optics then sit on the model's own rails. Heavy files are cut down to 12,000 triangles for the body and 3,000 for each other part. A gun with no files keeps its built-in model; `FPS_MODELS=off` turns them all off. The trigger goes back on every shot, the revolver's cylinder turns a chamber a shot, a shotgun's handguard rails (and what is clamped to them) rack back with the pump, the M9 has a short under rail for a light or a laser (as do the other handguns that take one; the revolver has none), and aiming a shotgun no longer fills the lower view with the stock. `body_tris` in a gun's `align.txt` sets a lighter triangle budget for its body.

**Attachments, melee weapons and grenades from model files.** Every attachment has a model in a folder under `assets/models/attachments/`: the red dot (a hollow tube you look through), holographic sight, ACOG, 4x, 6x and 8x scopes, compensator, flash hider, muzzle brake, suppressor, vertical and angled foregrips, folded bipod, laser module (one model for red, green and IR) and weapon light. Each is read once in the background, cut down to at most 3,000 triangles and placed on the rail or the bore; an `align.txt` next to it can turn it, and set `scale_cm` or `sight_y`. The knife, machete, crowbar and tomahawk (`assets/models/melee/`) are drawn from their models in the swing, and the frag grenade, flashbang, decoy and smoke grenade (`assets/models/grenades/`) are drawn as 3D models wherever a grenade shows: in the throwing hand, in flight, on the ground and in the loadout menu. `FPS_MODELS=<dir>` reads melee and grenade models from `<dir>/melee/<kind>/` and `<dir>/grenades/<kind>/` where those folders exist. Pistols take no optics except the Desert Eagle (its barrel rail takes a red dot).

**Material shine and texture.** Each part shines by its own material from the model file (metallic and roughness): bright steel pins and bolts catch a sharp highlight, anodised aluminium a softer sheen, polymer, wood and rubber hardly any. The red dot, holographic sight and laser were rebuilt in more detail (flip-up lens caps and ribs on the red dot, an arched hood with side cut-outs and a battery cap on the holo, a slim laser module with a recessed emitter and adjusters), and the scopes, ACOG, flashlight, suppressor and angled grip got a detail pass (flip-up caps, ring screws and a power ring on the scopes, housing ribs, knurled caps and a lens hood on the ACOG, a knurled body and switch cable on the light, wrench flats and a toothed cap on the can, a thumb ledge on the grip). Each part also has a surface texture drawn per pixel by the renderer: steel is brushed in fine streaks along the gun, aluminium has a faint anodised grain, polymer and rubber are stippled, and wood shows its grain.

**Remodelled from photos.** The guns are being rebuilt against real reference photographs, compared side by side with a render of the model: so far the M4A1 (taller receiver, long curved 30-round magazine, SOPMOD-style stock, vented quad rail), the AK-74 (near-level stock of the right height, deeper receiver), the MP5A3 (slim handguard from the magazine well to the front sight) the M24 (H-S Precision stock with a vertical wrist, the action and barrel sitting on it), the M249 (deep receiver and grip, shorter stock and barrel), the S&W 686 (4 in barrel, black rubber round-butt grip) the M9 (the slide drops into its open-top arch over the barrel) the Remington 870 (a stock that drops only a little, a longer pump forend), and of the newer guns the HK416 and M110 (the deeper AR lower and curved magazine), the AKM, Saiga-12 and RPK (the near-level AK stock), the SCAR-H and Mk 14 (tall upper, deep lower, solid stock), the UMP45 (deeper receiver), the P90 (its thumbhole and trigger loops, the magazine set into the top), the AWM (thumbhole stock with the action sitting on it), the PKM (deeper receiver) and all six pistols (grips about 35 mm shorter, so they stand as tall as the real ones, and a full-size trigger guard joined to the grip).

**Model generator.** Most weapon models are made without Blender by Python scripts in [tools/modelgen/](tools/modelgen/README.md): solid modelling with build123d (OpenCascade), real-world dimensions, one file per moving part, and a triangle budget. `tools/modelgen/run.sh` rebuilds these. The M4A1 uses a [CC0 source model](assets/models/guns/m4a1/EXTERNAL_SOURCE.md) converted in Blender into separate moving parts; running the generic M4A1 generator would replace that imported mesh. Its colour map is baked into face colours for the CPU viewmodel renderer. The game itself needs none of the modelling tools.

**The camera really tilts.** You can look up and down about 80 degrees. The camera pitches like a real one: walls lean in toward the top or bottom of the screen in perspective, the floor at your feet and the ceiling overhead come into view, and you can look straight down a stairwell at the floor below or up through it at the floor above. Soldiers, their shadows, blood, muzzle impacts, tracers, grenades, the grenade arc, blasts, dropped guns, door prompts and the section markers are all drawn with the same tilt, and rounds still go exactly where the crosshair is. Spread is real: a round's tracer, its impact flash, the hit and the bullet hole all agree. From the hip the gun is off to the right of your eye; if a door frame or a corner is in the way of the gun's line but not the crosshair's, the round leaves along the crosshair line, so it does not land on the frame. With the old raycaster (`--classic`) the view slides instead of tilting, up to about 40 degrees.

| Utility | Effect |
|---|---|
| Frag grenade | Lethal blast (blast radius about 8.5 m); enemies who see it land run |
| Flashbang | A 172 dB bang. Anyone with a line of sight is blinded (worst if looking at it) and deafened, **including you**. Blinded enemies stumble and fire blind |
| Decoy | Lands and beeps for about nine seconds; enemies go and check it without learning where you are |
| Smoke grenade | Pops about 1.4 s after the throw into a thick grey cloud (about 4.4 m across) that hangs for 15 seconds and thins away at the end. **Soldiers cannot see through it** (or out of it): their sight of you, of a last known position, of each other and of a grenade is cut by enough smoke along the line, while a line that only grazes the edge still sees. You see it as soft rolling puffs, and from inside it the screen is grey. Soldiers hear the pop. `bal::SMOKE_*`, maths in [src/core/Smoke.h](src/core/Smoke.h); `--smoke D` puts a cloud D units ahead for screenshots |
| Breach charge | Rank 10. Not thrown: face a closed door within reach (not a sealed stage gate), hold click and release to **stick the charge on it**; nothing is spent when there is no door. After a **3.5 s** fuse it blows the **door off at once**, and every soldier with a clear line to the doorway within about 2.6 m is hurt (up to 60 at the door, less with distance), blinded and **stunned for up to 4 s**, worst right behind it. The bang is **178 dB**, the loudest sound in the game, and pulls soldiers from far off (alert radius 26 m). You are hurt too if you stay in the line: step back. A model in `assets/models/grenades/breach/` (made by `tools/modelgen/assets/grenades/breach.py`). `bal::BREACH_*`. Interior walls are not breachable yet |

**Carrying utilities.** The Loadout tab sets how many of each you bring (left-click a card for one more, right-click for one fewer, up to 12 of each). The first three go on your **belt**, one item a slot, for free; each one beyond those sits in the backpack and takes one slot. In the Backpack (**G**) drag a utility from the bag onto a belt slot (what was there goes back in the bag), or **shift-click** it to put it on the first empty belt slot (with the belt full it says so and nothing moves), drag a belt item back to the bag area to take it off the belt, or drop it. Throwing one empties its belt slot: nothing refills it, so open the backpack and drag the next one in.

**Rounds land on the crosshair up close.** The round's climb from the muzzle to the crosshair line is finished by the distance of whatever the crosshair points at, so shooting a wall or prop a few metres away no longer lands low. Looking up or down, a round also closes on the crosshair line where that line is at the muzzle (the gun is a little ahead of your eye), so a shot up at an upper window from the street lands where you aimed instead of a hand's width low, on the sill.
## Being hurt

There is no health bar and no red damage overlay. How hurt you are shows only in what you see and hear:

- **Blood on the lens, on the side the hit came from.** Ahead is the top edge and right is the right edge, as with the old red arcs. Behind lands in the lower corners, clear of the slot bar. A harder hit throws more drops and a fine mist. Blood on the glass is translucent: deep red where it is thick, pinkish and see-through at its thin, slightly ragged edges, stretched outward the way it was flung. Sweat is clear, a small lens of its own (the picture behind it shrunk and flipped) with a thin rim and a highlight. Heavy drops run down in fits, leaving a thin streak, and they dry up within 5 to 9 seconds. With **Gore** off the splash is dark grime instead of blood. A fall hurts without a splash.
- **The picture changes as your health drops.** It starts losing colour a little below about 92 health, so even light wounds leave a trace, and it is nearly grey near death. It goes soft toward the edges below about 55. Near death the view also closes in from the edges, beating with your heart. Right after a hit everything goes soft and dims for a moment.
- **You hear it.** Heavy breathing starts when you are badly hurt, or for a while after a hard hit, and gets quicker and louder the worse it is. Your heartbeat becomes audible once it races (about 95 beats a minute and up). After twenty seconds without a hit both settle into the background, so you can hear footsteps again.
- **Suppression.** Enemy rounds that crack past you (a miss by less than 1.3 m, the same ones that whiz) rattle you: the closer the miss the more, a sniper's round more again, and it fades over about four seconds. While you are suppressed the picture goes soft and the edges close in a little (the same lens effect as a wound, with a touch of colour loss), the world's sounds come through dull and a little quieter (the low-passed copy), your shots spread wider (up to 1.8 times at full), and the gun shakes in your hands. Keeping your head down is the answer; cover and distance stop it. Numbers in `bal::SUPPRESS_*` in [src/core/Balance.h](src/core/Balance.h), maths in [src/core/Suppression.h](src/core/Suppression.h).
- **Enemy suppression.** It works on them too. A round of yours that cracks past a soldier (within 1.3 m, the closer the more) rattles him, fading over about four seconds. A rattled soldier shoots worse (spread up to 2.2 times at full), is slower to react to a fresh sighting, pauses longer between bursts, and above half suppression he stops advancing: he ducks into cover if there is a spot near, or holds still, and fights from there until it fades. So covering fire lets you move. Cautious soldiers rattle easiest, a sentry is the steadiest. Numbers in `bal::ENEMY_SUPPRESS_*`, maths in [src/core/Suppression.h](src/core/Suppression.h).
- **Sweat.** After a long sprint, beads of sweat run down from the top of the lens and you breathe hard for a while.

- **Checking yourself.** With a medkit in hand you look yourself over: a rough word (unhurt, light wounds, wounded, badly wounded, critical) shows under CLICK TO USE, never a number.

These effects show even with LENS EFFECTS off, and in the shoulder camera too. The colour comes back when a medkit treatment ends. If the lens shader cannot start, plain overlays stand in for it (a grey wash, darker edges, dark spots for the drops). The numbers are in [src/core/Injury.cpp](src/core/Injury.cpp). The breathing and heartbeat sounds are synthesised by [tools/make_injury_sounds.py](tools/make_injury_sounds.py) and have not been checked by ear.

## Money and character

Missions pay money: **$30** per kill, **+$10** for a headshot (which also does double damage), and **+$5** if the enemy never saw you. **You are paid when the mission ends:** everything a mission earns (kills, stages, objectives, arrests, the helicopter, extraction and the grade bonus) waits in the mission's pot. Extract and the whole pot is paid; get killed and only a quarter of it is (the debrief shows both); quit or restart mid-mission and nothing is. Experience is still kept as you earn it. Money, purchases and what you wear are saved in `~/.fpsgame_profile.txt`.

### Ranks and unlocks

Experience (XP) gives you a rank, from **1 PRIVATE** to **30 COMMANDER**. The badge beside your money shows your rank and a bar toward the next one. Going from rank r to r + 1 takes 600 + 150 x (r - 1) XP, so rank 30 needs 78,300 XP in all. You earn XP for:

| Event | XP |
|---|---|
| Kill | 100 |
| Headshot (on top of the kill) | +25 |
| Kill on a soldier who never saw you | +50 |
| Door kick | 5 |
| Stage cleared | 250 x the stage number |
| Extraction (mission complete) | 1000 |
| Ghost: mission complete without the raid alarm | +750 |
| Reinforcement helicopter shot down | 300 |

Every gun, melee weapon, utility, backpack, attachment, finish, helmet, night vision set, uniform and look has a rank that unlocks it. You start with the M4A1, MP5A3, Remington 870, M24, Beretta M9, combat knife, frag and flashbang. Most ranks add a gun, and the AWM (26) and Barrett M82 (28) come last. Locked items are greyed out with a padlock and **RANK N**. Clicking one tells you the rank it needs, and the line under the tabs on the Loadout tab shows what the next rank brings. Reaching a rank lets you buy paid gear; it doesn't give it to you. Skin tone is always free. The full table is in [src/core/Progression.h](src/core/Progression.h).

A profile saved before ranks existed gets the rank its XP reaches. It keeps the guns, melee weapon, utilities, pack and look in its saved kit, even above that rank. Anything already bought stays owned and usable. Launch with `--unlock-all` to open every lock for one session. That session reads your profile but never writes it, so nothing bought or earned there is kept.

### Debrief

About two seconds after **MISSION COMPLETE**, or a moment after you are killed, the after-action report opens. It shows:

- the result (MISSION COMPLETE or K.I.A. with the cause), the map, the time of day and the weather;
- the **grade**, S, A, B, C or D, large on the left, with the score out of 100 and the points each part gave (see below);
- mission time, kills, headshots, undetected kills, accuracy, how many times you were detected, and whether the raid alarm went off (or GHOST);
- money earned, one line per source (kills, stages, extraction, helicopter, grade bonus, arrests), and the total;
- the XP gained, with the rank bar filling up, and **RANK UP!** with what unlocked.

**Grade.** Out of 100 points. Completing the mission gives 40 (a mission you die in is always a D). Stealth gives up to 30: each time a soldier goes to combat against you costs 8, and once the raid alarm has gone off it gives nothing. Accuracy gives up to 15, full marks from half your shots hitting. Precision gives up to 10: 5 for the share of kills that were headshots (full at half) and 5 for the share the soldier never saw coming. Speed gives up to 5, full at 10 minutes and nothing at 30. With under 10 shots fired, or no kills, those parts count as full. 90 or more is **S**, 75 **A**, 60 **B**, 45 **C**, below that **D**. The grade is fixed when you extract. An **S** pays a $400 bonus and an **A** $200, listed as GRADE BONUS. The numbers are in `src/core/Balance.h` and the function is `prog::gradeMission` in [src/core/Progression.h](src/core/Progression.h).

**CONTINUE** goes to the main menu, **RETRY** builds a fresh map of the same layout and **NEXT MAP** moves on to the next layout. Esc continues.

The classic HUD reserves room for reload progress so the noise meter stays in place.

## Settings

Mouse look responds immediately by default. Enable **Mouse Smoothing** under Controls to ease turns over several frames.

Menu and HUD panels use a thin top highlight so the backdrop stays even behind previews and text.

Open **Settings** from the start menu or the pause menu. Click and drag the sliders, or use Up / Down to pick a row and Left / Right to change it. Changes apply instantly and are saved in `~/.fpsgame_settings.txt` (separate from your profile).

| Setting | What it does |
|---|---|
| Mouse sensitivity | 0.2x to 3x the default look speed |
| Aim sensitivity | Extra multiplier while aiming down sights, on top of the automatic zoom slowdown. That slowdown follows the zoom you actually see, as in Call of Duty and Battlefield (the ratio of `tan(fov / 2)`), so a scope on a lower power step or the LPVO turned down turns faster than at full power |
| Invert Y axis | Flips vertical look |
| Hit flinch | How hard a hit knocks your view (comfort option, 100% by default, 0% turns it off): each round or blast that hurts you kicks the aim up and away from the side it came from, scaled by the damage (a rifle round is about 0.7 degrees, never more than 2), and the view springs back in under half a second. A scoped aim is pushed off target the same way |
| Camera shake | How far explosions, falls, the helicopter and passing cars shake the picture (comfort option, 100% by default, 0% turns it off). Only the picture: aim punch and recoil are unchanged |
| Head and gun bob | How much the held gun bobs as you walk and the view dips on each stair tread (comfort option, 100% by default, 0% turns it off) |
| Master volume | Everything (the flashbang deafness stacks on top) |
| Rain and thunder | Volume of the weather alone |
| Flashbang color | What the screen turns into when you are flashed: white, gray, amber, blue or black |
| Flashbang strength | 10% to 100% opacity of that screen, for sensitive eyes |
| Lightning flashes | Full, soft (dimmed) or off. Enemies still see by lightning either way |
| Edge smoothing | Auto (default), high or off. High draws the 3D world twice as large each way and averages it down (smooth edges); off draws it at screen size (faster on a slow graphics chip). Auto starts high and drops to off while frames run long, trying high again after a while |
| HUD | Realistic (default) or classic. Realistic draws only what you could see in real life: no crosshair (aim with the gun's sights or laser, point it from the hip), no hit markers (you hear the hit, and a head hit rings higher and louder than a body hit), no ammo card or weapon slots (press T to check the magazine), and no noise meter, kill feed, score or key hints. Health is never a number in either mode (see Being hurt). Classic brings the old game HUD back. Realistic also drops the compass strip, the time and weather panel, the stealth alert bar, the objective panel and banners, the minimap, and the through-wall markers on the last soldiers and the extraction point. Use the wrist compass (K) and the GPS (M) instead, and listen for the alarm. The scope's zoom, range and breath-hold readouts stay for now |
| Color blind palette | Off (default), Protan, Deutan or Tritan. Changes the colours of the stealth marks (only drawn with the CLASSIC HUD; the REALISTIC HUD has none of them; enemy awareness marks and security camera dots keep their colour but have their own shapes) (the noise meter, the HEARD / ALERTED chip, the minimap and big-map gunfire pings and your own dot) to ones that group can tell apart and that also differ in lightness, for example blue to white to amber instead of green to red. With a palette on, the loud noise bands also cut dark stripes into the meter (denser the louder) and pings are crosses, not dots. ALERTED is always a triangle and HEARD a dot, next to the words, and the meter always shows the dB number, the source word and band ticks. The palettes are in [src/core/StatusPalette.h](src/core/StatusPalette.h) |
| Lens effects | Full (default), subtle or off. You see the world through a physical lens, like a helmet visor or body camera: the picture bulges slightly (barrel distortion, strongest toward the corners; the middle and the left and right edges stay put), colours fringe a few pixels at the edges, and bright things (lamps, fire, muzzle flash, sunlit sky) bloom with a soft glare and a faint mirrored ghost. Dust specks, out-of-focus blobs, fine wiping scratches and a faint smear sit on the glass. You only see them near a compact bright light (a lamp, a flash, the sun), not against a bright sky, as with a real lens. In the dark a faint sensor grain shows, as on a body camera. The corners darken (vignette), more down the sights. The gun in your hands is seen through the lens too; the HUD is not, but door prompts and the last-enemy and extraction markers follow the bent picture so they stay on their targets. The lightning flash is drawn after the lens, so LIGHTNING SOFT stays soft. Off restores the old flat view. Subtle is about half as strong |

The defaults are the original behaviour; **Reset defaults** restores them.

- **Uniforms** (free): woodland, desert, urban, arctic, midnight, ranger. Your sleeves and your third-person model match.
- **Look** (free, the LOOK page of the Character tab): six skin tones, face gear (balaclava, scarf, sunglasses or face paint), the plate carrier's colour (follows the uniform, or black, coyote, olive, navy), glove colour (shown on your hands in first person) and the backpack (assault pack, radio pack with antenna, low profile or none). All saved in your profile.
- **Helmets** (bought): boonie hat, wool beanie, FAST, ballistic and heavy visor. The last three also absorb 6%, 12% and 18% of incoming damage.
- **Night vision** (bought): green or white phosphor. Press **N** in a mission. The goggles show on your helmet in third person. Through them you see the world as a real image intensifier tube shows it. It is one colour, with highlights burning toward white, and amplified with automatic brightness control, so a big light in view dims the rest. Lights get halos, and the picture has sparkling noise that is thickest in the dark plus the faint honeycomb of the tube's fibre plate. A few small blemishes sit in the tube. The view is round and goes soft and dim toward its edge, and bright things that move leave a short fading trace. Soldiers, effects and the gun are seen through it too. Blood on your visor shows inside the round view, on the side the hit came from. **Battery:** the goggles drain a full charge in 4 minutes and recharge over 10 minutes while they are up. Below 15% the picture dims and flickers and a short "NVG LOW" shows (CLASSIC HUD adds the percentage). At 0 they click off and will not turn on again until they have a little charge. The charge is full at the start of each mission.

## Time of day and weather

The sky, lighting and fog change with the setting (all numbers in [src/core/Environment.h](src/core/Environment.h)), and so does what enemies can do.

| | Enemy sight | Detection speed | Hearing range | Also |
|---|---|---|---|---|
| Day | 100% | 100% | 100% | |
| Dusk | 80% | 85% | 100% | warm light, lit windows and lamps |
| Night | 50% | 60% | 100% | stars, lit windows, glowing street lamps |
| Rain | x0.92 | | 81% | wet ground with puddles, rain sound |
| Storm | x0.78 | | 65% | lightning, thunder |
| Fog | x0.55 | x0.8 | ~98% | thick distance fog |

Effects stack, so a stormy night is the easiest time to move unseen (and the hardest to see anything yourself; night-vision goggles help). Thunder rolling after a lightning flash hides your noise for about three and a half seconds. Gunfire is still heard. A lightning flash briefly lights everything, so enemies see further for that instant. The HUD shows the current sight and hearing percentages under the compass.

**How rain and fog look.**
- **Rain** falls in 3D around you, in a field of drops fixed in the world, so you walk through it. Each drop is drawn as the short streak it makes in one frame at its own distance: near drops are long and bright, far ones fine. Drops slant a little with the wind, are hidden behind walls, cars and soldiers, and are lit by the place they fall through (bright under a lamp, faint in the dark).
- **Splashes:** each raindrop that lands near you leaves a bright fleck of spray, then a ring a few centimetres across spreading on the ground. The ring is a real circle on the ground seen in true perspective: nearly round at your feet, a thin flat line further off.
- **Rain on your visor:** out of doors, drops land on the visor and the big ones run down. You get more when you look up into the rain, and none under a roof.
- **Wet ground** is darker and glossy, with standing water in the low spots. It mirrors the sky, the sun and every street lamp (a lamp's reflection stretches toward you at a glancing angle), and raindrops ring the puddles.
- **Sheets of rain:** beyond the nearest drops, rain is drawn as four sheets of streaks at 2, 4, 8 and 17 m in front of whatever you look at, and against the sky. The sheets are fixed in the world, so they part and slide by as you move. Each column of streaks falls at its own speed, so a downpour reads as depth, not as lines on the screen. You see them only when you are outdoors.
- **Fog** is thicker near the ground and thins with height. It brightens when you look toward the sun, where the droplets scatter its light, and every lamp in it is wrapped in a soft glow.

Maps carry more detail: street lamps that glow at night, windows that light up, oil drums, dumpsters, hedges, brick coping with rain streaks, and puddles on wet ground.

## Lighting, scopes and gore

- **Shadows:** the sun casts real shadows from a shadow map: buildings, walls, cars, drums, crates and dumpsters shade the street and each other, long at dusk, faint by moonlight, and faces turned away from the sun are in shade. Ceiling lights light the rooms they are in and street lamps light the street at night (a room light does not shine out onto the street, or a lamp in through a wall). Soldiers cast a shadow along the sun's direction. The 3D renderer is in [src/gfx/World3D.cpp](src/gfx/World3D.cpp); the old raycaster's shading (`--classic`) is `buildShading` in [src/game/GameLights.cpp](src/game/GameLights.cpp).
- **Held gun light:** the gun and knife in your hands are lit by the light where you stand: the sun's colour and angle outdoors (warm at dusk, faint moonlight at night, dimmed in a building's shadow), nearby working lamps, and your flashlight. In a dark room at night whose lights are broken, the hands and gun go almost black.
- **Scopes:** the sniper's scope has three magnifications (mouse wheel while aiming), a reticle that grows with the zoom so the dots always mean the same angle, a picture that drifts with your pulse (hold Shift to steady it), and a black ring that closes in when you move or lean. The muzzle flash stays behind the gun when you aim.
- **Gore** (Settings > GORE, on by default): a hit throws a fan of blood droplets that arc under gravity (drawn as streaks) and stain the floor where they actually land, with a fine mist at the wound; a kill adds a heavier burst and an irregular pool under the body. Blood on the floor is drawn as soft, ragged pools and spatters (not as the floor grid's squares). Droplets stop at walls and never stain the room beyond. A round that hits a soldier also splatters a wall within 70 units behind him (a dark red blot on the wall face, higher for a headshot). Soldiers crumple where they stand (see Bodies). Turn it off in Settings and none of it is drawn.

## Sections you have not reached

Soldiers of a section you have not reached yet neither see nor hear you, and are not alerted by radio or a squad mate's death, so one firefight does not wake the whole map. Alerts also do not carry across open ground: a soldier more than about 32 m from your shot (22 m from a squad mate's) with no line to it only turns suspicious and goes to look, so killing one enemy no longer sends the whole map charging. Staged maps also have slightly smaller garrisons (at most 11 per section). Soldiers wear a black and crimson shoulder flag, you wear red, white and blue. Dead soldiers fall as ragdolls. Grenades and exploding barrels now show a fireball and smoke and shake the screen (more the closer you are).

## Stealth and sound

Every action creates a **sound event**. Each event has a position, a level in
sound level (dB at about 1 m, real-world figures), a category, a lifetime, and the radius beyond which nobody can
hear it.

| Action | dB |
|---|---|
| Crouch step / walk step / sprint step | 35 / 50 / 84 |
| Lockpick click / quiet door / reload | 26 / 34 / 58 |
| Suppressed shot (every gun) | 95 |
| Door kick | 88 |
| Pistol / rifle | 155 / 158 |
| Grenade / flashbang | 175 / 172 |

- **Propagation:** loudness falls with distance. An enemy hears the louder of two routes. One is the open-air route around obstacles, a Dijkstra flood over the navigation grid computed once per event, where closed doors add distance. The other is the straight route through the walls, losing 20 dB per wall and 14 dB per closed door. A shot in a closed room carries down the corridor through the doorway, faintly through one wall, and not at all three rooms away.
- **Hearing:** each enemy's threshold depends on its personality and how alert it is. No sound is placed exactly: the guess is off by more the farther away it was heard (about 1 m at 5 m, 3 m or more at 30 m), more again when it was faint, and twice as much when it came through or round walls. A soldier shot by someone he cannot see knows only the rough direction, vaguer the farther the shot came from, so moving after you fire pays off.
- **Noise meter (HUD):** shows the current level in dB, colour-coded green, yellow, orange and red, with the source (WALKING, SPRINTING, GUNFIRE, GRENADE…), a pulse on loud events, and a **HEARD** / **ALERTED** warning when an enemy registered you. It never shows where they are.

### Security cameras

A few cameras hang high on interior walls (more in a walled compound and in big buildings; the same map always gets the same ones), each panning slowly back and forth. A small red light blinks on a working one. Stand in its cone with a clear line and it fills a detection meter: faster close up, in the light, sprinting, with a torch or after firing; slower crouched, in the shadow of shot-out lights, at night or in fog. When it fills, the camera beeps and the nearest soldiers (the radio-call rules: up to three, two go and look) get a rough position of you, the compound alert bar rises a little, and the debrief counts a detection. It rests for 18 s before it can do it again. A round through the camera, or a blast near it, puts it out for good (it droops and the light goes dark). With the CLASSIC HUD, a camera you have had in view shows on the minimap and the big map as a red dot with the way it looks.

## Enemy AI

Enemies move through four awareness states. Each step down takes time: they stay on edge after an alert. They are **sharp**: a wide field of view (112 deg calm, 164 deg alert), sight out to 1450 units calm and 2200 alert, identification in about 0.9 s calm and 0.2 s alert, a glimpse is enough to make them suspicious, and once roused they stay alert for over half a minute and hold a lost contact for 3.4 s before giving it up. Sneaking up on a soldier from behind still works: what they cannot see or hear has not changed.

1. **Unaware:** patrol a route, or hold a sentry post and scan.
2. **Suspicious:** freeze, turn toward the noise or glimpse, then investigate it cautiously and check nearby spots. Stalker types quietly **follow** a noise that is moving away.
3. **Alert:** know something is wrong but not where you are. A heard shot or radio call sends the **nearest two** soldiers (a pair) to check the spot at a walk; everyone else **holds**: they take a concealed position covering a doorway or lane toward it, and sentries stay on their post. Nobody sprints at a noise and nobody fires without seeing you. They react faster and see wider and further. A holder is not left sitting: if nobody else is going after the alarm (the pair is dead or never came) or after about 18 seconds, it searches instead.
4. **Combat:** identified by sight (never through walls). They shout and **radio up to three squad mates within about 13 m** with a rough last-known position (not your live one): the two nearest go and look, the rest hold angles. Only soldiers who have actually identified you fire. They keep moving, take cover (no more than two press you in the open at once), lay suppressive fire on the corner you vanished behind (only if they saw you go there), then close in on your last known position carefully, **two at a time**, while the others cover. Searches and holds wear off gradually and they drift back to their posts.

**Grenades have to be noticed.** A soldier runs from a frag only if he sees it land (in his view, or right beside him) or hears it bounce close by, and each takes his own moment (0.2 to 0.6 s) to react; a soldier with his back to a grenade that lands quietly, or one still blinded by a flashbang, does not run. He runs straight to a spot farther from it, out of its sight if he can, never past it; cornered with it between him and the way out, he holds where he is.

**Cover is cover.** A soldier taking cover picks a spot with the wall or prop between him and you, at its edge where he can lean out to fire, rather than a spot against the wrong side of a wall out in the open.

**A fight is not forgotten.** A soldier who has been in a firefight stays alert for 90 seconds after losing you (34 after a mere noise) and never drops back to a calm patrol: he keeps moving from spot to spot, checking. While the compound is raiding, nobody calms below alert until the next stage.

**Death next to a mate.** A soldier who dies within about 4 m (`bal::DEATH_ALERT_RADIUS`) of another soldier alerts him instantly to the spot, through walls, whatever killed him (there is no silent kill: even a suppressed shot ends in a cry).

Squad tactics are re-evaluated every second. One enemy keeps you busy while up to two **flank** wide at a walk, from opposite sides, on routes that avoid your view (only one flanks if nobody has you in sight). Cautious ones **ambush** doorways ahead of where you are heading.

There are four personalities, each with its own hearing, sight, aim, speed, range and tactics: **Aggressive**, **Cautious**, **Flanker** and **Sentry**.

**They hit hard.** A soldier's round does 10.5 to 19.5 damage (twice what it used to), they fire a little faster, and up close their aim tightens (down to about 70% of the spread at point blank, easing back out by 5 m), so running straight at a rifle across open ground gets you killed. Use cover and angles.

**They do not shoot through each other.** A soldier with a squad mate standing in his line of fire holds his fire, and if the mate stays there more than about half a second he steps about 1.6 m to the side to get a clear line. Keeping one soldier between yourself and another works. A stray round that hits a squad mate anyway stops in him and does half its damage, but never kills him.

**Three kinds of soldier** (`EnemyType` in [src/entities/Entities.h](src/entities/Entities.h), numbers in `bal::typeStats` in [src/core/Balance.h](src/core/Balance.h)):

- **Rifleman**: the standard soldier, accurate at mid range, and the one who flanks, pushes and searches.
- **Machine gunner**: dark fatigues, a visored heavy helmet and a belt-fed gun with an ammo box. 160 HP, long fast bursts (7 to 13 rounds), keeps suppressing the corner you vanished behind for several seconds, but turns slowly. He holds a **post** and never leaves it to hunt: usually a sandbag nest.
- **Sniper**: ghillie greens, a boonie hat and face paint, a long scoped rifle. He stays where he is (a spot with a long open view) and takes one heavy shot (about 38 to 70 damage) after holding you in his scope for 1.6 s. While he aims, his **scope glints** and a thin **red laser** reaches toward you, brighter as the shot nears: break line of sight and the aim fades; hitting him throws it off. He hears and sees like anyone else.

Most of a garrison are riflemen; each soldier has about a 7% chance of being a machine gunner and 7% of being a sniper, rising by 3% per stage on the staged maps (capped at 20% of a group each).

**Machine-gun nests.** Open maps get one or two and most sections of a staged map (not the first) one: a U of sandbags with a gun on a tripod on the front wall, its open back away from the gun, which points down the longest open line. The bags are solid (you cannot walk through), chest high, and stop low rounds: crouch behind them and they are cover, but a head above them can be hit (and can see over). Each nest is manned by a machine gunner who stays at it when alerted and keeps firing from it. Nests are placed outdoors on open ground, well clear of doors, arches, stairs, roads, the start and the extraction, and a nest that would cut off any walkable ground is not built.

**Shelving is see-through.** Warehouse racks are open frames: you see soldiers between the shelves (over the cartons, through empty bays), and they see you the same way. Racks still block movement, and rounds hit them as before.

**Reinforcements come by helicopter.** The first time a stage (or, on a map without stages, the round) goes from stealth to a raid (the alert bar fills), a transport helicopter is called in. About 8 to 15 seconds later (you hear its rotor thumping closer, and "ENEMY HELICOPTER INBOUND" shows) it flies in over the map from beyond you, **lands on a helipad**: each map has up to 5 open pads (outdoors, room for the rotors, spread over the map), and it picks the nearest one at least 1500 units from you that you can reach on foot (the farthest one if none is that far; if the map has no usable pad it hovers over open ground near you and the soldiers **fast-rope down** from both side doors instead). Once it is down the soldiers hop out of the side doors, one every 0.5 to 0.8 s, and have to walk to you. A man on the rope can already be shot (a hit to the head counts double) or caught by a grenade near the bottom; killed there he drops dead under the rope and counts as an ordinary kill. Each one who reaches the ground joins the fight already alert, with the usual mix (mostly riflemen, some machine gunners and snipers). It carries **10** soldiers on the first stage and 7 more on each later stage (17 on the second, 24 on the third), never more than its capacity of **25**; on an open map without stages it carries **15** (`HELI_CARGO_*` and `heliCargo` in Balance.h); soldiers still aboard count toward the stage's "LEFT". Empty, it lingers a moment and flies off. Only one comes per stage, however often the alarm goes up.

It has **1750 HP** and can be shot down: rounds that reach its hull and grenade blasts close enough to it count (it is up about two and a half storeys, so a grenade has to go off nearly under it). Shot down, it bursts into flame and **everyone still aboard or on a rope dies** with it (they count as kills; you get +$250 and nothing is taken off). It falls, spinning, and explodes where it hits the ground, which only hurts what is right there, and the wreck burns. Soldiers who already made it down stay. The helicopter only comes and goes while you are on the ground floor's map (it waits while you are upstairs or below). The model is generated like the guns ([tools/modelgen/assets/vehicles/heli.py](tools/modelgen/assets/vehicles/heli.py)); all its numbers are under `HELI_` in [src/core/Balance.h](src/core/Balance.h).

**Morale, falling back and surrender.** Each soldier has a morale from steady to broken (`Enemy::morale`, maths in [src/core/Morale.h](src/core/Morale.h), numbers in `bal::moraleProfile` and the `MORALE_` constants). It drops when a mate dies or gives up in his sight (less if he only hears it close by), when a grenade lands near him or a flashbang catches him, when he is hit, and slowly while he fights alone or with a nearly empty magazine. After about 6 s of quiet it creeps back (faster beside a steady mate). **Cautious breaks first, Aggressive and Flanker later, a Sentry almost never.** Under his line a rifleman **falls back** (`Tactic::Retreat`, shown as RETREAT in debug): he runs toward the nearest squad mate who is farther from you, or straight away from you, until he is steady again. A broken man who is cornered, alone or blinded, with you within about 5 m, gives up on his own. Gunners and snipers hold their posts and are only hard to shout down.

**Hands up.** Press **O** to shout (see Controls). A soldier who gives up drops his rifle and kneels, hands raised, watching you; he is out of the fight: he does not hear, radio, count toward the alarm or move. Mates who see it lose heart. **Hold F** beside him to restrain him: that pays more than a kill (`REWARD_ARREST` $70 and `XP_ARREST` 150, an ARRESTS line in the debrief) and takes him off the map without a body. **Shooting a man with his hands up pays nothing, and each one costs 12 grade points** (a SURRENDERED SHOT line in the debrief).

Navigation uses A* on a 40-unit grid, with a per-frame path budget, string-pulled paths and stuck recovery. Enemies open doors on their route, which is audible.

All stealth and AI tuning (dB levels, hearing, reaction times, ranges, squad sizes, suppressor, rewards, flashbang) lives in [src/core/Balance.h](src/core/Balance.h); weapons are in [src/core/Weapons.h](src/core/Weapons.h) and cosmetics in [src/core/Cosmetics.h](src/core/Cosmetics.h).

The map browser places scroll instructions and the scrollbar below its tabs.

## Maps

There are nine randomised layouts, each built from buildings with several entrances, rooms split so every room is reachable, and cover placed with clearance from doorways.

- **Compound:** a walled base. A parade ground, offices, barracks, a warehouse and motor pools are laid out on a ring road.
- **Warehouse:** a racked hall with long aisles and cross aisles, a staging area, an office annex, a container yard and a gate checkpoint.
- **Office:** a corridor grid with furnished offices (desks at the walls with chairs, filing cabinets, plants, whiteboards), cubicle floors and an open-air atrium.
- **Town:** a street grid of brick buildings with alleys, plazas, car parks and zebra crossings.
- **Harbor / Estate / Refinery / Border:** the four large maps (quay, manor grounds, tank farm, long crossing).
- **Complex:** one building. Hallways on a 4×3 grid of wings, each a different kind of room (offices, cubicles, stores, a mess, barracks, a server room, a briefing hall, lockers). A kill in one room is walls away from the next, so soldiers do not swarm you across an open yard. The hallways run out to the building's outer wall, and that is where its outside doors are.

**Tall cover and fewer soldiers.** Hedges, field bushes, blast walls and stacked crates sit well above a standing man (about 0.80–0.92 of a wall; a soldier is 0.52), so you can break line of sight after a kill. Outdoor maps also scatter extra tall pieces, about one per 0.4 million square units of open ground (roads stay clear). The standard maps have **10 soldiers** instead of 16 (`ENEMY_COUNT` in [src/core/Balance.h](src/core/Balance.h)), plus two or three on each extra floor.

**Moving cars.** On maps with roads (Compound and Town) a few cars drive: each keeps to the right-hand lane of one road, brakes behind another car, **brakes for anyone in its lane** (you or a soldier) once it has had a quarter of a second to react (and turns round if they are still standing there after 4 s), **gives way at crossings** (a car already in the crossing goes first), and turns round at the end of the road, in front of a road block or behind a wreck. Someone who steps out too close to stop for is hit: thrown sideways out of the road and hurt by the speed (up to 150 at full speed, a few points for a slow bump), so a fast car kills you ("HIT BY A CAR") or a soldier (his death pays nothing). Driving cars stop rounds below their roof line both ways: yours do not reach a soldier crouched behind one, and his do not reach you. Each car's **engine** is heard, louder and higher as it speeds up, and soldiers near a passing car hear your footsteps less (not your shots). (`CAR_*` in [src/core/Balance.h](src/core/Balance.h); the traffic is in [src/game/GameTraffic.cpp](src/game/GameTraffic.cpp).)

The raycaster supports **variable-height obstacles**, and you can see their top faces from above:

| Obstacle | Height (fraction of floor to ceiling) |
|---|---|
| Crates, sandbags, jersey barriers | 0.3 (some crate stacks 0.80) |
| Cars | 0.36 |
| Cubicle partitions | 0.4 |
| Hedges and field bushes | 0.80–0.94 |
| Pallet racks | 0.82 |
| Blast walls (T-walls) | 0.92 |
| Shipping containers | 0.82 (some stacked to full height) |

Low cover blocks bullets and sight only below its height. Crouching behind waist-high cover hides and protects you; standing does not. **Blade sneak:** crouch with the gun away (0, melee ready) and your footsteps make no noise at all and you are far harder to pick out (sight cut to a quarter): only a soldier who actually sees you can find you.

**Moving background noise.** The noise floor is never still: a slow wander plus passing gusts of wind, aircraft, far traffic and (in rain) downpour surges, shown on the weather chip as its name and a live HEARING percentage. A roar covers small sounds and a lull lets soldiers hear more; indoors it counts for a third. Thunder still masks nearly everything for a few seconds after a bolt.

**Alert bar.** Under the time-of-day panel, one bar shows how alert the whole compound is: **STEALTH - ALERT N%** with a bar that goes from green to red, and a pulsing red **YOU ARE RAIDING THE COMPOUND** once it is full. What fills it: an unsuppressed shot (up to a third of the bar when a soldier is right next to you, less the farther the nearest soldier is, nothing if nobody is within about 18 m), a suppressed shot (a tiny amount, and only with a soldier within about 4.5 m), a grenade or explosion near soldiers, a soldier **finding a body** (half the bar: two found bodies fill it), and any soldier fighting you (fills it in about three seconds). Soldiers within earshot of a shot or blast turn alert and walk over to look. After about 8 seconds of quiet the bar drains (about 25 seconds from full to empty). Only a full bar turns stealth into a raid and calls the reinforcement helicopter; an alert soldier on his own does not. A raid lasts until the next stage starts the bar over. The numbers are the `ALERT_` values in [src/core/Balance.h](src/core/Balance.h).

**Bodies.** A dead soldier is a physics ragdoll: his knees give and he crumples to the floor where he stood, the round only nudging him away from you; next to a wall he slumps against it, at low cover he drapes over it, and a grenade throws him (a body already lying there too). Once still, the body freezes and costs nothing. He lies where he fell for 90 to 120 seconds (picked per body, `BODY_DESPAWN_MIN` / `BODY_DESPAWN_MAX`) before he is cleared away. A soldier who sees one (in his view cone, within about 13 m, with a clear line) calls it out, turns alert, goes to the body and raises the alert bar; each body is found only once. Hide your kills or kill out of sight lines.

Surfaces have their own materials, each a textured 3D surface with bumps that catch the light (a bright, chunky look a bit like Roblox): brick, concrete and plaster walls in several colours, corrugated containers and warehouse roofs, wood planks, diamond plate, paving slabs, asphalt, gravel, grass, carpet, tiles, leafy hedges, glass and water. Windows are real openings with sills, frames and glass that reflects the sky (and glows warm at night); a broken pane leaves a hole. Cars have bodies, glass cabins and wheels; drums are round with hoops; racks have shelves of boxes. Floors carry markings (road lines, parking bays, hazard stripes, carpets, stains), and outdoor zones have open sky with drifting clouds, a sun and stars at night.

## Models

Nearby crates, barrels, desks, planters, small boulders, trees, barriers, street lamps and shelves now use reduced 3D scans with their own color textures; distant objects use lighter detail. The 43 Poly Haven CC0 assets and their sources are listed in [assets/models/world/SOURCES.md](assets/models/world/SOURCES.md). Live enemies and the third-person player use a decimated MakeHuman full body with a 15-bone rig, plate carrier, pack and helmet. The GPU bends the mesh and draws it in the world lighting, depth and shadow passes; each soldier keeps its own uniform, gear and skin colors. Physics ragdolls, classic rendering and missing-asset fallback retain the previous procedural model, which also uses the MakeHuman face at close range. See [assets/models/soldier/SOURCES.md](assets/models/soldier/SOURCES.md).

The guns in your hands are drawn with real depth and per-pixel lighting: machined parts have bevelled edges that catch the light, blued steel and polymer show highlights (wood a softer sheen), round parts are smooth, and edges are anti-aliased. Silhouettes are cut from real outlines instead of stacked blocks: a collapsible M4 stock with cheek rest and sloped toe, a lower receiver with a flared magazine well, a trigger guard and curved trigger in front of a contoured pistol grip (finger groove, backstrap hump), wooden stocks that drop to a heel (the AK-74 laminated stock with its real comb drop, hollow belly, side grooves and butt plate), a precision stock with a cheek piece, a skeleton machine-gun stock, an AK receiver of its own (rounded ribbed dust cover, bolt handle and long safety lever on the right), a tube red dot with turrets that you look through, and pistol grips with finger grooves, a beavertail and stippled panels. Rails, M-LOK handguard, ribbed magazine, optic, flash hider, suppressor can and gloved hands and fingers as before. Aiming down the sights, the support hand is drawn under the gun (so racking a shotgun pump never looks like pulling on the sight). Reloading is animated so you can see the ammunition go in: the gun swings round about the grip, raised and turned to show its left side, so the magazine well is on screen; the off hand pulls the magazine out and drops it, brings a fresh one up (its top rounds, brass cases and copper bullets, showing at the feed lips) and seats it, then racks the charging handle / AK bolt handle / pistol slide, and the gun swings back (shotgun: one shell per round being loaded, each pushed into the loading port, and the pump racked afterwards only if the gun was empty; revolver: the cylinder swings out on its crane, the ejector pushes the spent cases out and they fall, and a round goes into each empty chamber in turn; M24: the bolt handle turns up, comes back and goes home after every shot). `make gunview` takes `--reload 0..1` to render a frame of it (the game takes `--screenshot out.png --reload 0..1 --frames 2`). The soldier model, used for enemies, third person and the Character tab preview, is a **real 3D figure** seen from any angle, not a flat sprite. It has jointed legs and arms (knees and elbows bend, the hands stay on the rifle, and the legs swing with the walk), a camouflage pattern on the uniform (soft blotches in the uniform's three colours), a plate carrier with three magazine pouches, radio and hydration tube, knee pads, boots, a helmet with headset and boom microphone (or a boonie, beanie, FAST, ballistic or visored helmet), face gear, night-vision tubes and a pack. It is lit by the sun or the room light and shaded smoothly on round parts. Close-up soldiers carry the same detailed M4 model as your own, and their head, body and helmet are built with twice the sides, so they read round. **Walking and running are animated:** the legs step with the ground they cover (so feet do not slide), the hips ride over the foot that is down and the shoulders turn against the stride. Running is a different gait, not a faster walk: longer, higher strides with the heel kicking up behind, the body leaning in, a soldier's rifle carried higher across the chest and bouncing (or held on target while the legs run). **The rifle has weight:** at low ready it sags and rides each step, the body leans back a touch against it, and shouldered the muzzle never holds dead still. Standing still, nobody is a statue: they breathe, sway, and shift their weight from one leg to the other, the other knee relaxed. `make soldierview` renders a sheet of these poses without a window. **Level of detail:** a soldier close up (taller than 160 pixels on screen) is built with six times the sides on every round part, bevelled edges on the gear, fingers on the gloves, laces on the boots and a chin strap (about 28,000 polygons, eight times the old close-up figure; only the two nearest soldiers get it); at middle distance he has twice the sides, and far away a cheap plain figure, so a crowd in the distance costs little. Crouching bends the knees and tips the body forward, leaning tilts it, and the shouldered rifle follows your aim up and down; from behind it is aimed at the crosshair. A dead soldier is drawn from his ragdoll skeleton (legs, torso, head and arms where its joints lie, the rifle dropped beside him). The Character tab shows your soldier slowly turning so you can see the gear from every side. Grenades are drawn from their 3D models (frag, flashbang, decoy) and tumble in flight. In third person the camera slides in toward the player instead of passing through a wall behind them.

## Audio

Enemy riflemen, machine gunners and snipers each use their own recorded gunshot set.

Audio is positional: stereo pan from the bearing, distance falloff, softer from behind. Sound through walls and closed doors plays a **low-pass filtered copy** of the sample, so it really sounds muffled.

**Gunfire** is a different sound for each weapon class (rifle, light machine gun, SMG, pistol, revolver, shotgun, sniper, and a soft suppressed rifle / pistol): a sharp crack, a low body thump, bolt or slide action and falling brass, then a tail that depends on where the shooter stands. Indoors it is a dense room reverb; outdoors it is a ground slap with a few echoes off distant walls. Every shot picks one of several variants and a slightly different pitch. Enemy gunfire from far away or out of sight uses a dull, delayed distant recording.

**Footsteps** depend on the surface under the feet, for you and for every soldier: concrete and asphalt, gravel (the yard), grass (the courtyard patches), wood (upper floors), metal (stairs, manhole covers, warehouse hazard stripes), carpet, tile (ground-floor interiors) and puddles when it rains. Crouching, walking and sprinting differ in loudness and pitch, and the surface changes it too (carpet and grass are soft, metal and gravel carry). This is audio only: how far soldiers hear you is unchanged and follows your stance as before. A hit on a soldier's head sounds higher and louder than a body hit, and the classic hit marker turns gold with a pip above it (red when it kills). Hit markers, the fire-selector click, lockpicking, breaking glass and lamps are samples too.

You hear enemy footsteps (walking, running, sneaking), gunfire (near and distant samples), reloads, pain and death cries, shouted callouts, radio chatter from squad mates' radios, and doors. Cooldowns and limits stop it becoming a wall of sound. At most **3 enemy voice lines** play at once (callouts, radio chatter, pain and death cries): a new line is dropped when three are playing unless it outranks one of them (death and pain cries and spotting you beat callouts, which beat radio chatter; at equal rank a clearly closer speaker wins), and one soldier never talks over himself.

Every sound file now comes from api.openverse.org (freesound recordings, CC0 and CC-BY, chosen by title and tags) through [tools/openverse_search.py](tools/openverse_search.py) and [tools/fetch_openverse_sounds.py](tools/fetch_openverse_sounds.py): gunshots (rifle, AK-47, MP5, 9 mm pistol, revolver, shotgun, bolt-action sniper, suppressed pistol and rifle), reloads, pump, dry fire, hit marker, explosion, thunder, doors, glass, lockpicking, pain and death cries, radio static, footsteps on all eight surfaces, and the tones that used to be synthesised in code (menu and fire-selector click, night-vision toggle, medkit chime, stage and mission jingles, the rain loop). Gunshots are mixed in layers by [tools/make_punchy_guns.py](tools/make_punchy_guns.py): a sharp crack, a low thump, light saturation and compression, a quiet recorded bolt clack, and a tail for where it is heard (room slap indoors, echoes outdoors, a low rolling tail far away); their loudness is matched to the previous set. The enemy callouts and radio lines are still Kenney's CC0 voiceover. If a file is missing the old synthesised tone plays instead. Sources, authors and licences (including the CC-BY credits) are in [assets/sounds/OPENVERSE_CREDITS.md](assets/sounds/OPENVERSE_CREDITS.md). The levels and the match of each sound to its name have been checked by title, tags, length and spectrum, not by ear, and the flashbang is a placeholder explosion because Openverse has no real flashbang recording. The flashbang is a sharp firecracker bang with an echo, the three hit-marker ticks are three different recordings, and suppressed shots have a muffled far version for soldiers (and you) hearing them from a distance.

The rain is a synthesised noise loop (indoors the falling rain is hidden and the loop is muffled) and thunder is reshaped from an explosion recording. Each gunfire and footstep clip ships once, in `assets/sounds/real/`; there is no second fallback copy. See [assets/sounds/ASSETS.md](assets/sounds/ASSETS.md); [tools/process_sounds.py](tools/process_sounds.py) rebuilds them from the downloads.

## How it renders

**Paused screens.** On the pause menu, the backpack, the debrief and settings opened from the pause menu, the game is not running, so its picture is drawn once and kept behind the menu instead of being rendered again every frame (it is redrawn when a setting that changes it, such as the lens or the HUD, is changed there, or when something is dropped from the backpack).

**Frame rate.** The game keeps real time at any frame rate. A frame longer than 1/30 s is simulated in equal sub-steps of at most 1/30 s (up to 8), so at 15 FPS a second of play is still a second, not the old slow motion below 20 FPS. A stall longer than 0.25 s, such as dragging the window, is dropped instead of caught up, and the first frame after a level loads does not run the loading time (`Game::advance`). Movement feels the same at any frame rate too: speeding up and stopping, lean, crouch, aiming down sights, the view bob and sway, and the jump arc reach the same values in the same time (the jump peaks at 0.62 of a wall at any frame rate).

- **World** (floor, ceiling, walls, doors, windows, props): **real 3D polygons on the GPU** (OpenGL 3.3, [src/gfx/World3D.cpp](src/gfx/World3D.cpp)), built from the map by [src/game/GameWorld3D.cpp](src/game/GameWorld3D.cpp). Surfaces use **photo-scanned materials** (CC0 from ambientCG, fetched and reduced to 512×512 by [tools/fetch_textures.py](tools/fetch_textures.py); listed in [assets/textures/SOURCES.md](assets/textures/SOURCES.md)): brick, concrete, plaster, asphalt, paving, grass, gravel, wood planks, tiles, carpet, ceiling tiles, corrugated and diamond-plate steel, rubber and fabric. Each has its real colour, surface relief (normal map) and roughness, at its real size in the world. Brick, wood, grass, asphalt, gravel, paving, tiles, rubber and diamond plate keep their photo colour. Where the game colours a material itself (painted plaster and concrete, carpet, fabric, ceiling tiles, sheet metal), the photo becomes grey detail under that colour, keeping its contrast. On random-looking materials a second, larger sample hides the repeat. Patterned ones (bricks, tiles, planks) get only a slow light-and-dark variation, so no ghost grid appears. **Trees** have a bark trunk (a CC0 bark scan) that flares at the roots and tapers with a slight lean. Five to seven limbs reach up and out, and the crown is made of clusters of leaf cards: flat cards whose leaf shapes are cut out by the texture, turned every way. The crown is see-through and ragged at its edge, lit through by the sun from behind, and it throws dappled shade, not a solid blob. **Hedges** are covered in the same leaf cards over a dense dark core. **Rooms** get ambient occlusion (darker where walls meet the floor and the ceiling, and a soft dark line at the foot of outside walls), crown moulding, power sockets and light switches on top of the skirting, picture rail and notices. Materials without a photo (glass, water, plastic, studded floor, foliage) keep a procedural texture and normal map, lit by the sun with a 2048x2048 shadow map (soft 3x3 filtered edges), sky light, up to 32 nearby lamps, the flashlight, specular highlights and distance fog; puddles reflect the sky. **Glass is see-through:** window panes are drawn in a separate blended pass, faintly tinted and reflecting more of the sky at a glancing angle, so you see the street from inside and into rooms from outside (sunlight passes through them too), and a soldier behind a window shows through it. This is only how it looks: for the soldiers' sight (stealth) an unbroken pane still blocks the view, as before. The frame is drawn at twice the resolution and averaged down, so edges are smooth. The scene is rebuilt only when the world changes (a prop destroyed, a pane broken, a lamp shot out); doors move every frame. Colour and depth are read back so sprites, effects and night vision draw over it exactly as before. The old CPU raycaster is still there (`--classic`), and the game uses it if the GPU path cannot start. Sight, sound and bullets still use the exact DDA grid traversal on the CPU.
- **Soldiers**: 3D models (`buildSoldierModel` in [src/game/SoldierModel.cpp](src/game/SoldierModel.cpp)) drawn by a depth-buffered software rasteriser ([src/gfx/Raster3D.cpp](src/gfx/Raster3D.cpp)) through the same camera as the walls. Every pixel keeps its nearest surface, so limbs, rifle and vest overlap correctly from any side; each pixel is also tested against the world's depth buffer, so a soldier half behind a wall or crate is cut exactly. Edges are supersampled 2x2. Soldiers fade into the distance fog by the same curve as the walls (`env::Look::fogAmount`), so in fog a far figure goes grey with the street behind it instead of standing out as a dark cut-out; his shadow fades with the ground.
- **Everything else** (particles, tracers, gun, HUD, menus): anti-aliased vector geometry on the GPU through `Canvas`, at native resolution on HiDPI/Retina screens.
- **Lens preview without a window**: `make lensview`, then `build/lensview out.png [--outside --time 1 --health 40 --hit 90 --sweat 4 ...]` draws a frame with the CPU raycaster (or `--in shot.png`, a screenshot taken with `--lens 0`) and runs it through a CPU copy of the lens shader with the injury look. The options are listed at the top of [tools/lensview.cpp](tools/lensview.cpp). Keep it in step with the shader.
- **Review tools on the Metal build**: `build/fpsgame-ogre --gunview DIR [options] [ids]`, `--soldierview [out.png [yaw]]` and `--lensview out.png [options]` write the same pictures as `build/gunview`, `build/soldierview` and `build/lensview`, drawn by OGRE (the lens view runs the real game frame through the Metal lens; no `--in`).
- **Lens** ([src/gfx/LensPass.cpp](src/gfx/LensPass.cpp), numbers in [src/core/Lens.cpp](src/core/Lens.cpp)): the world, sprites and the gun in hand are drawn into an offscreen picture at the window's real resolution. A bright-pass copy of it is made at half size and mipmapped, so it can be read blurred by any amount. One GLSL shader then puts the picture on the screen with barrel distortion, colour fringing, glare, the ghost, dust and scratches (a map generated once at start) and the vignette. The HUD and menus are drawn after it, without the lens.

## Project structure

```text
src/
├── main.cpp              # Window, input, screens (menu / play / pause)
├── ai/                   # Pure, unit-tested AI modules:
│   ├── SoundModel        #   dB falloff, radii, wall loss, SoundEvent
│   ├── Awareness         #   unaware / suspicious / alert / combat state machine
│   └── NavGrid           #   walkability, A*, sound flood, cover cells
├── core/                 # Config, Balance, Weapons, Attachments, Cosmetics, Profile and Settings (save files), math, RNG
├── world/                # IRect, Door, MapLayout, MapGenerator (9 layouts, and the outside round them)
├── entities/             # Player, Enemy (+ tactics), Bullet
├── effects/              # Impact, Particle, Ping, SpentStreak, Grenade
├── audio/                # Sample bank (voices, pan, pitch, muffled copies) + tones
├── gfx/                  # Canvas (2D GPU drawing), PixelImage, Model3D (3D parts), Raster3D (depth-buffered 3D figures), World3D + WorldMesh (the GPU world renderer)
├── ui/                   # Start menu (map / loadout / character / gunsmith), pause menu and settings screen
└── game/                 # The Game class, split by concern:
    ├── GameInit.cpp      #   level loading, spawning, actions
    ├── GameSound.cpp     #   sound events, hearing, noise meter
    ├── GameNav.cpp       #   path following, doors, cover / flank / ambush queries
    ├── GameActors.cpp    #   perception, decisions, squad, radio, enemy weapons
    ├── GameCombat.cpp    #   player update, shooting, doors, grenades
    ├── GameWorld.cpp     #   collision, DDA raycast, line of sight, occlusion
    ├── GameFx.cpp        #   positional audio, materials, floor / sky shading
    ├── GameScene.cpp     #   wall columns, low cover, depth clipping
    ├── GameWorld3D.cpp   #   the map turned into 3D meshes, lights and sun for the GPU renderer
    ├── GameActorRender.cpp # placing soldiers in the 3D view, shadows, awareness markers
    ├── SoldierModel.cpp  #   the 3D soldier: jointed body, gear, helmets, rifle
    ├── GameGunRender.cpp #   viewmodels
    ├── GameLights.cpp    #   ceiling lights, street lamps, darkness map
    ├── GameLevels.cpp    #   upper floors and basements, stairs, soldiers moving between floors
    ├── GameStages.cpp    #   sealed gates, section garrisons, objectives, extraction
    └── GameHud.cpp       #   HUD, noise meter, maps, death screen
tests/                    # make test
tools/                    # modelgen/ (the 3D model generator), gunview.cpp and soldierview.cpp (offline model renders), process_sounds.py, process_handling_sounds.py, make_punchy_guns.py, check_sounds.py
assets/                   # Textures and sounds
```

Only `main.cpp`, `audio/`, `gfx/` and `ui/` include raylib. The simulation itself is platform-independent.

version 12.30.2

**First-person gloves:** rifle hands have rounded palms and articulated fingers, raised knuckle pads, and fine material grain; sleeves have small folds instead of a perfectly plain cylinder. The tan glove option can be previewed in a screenshot with `--gloves 1` (0 black, 2 grey, 3 OD green).


**Outdoor visual pass:** the field ground is continuous, its dirt track has a soft edge, and its scrub and earth banks have more varied silhouettes while retaining cover height. This is a further step toward the supplied references; terrain relief and detailed buildings remain open work.

**Visual pass:** outdoor rock formations have fractured silhouettes, grassy ground mixes in gravel patches, hedge cover has a rounder and less saturated crown, and near trees use scanned trunks and selected leaf crowns without opaque cutout cards. Long-gun reloads bring the receiver closer and higher, with added glove pads and seams.


**v11.22.0 world fixes:** soldiers on another floor are hidden by the floor (no more seeing basement enemies through it), the other floor keeps its own floor colours when seen from the stairs, car windows can be shot out, street lamps break on a hit to the upper post, and props and walls have more detail (rounded sandbags, hedges, barrels, desks with drawers, skirting, notices, ears).
