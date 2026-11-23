# R02 · Test linkage and the proposed target split

Measured November 18, 2026 at `5ffa0e8` on the A01 host. Nothing in the game or the build was changed. Phase issue: [#208](https://github.com/raymondtian30/DEADZONE/issues/208).

## Method

`build/tests` links `test_main.o`, all 48 library objects (every `src/**/*.cpp` except `main.cpp`, as `LIB_OBJS` in the [Makefile](../../Makefile)) and the static raylib. [R02-link-probe.py](R02-link-probe.py) relinks the test binary with raylib left out, or with chosen objects removed, and groups the undefined symbols by the object that needs them. The undefined symbols are what each object would need from the removed code. Commands:

```sh
make build/tests
python3 -I docs/ogre/R02-link-probe.py noray
python3 -I docs/ogre/R02-link-probe.py drop gfx/World3D.o gfx/Canvas.o gfx/LensPass.o
python3 -I docs/ogre/R02-link-probe.py drop gfx/World3D.o gfx/Canvas.o gfx/LensPass.o gfx/PixelImage.o \
  ui/Menus.o ui/InventoryScreen.o game/GameActorRender.o game/GameAmmoCheck.o game/GameGunRender.o \
  game/GameHud.o game/GameScene.o
```

The probe uses the source list, not `build/obj`, because `build/obj/game/GameNet.o` is a stale object from a removed source. The Makefile already ignores it.

## Who calls raylib directly

Linking without raylib leaves 100 undefined raylib symbols, used by eight objects:

| Object | raylib symbols | What for |
|---|---:|---|
| `gfx/LensPass.o` | 34 | GPU lens pass (shaders, render textures) |
| `gfx/Canvas.o` | 28 | 2D drawing, fonts, textures |
| `audio/Audio.o` | 22 | raylib audio (miniaudio): device, samples, streams |
| `ui/Menus.o` | 9 | input polling and time |
| `ui/InventoryScreen.o` | 6 | input polling |
| `gfx/World3D.o` | 6 | image loading/resizing, window check, batch flush; the rest is OpenGL |
| `gfx/PixelImage.o` | 4 | image decoding (`LoadImage`) |
| `test_main.o` | 4 | WAV decoding in three sound tests (R05) |

`gfx/World3D.h` itself does not include raylib, so `Game.h` exposes no raylib types. `SoldierGpu.o`, `Raster3D.o`, the model and mesh builders, `world/`, `ai/` and `core/` call no raylib.

## Who reaches the renderer and the 2D canvas

Removing `World3D.o`, `Canvas.o` and `LensPass.o` (the three objects named in #208) leaves 39 undefined symbols in 14 objects. Nearly all of them are `Game` member functions that draw with `Canvas` or drive `w3d::Renderer`:

- **Renderer ownership.** `Game` holds `std::unique_ptr<w3d::Renderer> gpu`. `GameWorld3D.cpp` creates and feeds it (`renderWorldGpu`, 15 `Renderer` methods), `GameScene.cpp` calls `skinReady`, and `Game`'s destructor (`GameInit.o`, `test_main.o`) needs `~Renderer`.
- **Canvas drawing in simulation files.** Besides the presentation files (`GameActorRender`, `GameAmmoCheck`, `GameGunRender`, `GameHud`, `GameScene`), seven mostly-simulation files contain drawing functions: `drawHeli` and `drawRopes` (`GameHeli`), `drawInjuryFallback` (`GameInjury`), `drawWristCompass` and `drawGps` (`GameNavigation`), `applyLeanRoll` (`GameWorld`), `drawObjective`, `drawBanner`, `drawLastEnemies` and `drawExtractionMarker` (`GameStages`), `drawFlashOverlay` (`GameCombat`), and `applyVignette` plus triangle drawing (`GameFx`). `GameFx` also loads the classic wall and floor textures through `loadPixelImage`.
- **Pure helpers in presentation files.** Removing the presentation files as well (third command) shows that simulation code and the tests need helpers that live there: `viewmodelParams`, `viewmodelPose`, `viewmodelDrop`, `viewmodelSetup` and `heldGun` (`GameGunRender`); `depthFor` and `lensParams` (`GameScene`); `enemyCullAngle`, `enemyWallHeight`, `glassOnRay`, `partlyVisible`, `lookForEnemy`, `lookFromProfile` and `drawSoldier3D` (`GameActorRender`). `drawSoldier3D` is called from `drawRopes`.
- **Audio.** `Audio` calls are spread through simulation (`GameCombat`, `GameFx`, `GameHeli`, `GameInit` and others), and `Game` takes an `Audio&`. Audio cannot leave the test link without an audio interface.

## What the tests use

The 427 tests split as follows (a test can appear in several rows):

| Dependency | Tests | Notes |
|---|---:|---|
| `Game` / `GameTest` | 260 | Needs `Audio` and everything `Game`'s objects reference |
| No `Game` at all | 167 | Pure `ai/`, `core/`, `world/`, model and raster tests |
| Model builders and CPU raster (`m3::`, guns, attachments, glTF, `Raster3D`, `WorldModel`) | 40 | No raylib |
| `w3d::` data types (`MeshData`, etc.) | 13 | Data only; no `Renderer` calls |
| `MainMenu` / `SettingsMenu` | 12 | Layout and hit-testing; the objects poll raylib input |
| raylib WAV decoding | 3 | R05 |
| `soldiergpu::` | 2 | CPU skinning data; `SoldierGpu.cpp` includes `Game.h` (R03) |
| `Audio` constructed directly | 1 | Sound asset synthesis |

No test calls `Canvas`, a `Renderer` method, `render`, `renderWorldCpu` or `renderWorldPixels`, the only paths to `renderWorldGpu`, which constructs the `Renderer`. By source search, the renderer is linked but not run by the tests; this was not confirmed with a debugger.

## Proposed split

| Library | Contents | Links raylib |
|---|---|---|
| `SIM_OBJS` | `ai/`, `core/`, `world/`, and the simulation parts of `game/` | No |
| `MESH_OBJS` | `gfx/Model3D`, `Raster3D`, `GltfLoader`, `GunModels`, `AttachModels`, `WorldModel`, `WorldMesh`, `SoldierGpu` (after R03), `game/SoldierModel`, the mesh-building half of `GameWorld3D`, and new `Game` helper files (below) | No |
| `AUDIO_OBJS` | `audio/Audio` | Audio module only; no window or GPU context |
| `RENDER_OBJS` | `gfx/World3D`, `Canvas`, `LensPass`, `PixelImage`, the presentation files, and a new `GameWorldGpu.cpp` holding `renderWorldGpu` and the GPU uploads | Yes |
| `UI_OBJS` | `ui/Menus`, `ui/InventoryScreen` | Yes (input) |

Targets: `build/fpsgame` and the web build link everything. `build/tests` links `SIM`, `MESH` and `AUDIO` with `test_main.o`. The 12 menu tests move to a second binary, `build/uitests`, that links everything; `make test` runs both. The viewers (`gunview`, `soldierview`, `lensview`) include raylib and `Game.h` and keep linking everything; R04 checks each target's inputs separately (S23-1).

Accepted exception until P13: `build/tests` keeps raylib's audio for `Audio`. It opens no window and no GPU context. P13's direct miniaudio adapter can remove it.

## Work this adds before R06

These come from the probes above and are proposed as child blocks:

- **R03a** Move the pure helpers listed above out of `GameGunRender`, `GameScene` and `GameActorRender` into non-drawing files (for example `GameViewmodel.cpp` and `GameVisibility.cpp`). Check: the third probe no longer reports them.
- **R03b** Move the drawing functions out of `GameHeli`, `GameInjury`, `GameNavigation`, `GameWorld`, `GameStages`, `GameCombat` and `GameFx` into presentation files, and move the classic texture loading next to the classic renderer. Check: simulation objects reference no `Canvas` or `loadPixelImage` symbol.
- **R03c** Hide `w3d::Renderer` behind a small interface with an inline virtual destructor, created by the render library and absent in tests. Move `renderWorldGpu` and the GPU uploads into `GameWorldGpu.cpp`. Check: no simulation or mesh object references a `w3d::Renderer` symbol.
- **R03d** Move the 12 menu tests into `tests/ui_main.cpp` and add `build/uitests` to `make test`. Check: test counts before and after add up, and both binaries pass.

Each move is behavior-neutral and leaves `make test` green. R04 then partitions the source lists, R05 removes the WAV dependency and R06 wires `build/tests` to `SIM`, `MESH` and `AUDIO`.
