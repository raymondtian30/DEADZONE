# Versioned spike inputs

These are copies of the files from the external scratch root (`~/Developer/deadzone-ogre-spike`, see [S02](../S02-scratch-build.md)) that the spike report's recipes need but a fresh checkout of the pinned sources does not supply. They were copied on November 18, 2026 for S25 (finding S23-3). [SHA256SUMS](SHA256SUMS) lists their checksums. The scratch tree remains the source of the build products, logs and captures.

Place each file at the same relative path under a fresh scratch root.

| File | Used by |
|---|---|
| `S03a-generator.patch` | Engine configure with Command Line Tools and Ninja. Apply from the engine checkout with `git apply ../S03a-generator.patch`. |
| `s06/build.sh`, `s06/main.mm` | Standalone window lifecycle (S06). |
| `s15/pieces/HeightFog_piece_ps.metal` | Custom height-fog HLMS piece (S15, S25 combined fixture). |
| `s17/*` | S17 timing app. |
| `s25/*` | S25 measurement app, protocols and analysis (GPU command-buffer time, thread CPU time, serial mode, salted cold compile, combined fixture, memory). |
| `capture-window.sh`, `window-id.swift` | Window capture helpers. Build the helper with `swiftc window-id.swift -o window-id`. |

## Command Line Tools recipe

Run from the scratch root after the S02 clones and `tools/bin/pip install cmake==3.31.6 ninja==1.11.1.4`:

```sh
export PATH="$PWD/tools/bin:$PATH"
cmake -S deps -B deps-make -G "Unix Makefiles" -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX="$PWD/prefix" \
  -DOGREDEPS_BUILD_SDL2=OFF -DCMAKE_SHARED_LINKER_FLAGS="-framework Foundation"
cmake --build deps-make --target install
git -C engine apply ../S03a-generator.patch
cmake -S engine -B metal-ninja -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_CXX_STANDARD=17 -DOGRE_DEPENDENCIES_DIR="$PWD/prefix" \
  -DCMAKE_PREFIX_PATH="$(brew --prefix sdl2)" -DOGRE_BUILD_RENDERSYSTEM_METAL=ON \
  -DOGRE_BUILD_RENDERSYSTEM_GL3PLUS=OFF -DOGRE_BUILD_RENDERSYSTEM_VULKAN=OFF \
  -DOGRE_BUILD_SAMPLES2=ON -DOGRE_BUILD_TESTS=OFF -DOGRE_CONFIG_THREADS=0 \
  -DOGRE_CONFIG_THREAD_PROVIDER=0 -DOGRE_BUILD_COMPONENT_SCENE_FORMAT=OFF \
  -DOGRE_BUILD_LIBS_AS_FRAMEWORKS=OFF
cmake --build metal-ninja --parallel 6
```

The engine options are those of S02; the generator, build type, linker flag and patch are the S03a changes. This sequence was assembled from the S02 and S03a records and has not been rerun from a clean root. The S08 map export (`s08/compound.dzm`) is generated from the game by the S08 workflow and is not copied here.
