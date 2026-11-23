# V12 · Clean macOS packaging and startup

The Metal build now packages as a self-contained app, `build/package/DEADZONE.app`, which starts with the build
trees out of the way.

## What changed

- **`src/platform/ogre/OgrePaths.h`.** At startup (`ogrepaths::enterBundle`, first thing in `main`): if there is no
  `assets` folder in the working directory but the executable's `../Resources/assets` exists, the game is packaged.
  Then the relative output paths on the command line (the value after `--screenshot`, the viewers' first argument)
  are made absolute against the starting directory, and the working directory becomes `Contents/Resources`, so every
  `assets/...` path in the game resolves inside the bundle. Packaged, OGRE's HLMS templates come from
  `Resources/ogre-media` instead of the compiled source-tree path, the Metal plugin from
  `Contents/Frameworks/RenderSystem_Metal.dylib`, and generated texture variants go to
  `~/Library/Caches/DEADZONE/ogre-textures` instead of `build/ogre-textures`. Unpackaged, nothing changes.
- **`tools/package_ogre_mac.sh`** (with `OGRE_SOURCE`, `OGRE_BUILD`, after `make ogre`): copies the game,
  `libOgreMain`, `libOgreHlmsPbs`, `libOgreHlmsUnlit`, the Metal plugin, SDL2 (Homebrew's sdl2-compat) and SDL3 (which
  sdl2-compat loads from `@loader_path`) into `Contents/Frameworks`; the assets and OGRE's `Hlms/Common`, `Pbs` and
  `Unlit` into `Contents/Resources`; writes `Info.plist`; removes every build-tree rpath, adds
  `@executable_path/../Frameworks`, points SDL2 at `@rpath`, gives each library an `@rpath` id, fails if any
  reference outside `/System`, `/usr/lib` or the bundle remains, and signs everything ad hoc. 137 MB.
- `make ogre-package` runs it.

## Startup with the dependencies absent

The OGRE build and source tree (`~/Developer/deadzone-ogre-spike`, which holds the engine libraries, the plugin and
the compiled HLMS media path) were renamed away for the run; the game was started from `/tmp` (no `assets` there)
with an empty environment apart from `HOME` and `PATH`, and `DYLD_PRINT_LIBRARIES=1`:

```sh
cd /tmp && env -i HOME=$HOME PATH=/usr/bin:/bin DYLD_PRINT_LIBRARIES=1 \
  <repo>/build/package/DEADZONE.app/Contents/MacOS/fpsgame-ogre \
  --screenshot v12-packaged.png --layout 0 --seed 1 --center --yaw 0.6 --frames 60 --fixed-step
```

- Exit 0; `/tmp/v12-packaged.png` written (2400 x 1600). The OGRE log shows the plugin unloading from
  `DEADZONE.app/Contents/Frameworks/RenderSystem_Metal.dylib`.
- dyld loaded 1,383 images; every one outside `/System` and `/usr/lib` came from the bundle: `fpsgame-ogre`,
  `RenderSystem_Metal.dylib`, `libOgreMain.3.0.dylib`, `libOgreHlmsPbs.3.0.dylib`, `libOgreHlmsUnlit.3.0.dylib`,
  `libSDL2-2.0.0.dylib`, `libSDL3.dylib`. Nothing from Homebrew or the build trees.
- The texture cache was created in `~/Library/Caches/DEADZONE/ogre-textures` (12 files).
- The frame is identical to the developer build's with the same arguments (mean difference 0.0 over every pixel).
  [Side by side](V12-packaged.jpg).
- The developer build still runs from the repository (`--fog-check` exits 0) and `make test` passes.

## Not covered

Notarisation and a hardened-runtime signature (needed to hand the app to other Macs without Gatekeeper prompts), a
first launch with an empty Metal shader cache timed for A10 P6, and launching by double-click (the app starts a
menu session, which was not driven here).
