# FPS Game

A raycasting FPS written in **C++17** with **[raylib](https://www.raylib.com/)**.
Previously Java (Swing, then libGDX); version 3.x was the last Java release.

## Requirements

- A C++17 compiler (Apple clang, GCC or Clang)
- raylib 5.5+ (tested with 6.2)
  - macOS: `brew install raylib` (linked statically, so the built game runs without Homebrew)
  - Linux: install raylib so that `pkg-config raylib` works

## Build & run

```bash
./build.sh      # or: make
./run.sh        # builds if needed, then launches build/fpsgame
```

`./run.sh --screenshot out.png [--frames N]` renders N frames (default 120)
without input, saves the last one, prints average CPU time per frame and
exits. Useful for checking rendering changes.

## Controls

| Key | Action |
|---|---|
| WASD / mouse | Move / look |
| Left mouse, Space | Fire |
| Right mouse | Aim down sights |
| Shift / C | Sprint / crouch |
| Q / E | Lean left / right |
| 1 / 2 | Rifle / pistol |
| V | Rifle fire mode (auto / burst / semi) |
| R | Reload |
| F | Kick door |
| 3 | First / third-person camera |
| M | Big map |
| N | New random map (also respawns) |
| Esc | Quit |

## How it renders

- **World** (floor, ceiling, walls, doors): software raycaster on the CPU,
  one ray per screen column, split across all CPU cores. The frame is
  uploaded to one reused GPU texture.
- **Everything else** (enemies, particles, tracers, gun, HUD): drawn on the
  GPU as anti-aliased (4x MSAA) vector geometry through `Canvas`, a small
  `Graphics2D`-style API on top of raylib's `rlgl`. Text and shapes render at
  native resolution on HiDPI/Retina displays.

## Project structure

```text
src/
├── main.cpp              # Window, input, frame loop (raylib)
├── core/                 # Config + palette, math helpers, RNG, parallelFor
├── world/                # IRect, Door, MapGenerator (ROOMS/MAZE/ARENA/OFFICE)
├── entities/             # Player, Enemy, Bullet
├── effects/              # Impact, Particle, Ping, Tracer
├── audio/                # Sample playback + synthesized effect tones
├── gfx/                  # Canvas (2D GPU drawing), PixelImage (PNG loading)
└── game/                 # The Game class, split by concern:
    ├── Game.h            #   state + declarations
    ├── GameInit.cpp      #   construction, spawning, input actions
    ├── GameFx.cpp        #   sounds, vignette, floor/ceiling shading
    ├── GameWorld.cpp     #   collision, wall grid, raycast, camera math
    ├── GameActors.cpp    #   enemy AI
    ├── GameCombat.cpp    #   shooting, reload, per-frame update
    ├── GameScene.cpp     #   world raycaster + scene composition
    ├── GameActorRender.cpp # enemy sprites
    ├── GameGunRender.cpp #   tracers, impacts, gun viewmodels
    └── GameHud.cpp       #   HUD, compass, minimap, big map
assets/                   # Textures and sounds
```

Only `main.cpp`, `audio/`, and `gfx/` include raylib; the simulation code
is platform-independent.

version 5.2.0
