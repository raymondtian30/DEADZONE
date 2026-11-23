# V10 · Clean Linux build (deferred)

**Deferred: no Linux machine (owner, 2026-11-23). Tracked with F06c and V11 in
[#238](https://github.com/raymondtian30/DEADZONE/issues/238).** Nothing here has been run; cross-compiling or a
macOS GL3Plus build does not count (the plan's rule).

## What exists for it

- The renderer choice for Linux: GL3Plus over GLX ([S20](S20-linux.md)); Vulkan not selected.
- GLSL pieces generated from the Metal ones (`tools/ogre_glsl_pieces.py`, F06a) and run on Apple's GL 4.1 through
  `make ogre-gl` (F06a/F06b), which shares the GL Canvas and lens (`GlCanvas.mm`).
- Missing: a Linux game build script. `tools/build_ogre.sh` links Metal and Cocoa; `tools/build_ogre_gl.sh` builds
  the macOS GL fixture harness, not the game.

## Commands to run on the Linux host

```sh
# 1. Engine: the pinned OGRE-Next v3.0.0 with GL3Plus/GLX only (S20)
git clone https://github.com/OGRECave/ogre-next && git -C ogre-next checkout 75643c3997f5b6d2aa1d7bd8400b9be6736d9908
cmake -S ogre-next -B gl3plus -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DOGRE_BUILD_RENDERSYSTEM_GL3PLUS=ON -DOGRE_GLSUPPORT_USE_GLX=ON \
  -DOGRE_BUILD_RENDERSYSTEM_METAL=OFF -DOGRE_BUILD_RENDERSYSTEM_VULKAN=OFF -DOGRE_BUILD_SAMPLES2=OFF
cmake --build gl3plus
# 2. Record: distro, compiler (c++ --version), GPU and driver (glxinfo -B), session type ($XDG_SESSION_TYPE),
#    gl3plus/CMakeCache.txt
# 3. Game: make test (headless, must already pass), then the Linux game target (to be written: the game's
#    OgreWorld/WorldListener/GlCanvas path with SDL2 + GL3Plus, as build_ogre_gl.sh but linking main.mm's game loop)
# 4. Launch from another working directory with development paths unset; ldd on the executable and the GL3Plus
#    plugin; readelf -d for RUNPATH; keep the OGRE log
```

Then V11 (rendering, input, screenshots, audio on that host) and F06c (lamps, shadows and game captures against
Metal).
