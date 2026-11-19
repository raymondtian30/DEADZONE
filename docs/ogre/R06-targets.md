# Legacy build and test inputs after R06

Verified on macOS on November 18, 2026. R04 replaced recursive source discovery with explicit simulation, mesh, audio, rendering and UI lists. R05 moved three decoder tests into their own executable. R06 removed the rendering and UI lists from the simulation test executable.

| Make target | Compile and link inputs | Dependency check |
| --- | --- | --- |
| `build/fpsgame` | 56 legacy library sources and native main | Host raylib |
| `build/gunview`, `build/lensview`, `build/soldierview` | 56 legacy library sources and the corresponding tool main | Host raylib |
| `build/uitests` | 56 legacy library sources and ui_main | Host raylib |
| `build/tests` | 29 simulation, 10 CPU mesh, one audio and test_main | Host raylib for Audio |
| `build/soundtests` | sound_main only | Host raylib for WAV decoding |
| `web` | 56 legacy library sources and main, compiled with em++ for PLATFORM_WEB | Web raylib archive |
| Optional OGRE | No production build rule yet | P00 gates introduction at P02 |

At R04, forced dry runs matched each compile output to a link input. Unlisted temporary C++ sources in the game and graphics directories appeared in none of the seven then-existing targets. Native and mixed native/web goals rejected a missing host raylib prefix. With that same prefix, a real web build produced HTML, JavaScript, WASM and preloaded data using the cached web raylib archive. Browser execution was outside this check.

A fresh R06 `make build/tests` compiled precisely 41 objects. Symbol inspection found no concrete world renderer, renderer factory, GPU submission, Canvas, lens pass or menu implementation in the headless executable. Touching the renderer source in a Make dry run scheduled the UI link and left the simulation binary current.

On macOS the static raylib archive and its native frameworks still appear on the link line. The simulation calls Audio, which imports raylib audio functions. The archive also contributes symbols such as InitWindow and LoadWave to the executable. P13 owns the direct miniaudio adapter. The WAV fixture tests themselves run in a separate process using the production codec without initializing a window or audio device.

To inspect the simulation and graphics inputs individually, run:

```sh
make -Bn build/tests
make -Bn build/uitests
make -Bn build/soundtests
make -Bn web RAYLIB_PREFIX=/missing
make -n -W src/gfx/World3D.cpp build/tests build/uitests
```
