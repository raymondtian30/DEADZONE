# FPS Game

A top-down 2D raycasting FPS written in Java (Swing).

## Project Structure

```text
FPS Game/
├── src/                    # All Java sources (package `com.fpsgame`)
│   └── com/fpsgame/
│       ├── FPSGame.java    # Thin entry point (extends GameShell)
│       ├── GameBase.java     # Settings, state fields, init (abstract base)
│       ├── GameFx.java       # Sound + texture/post helpers
│       ├── GameWorld.java    # Collision, raycast, camera/lean math
│       ├── GameActors.java   # Enemy AI helpers
│       ├── GameCombat.java   # Shooting, reload, main update
│       ├── GameScene.java    # World render + third-person avatar
│       ├── GameActorRender.java # Enemy rendering (largest unit)
│       ├── GameGunRender.java   # Tracers + gun viewmodels
│       ├── GameHud.java      # HUD, compass, minimap/bigmap
│       ├── GameShell.java    # Game loop, input, main()
│       ├── effects/        # Visual/audio feedback (Impact, Particle, Ping, Tracer)
│       ├── entities/       # Gameplay actors (Bullet, Enemy, Player)
│       └── world/          # Level data (Door, MapGenerator, RayHit)
├── assets/                 # Images, sounds, maps (future use)
├── docs/                   # Design notes and documentation
├── lib/                    # Third-party jars (future use)
├── out/                    # Compiled `.class` files (generated, not committed)
├── build.sh                # Compiles everything in `src/` into `out/`
└── run.sh                  # Builds if needed, then launches the game
```

## Requirements

- Java 17+ (tested with Java 25)

## Build

```bash
./build.sh
```

## Run

```bash
./run.sh
```

Or manually:

```bash
javac -encoding UTF-8 -d out $(find src -name "*.java")
java -cp out com.fpsgame.FPSGame
```

## Packages

| Package | Contents |
|---|---|
| `com.fpsgame` | `FPSGame` — game loop, rendering, input, entry point |
| `com.fpsgame.effects` | `Impact`, `Particle`, `Ping`, `Tracer` |
| `com.fpsgame.entities` | `Bullet`, `Enemy`, `Player` |
| `com.fpsgame.world` | `Door`, `MapGenerator`, `RayHit` |



version 2.1.0
