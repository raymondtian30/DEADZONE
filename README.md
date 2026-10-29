# FPS Game

A tactical stealth raycasting FPS written in **C++17** with
**[raylib](https://www.raylib.com/)**. What you make noise with matters as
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
```

The game opens on a start menu: pick a map (or Random) and press **Deploy**.
**Esc** in game opens the pause menu (resume / restart map / main menu / quit).

Screenshot and testing flags skip the menu:

| Flag | Effect |
|---|---|
| `--screenshot out.png [--frames N]` | Render N frames without input, save the last one, print CPU time per frame, exit |
| `--layout N` | 0 compound, 1 warehouse, 2 office, 3 town |
| `--seed N` | Reproducible map and AI randomness |
| `--yaw RAD`, `--frame-enemy`, `--fit-suppressor`, `--menu` | Camera / scene setup for screenshots |

## Controls

| Key | Action |
|---|---|
| WASD / mouse | Move / look |
| Left mouse, Space | Fire |
| Right mouse | Aim down sights |
| Shift / C | Sprint (loud) / crouch (quiet, hides behind waist-high cover) |
| Q / E | Lean left / right |
| 1 / 2 | Rifle / pistol |
| V | Rifle fire mode (auto / burst / semi) |
| T | Fit / remove the rifle suppressor (takes about a second; rifle only) |
| G | Throw a frag grenade (3 per life; hand throw animation) |
| X | Open a door quietly; **hold** to pick a locked door |
| F | Kick a door (fast, loud, staggers whoever is behind it) |
| R | Reload |
| 3 | First / third-person camera |
| M | Big map (replaces the corner map while open) |
| N | New map (also respawns) |
| Esc | Pause menu |

## Stealth and sound

Every action creates a **sound event**. Each event has a position, a level in
gameplay dB, a category, a lifetime, and the radius beyond which nobody can
hear it.

| Action | dB |
|---|---|
| Crouch step / walk step / sprint step | 20 / 36 / 64 |
| Lockpick click / quiet door / reload | 14 / 28 / 44 |
| Suppressed rifle shot | 62 |
| Door kick | 92 |
| Pistol / rifle | 112 / 120 |
| Grenade | 140 |

- **Propagation:** loudness falls with distance. An enemy hears the louder of two routes. One is the open-air route around obstacles, a Dijkstra flood over the navigation grid computed once per event, where closed doors add distance. The other is the straight route through the walls, losing 16 dB per wall and 14 dB per closed door. A shot in a closed room carries down the corridor through the doorway, faintly through one wall, and not at all three rooms away.
- **Hearing:** each enemy's threshold depends on its personality and how alert it is. Faint, distant sounds are placed only roughly.
- **Noise meter (HUD):** shows the current level in dB, colour-coded green, yellow, orange and red, with the source (WALKING, SPRINTING, GUNFIRE, GRENADE…), a pulse on loud events, and a **HEARD** / **ALERTED** warning when an enemy registered you. It never shows where they are.

## Enemy AI

Enemies move through four awareness states. Each step down takes time: they stay on edge after an alert.

1. **Unaware:** patrol a route, or hold a sentry post and scan.
2. **Suspicious:** freeze, turn toward the noise or glimpse, then investigate it cautiously and check nearby spots. Stalker types quietly **follow** a noise that is moving away.
3. **Alert:** search the last known position, favouring places hidden from it. They react faster and see wider and further.
4. **Combat:** identified by sight (never through walls). They shout, **radio up to four squad mates** with an approximate position, keep moving, take cover with a line of fire, lay suppressive fire on the corner you vanished behind, then hunt your last known position.

Squad tactics are re-evaluated every second. One enemy keeps you busy while up to two **flank** wide, from opposite sides, on routes that avoid your view. Cautious ones **ambush** doorways ahead of where you are heading.

There are four personalities, each with its own hearing, sight, aim, speed, range and tactics: **Aggressive**, **Cautious**, **Flanker** and **Sentry**.

Navigation uses A* on a 40-unit grid, with a per-frame path budget, string-pulled paths and stuck recovery. Enemies open doors on their route, which is audible.

All tuning values (dB levels, hearing, reaction times, ranges, accuracy, squad sizes, suppressor) live in [src/core/Balance.h](src/core/Balance.h).

## Maps

There are four randomised layouts, each built from buildings with several entrances, rooms split so every room is reachable, and cover placed with clearance from doorways.

- **Compound:** a walled base. A parade ground, offices, barracks, a warehouse and motor pools are laid out on a ring road.
- **Warehouse:** a racked hall with long aisles and cross aisles, a staging area, an office annex, a container yard and a gate checkpoint.
- **Office:** a corridor grid with furnished offices, cubicle floors and an open-air atrium.
- **Town:** a street grid of brick buildings with alleys, plazas, car parks and zebra crossings.

The raycaster supports **variable-height obstacles**, and you can see their top faces from above:

| Obstacle | Height (fraction of floor to ceiling) |
|---|---|
| Crates, sandbags, jersey barriers | 0.3 |
| Cars | 0.36 |
| Cubicle partitions | 0.4 |
| Pallet racks | 0.82 |
| Shipping containers | 0.72 (some stacked to full height) |

Low cover blocks bullets and sight only below its height. Crouching behind waist-high cover hides and protects you; standing does not.

Surfaces have their own materials: brick with windows, painted plaster with whiteboards, corrugated containers, cars, sandbags and planters. Floors carry markings (road lines, parking bays, hazard stripes, carpets, stains), and outdoor zones have open sky.

## Models

Rifle and pistol viewmodels are built from shaded parts (rails, M-LOK handguard, ribbed magazine, optic, flash hider, suppressor can) with gloved hands and fingers. The soldier model, used for enemies and in third person, has a front, side and back view. From behind, the rifle is shouldered and aimed at the crosshair. Grenades are drawn as a frag grenade (grid body, fuze, lever, pin ring) that tumbles in flight. In third person the camera slides in toward the player instead of passing through a wall behind them.

## Audio

Audio is positional: stereo pan from the bearing, distance falloff, softer from behind. Sound through walls and closed doors plays a **low-pass filtered copy** of the sample, so it really sounds muffled.

You hear enemy footsteps (walking, running, sneaking), gunfire (near and distant samples), reloads, pain and death cries, shouted callouts, radio chatter from squad mates' radios, and doors. Cooldowns and limits stop it becoming a wall of sound.

Sounds come from CC0 sources. See [assets/sounds/ASSETS.md](assets/sounds/ASSETS.md); [tools/process_sounds.py](tools/process_sounds.py) rebuilds them from the downloads.

## How it renders

- **World** (floor, ceiling, walls, doors, low cover): a software raycaster on the CPU, one ray per screen column, split across all cores. The grid is traversed with an exact DDA (stepping cell by cell) instead of fixed-step marching. A per-pixel depth buffer clips sprites against nearer scenery.
- **Everything else** (soldiers, particles, tracers, gun, HUD, menus): anti-aliased vector geometry on the GPU through `Canvas`, at native resolution on HiDPI/Retina screens.

## Project structure

```text
src/
├── main.cpp              # Window, input, screens (menu / play / pause)
├── ai/                   # Pure, unit-tested AI modules:
│   ├── SoundModel        #   dB falloff, radii, wall loss, SoundEvent
│   ├── Awareness         #   unaware / suspicious / alert / combat state machine
│   └── NavGrid           #   walkability, A*, sound flood, cover cells
├── core/                 # Config, Balance (all tuning), math, RNG, parallelFor
├── world/                # IRect, Door, MapLayout, MapGenerator (4 layouts)
├── entities/             # Player, Enemy (+ tactics), Bullet
├── effects/              # Impact, Particle, Ping, Tracer, Grenade
├── audio/                # Sample bank (voices, pan, pitch, muffled copies) + tones
├── gfx/                  # Canvas (2D GPU drawing), PixelImage
├── ui/                   # Start menu and pause menu
└── game/                 # The Game class, split by concern:
    ├── GameInit.cpp      #   level loading, spawning, actions
    ├── GameSound.cpp     #   sound events, hearing, noise meter
    ├── GameNav.cpp       #   path following, doors, cover / flank / ambush queries
    ├── GameActors.cpp    #   perception, decisions, squad, radio, enemy weapons
    ├── GameCombat.cpp    #   player update, shooting, doors, grenades, suppressor
    ├── GameWorld.cpp     #   collision, DDA raycast, line of sight, occlusion
    ├── GameFx.cpp        #   positional audio, materials, floor / sky shading
    ├── GameScene.cpp     #   wall columns, low cover, depth clipping
    ├── GameActorRender.cpp # soldier model, awareness markers
    ├── GameGunRender.cpp #   viewmodels, suppressor animation
    └── GameHud.cpp       #   HUD, noise meter, maps, death screen
tests/                    # make test
tools/                    # process_sounds.py
assets/                   # Textures and sounds
```

Only `main.cpp`, `audio/`, `gfx/` and `ui/` include raylib. The simulation itself is platform-independent.

version 6.1.0
