# Reproducing the macOS spike configuration

The external scratch root is `~/Developer/deadzone-ogre-spike`. Run these commands there. The engine, dependency package, SDL sources, virtual environment, install prefix and build products all live under that root.

```sh
git clone --branch v3.0.0 --depth 1 https://github.com/OGRECave/ogre-next.git engine
git clone https://github.com/OGRECave/ogre-next-deps.git deps
git -C deps checkout --detach 20dd36410a81a2b05214cf37f99e58e00810a291
git -C deps submodule update --init --depth 1 src/SDL2
python3 -m venv tools
tools/bin/pip install cmake==3.31.6
```

Verified both source revisions against S01 and the SDL gitlink at `5d249570393f7a37e037abf22cd6012a4cc56a71`. The dependency package also includes RapidJSON, ImGui and Remotery. Use the installed Homebrew SDL2 for the samples because the package disables its own SDL build by default on macOS.

Configure and install dependencies with the upstream Xcode generator.

```sh
tools/bin/cmake -S deps -B deps-build -G Xcode -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DCMAKE_INSTALL_PREFIX="$PWD/prefix" -DOGREDEPS_BUILD_SDL2=OFF
tools/bin/cmake --build deps-build --target install --config RelWithDebInfo
```

Configure the engine for arm64 Metal and keep the samples for S05.

```sh
tools/bin/cmake -S engine -B metal-build -G Xcode -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DCMAKE_CXX_STANDARD=17 -DOGRE_DEPENDENCIES_DIR="$PWD/prefix" \
  -DCMAKE_PREFIX_PATH="$(brew --prefix sdl2)" -DOGRE_BUILD_RENDERSYSTEM_METAL=ON \
  -DOGRE_BUILD_RENDERSYSTEM_GL3PLUS=OFF -DOGRE_BUILD_RENDERSYSTEM_VULKAN=OFF \
  -DOGRE_BUILD_SAMPLES2=ON -DOGRE_BUILD_TESTS=OFF -DOGRE_CONFIG_THREADS=0 \
  -DOGRE_CONFIG_THREAD_PROVIDER=0 -DOGRE_BUILD_COMPONENT_SCENE_FORMAT=OFF \
  -DOGRE_BUILD_LIBS_AS_FRAMEWORKS=OFF
```
