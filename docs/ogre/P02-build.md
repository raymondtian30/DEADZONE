# Optional native Metal build

Install SDL2 2.26 or newer with `brew install sdl2` for the native window. On Apple Silicon, use the [pinned engine and dependency build](spike-inputs/README.md#command-line-tools-recipe). From the game checkout, point these two variables at that engine source and its Ninja build. Both paths may contain spaces.

```sh
export OGRE_SOURCE="$HOME/Developer/deadzone-ogre-spike/engine"
export OGRE_BUILD="$HOME/Developer/deadzone-ogre-spike/metal-ninja"
make ogre
build/fpsgame-ogre
```

The recipe checks the v3.0.0 commit and the build's CMake source and Metal settings before linking. The executable uses the build tree's dylibs at runtime. Keep that build tree available. Native raylib, tests, viewers and web continue to use their existing Make targets.

## Isolation check

Built into a fresh output directory on the M3 with macOS filesystem sandbox rules denying reads of the OGRE scratch tree and Homebrew's SDL2/SDL3 installations. Test reads of the actual SDK headers failed. Both OGRE environment variables were unset. The Emscripten tools retained access to their own bundled port descriptions and JavaScript libraries. The native game, all viewers and the test binaries linked without SDL or OGRE dylibs. The web build produced HTML, JavaScript, WebAssembly and the preloaded asset bundle.

With SDK access restored, the optional executable loaded the Metal plugin and shut down. A missing source variable and a checkout at a different commit each failed the optional recipe.
