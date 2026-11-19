# Native platform contracts

The application owns the window/input adapter, renderer, audio device and asset services. The C++17 contracts live in [Platform.h](../../src/platform/Platform.h) and [Audio.h](../../src/audio/Audio.h). The existing Audio facade owns its implementation. Game code can continue to use sample IDs, tone generation, voice pools, rain and master volume when P13 supplies the miniaudio implementation.

SDL owns the parent window and event pump on the main thread. The Metal renderer borrows the native parent and owns the attached OGRE window, drawable and swap. Poll once per frame. Held controls use the game's InputState. Press and release edges, wheel and relative motion last one poll. Pointer positions use logical window units. On focus loss release capture, clear held controls and motion, and discard the first relative delta after recapture. Read logical and drawable sizes together after a resize or display change.

Image decode and completed screenshot readback transfer an owning top-down RGBA8 buffer to the caller. The renderer chooses the upload color space. Read the drawable-sized composed frame after UI and before present, retaining its source until the GPU copy completes. PNG encoding consumes the resulting CPU image. Read or decode failure returns an empty optional, and write failure returns false.

Canvas owns the loaded regular/bold faces. Each face owns its font bytes, returns logical measurements and rasterizes glyph coverage at the selected DPI. The renderer owns atlas textures. A DPI change requires a new face size and atlas. A missing face returns a null pointer so the caller can try its fallback.

## Shutdown and failed initialization

1. Stop polling, submitting frames and scheduling sounds. Detach game and UI callers.
2. Stop voices and quiesce mixer callbacks before freeing PCM and closing the audio device.
3. Finish outstanding GPU copies. Release Canvas faces, atlases, scene resources and compositor while the renderer is alive.
4. Destroy the OGRE render window and root while the SDL parent still exists.
5. Release capture, destroy the SDL window and quit SDL. On partial startup unwind only acquired resources in the same dependency order.
