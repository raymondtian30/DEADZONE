#!/bin/bash
set -eu
: "${OGRE_SOURCE:?Set OGRE_SOURCE to the pinned OGRE-Next source checkout (see docs/ogre/P02-build.md)}"
: "${OGRE_BUILD:?Set OGRE_BUILD to its configured Metal build directory}"
source_dir=$(cd "$OGRE_SOURCE" && pwd -P)
build_dir=$(cd "$OGRE_BUILD" && pwd -P)
pin=75643c3997f5b6d2aa1d7bd8400b9be6736d9908
if [[ $(git -C "$source_dir" rev-parse HEAD) != "$pin" ]]; then
    echo "Expected OGRE-Next v3.0.0 ($pin) at $source_dir" >&2
    exit 1
fi
cache="$build_dir/CMakeCache.txt"
if ! grep -Fxq "CMAKE_HOME_DIRECTORY:INTERNAL=$source_dir" "$cache" ||
   ! grep -Fxq "OGRE_BUILD_RENDERSYSTEM_METAL:BOOL=ON" "$cache"; then
    echo "OGRE_BUILD must be the Metal build of OGRE_SOURCE" >&2
    exit 1
fi
lib="$build_dir/lib/macosx"
if ! command -v sdl2-config >/dev/null; then
    echo "Install SDL2 for the optional window target (brew install sdl2)" >&2
    exit 1
fi
sdl_prefix=$(sdl2-config --prefix)
deps_dir=$(sed -n 's/^OGRE_DEPENDENCIES_DIR:PATH=//p' "$cache")
mkdir -p build
"${CXX:-clang++}" -std=c++17 -O2 -fobjc-arc -Isrc -I"$source_dir/OgreMain/include" \
    -I"$source_dir/OgreMain/include/OSX" -I"$build_dir/include" \
    -DDEADZONE_METAL_CANVAS -I"$source_dir/RenderSystems/Metal/include" \
    src/platform/ogre/MetalCanvas.mm src/platform/ogre/MetalLens.mm src/gfx/CanvasTransform.cpp src/gfx/CanvasShapes.cpp -framework Metal \
    -I"$deps_dir/include/imgui" src/platform/ogre/StbFonts.cpp \
    -I"$source_dir/OgreMain/src/stbi" src/platform/ogre/StbImages.cpp src/platform/ogre/MetalScreenshots.cpp \
    -I"$source_dir/Components/Hlms/Unlit/include" -I"$source_dir/Components/Hlms/Common/include" \
    -I"$source_dir/Components/Hlms/Pbs/include" \
    -DDEADZONE_OGRE_MEDIA="\"$source_dir/Samples/Media\"" src/platform/ogre/OgreWorld.mm src/platform/ogre/OgreSoldier.mm src/platform/ogre/OgreGun.mm src/platform/ogre/WorldListener.mm \
    src/platform/ogre/LightingCheck.mm src/platform/ogre/WeatherCheck.mm src/platform/ogre/LensCheck.mm src/platform/ogre/DepthCheck.mm src/platform/ogre/Viewers.mm src/platform/ogre/main.mm src/platform/ogre/SdlInput.cpp -Wl,-dead_strip "$@" -L"$lib" -lOgreMain -lOgreHlmsUnlit -lOgreHlmsPbs \
    -Wl,-rpath,"$lib" \
    -I"$sdl_prefix/include" -L"$sdl_prefix/lib" -lSDL2 -framework Cocoa -o build/fpsgame-ogre
