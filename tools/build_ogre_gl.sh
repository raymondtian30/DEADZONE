#!/bin/bash
# F06: builds build/gl/bin/fpsgame-ogre-gl, the world fixtures on OGRE-Next GL3Plus (src/platform/ogre/GlChecks.mm).
# OGRE_SOURCE: the pinned OGRE-Next checkout; OGRE_GL_BUILD: a build of it with OGRE_BUILD_RENDERSYSTEM_GL3PLUS=ON
# (docs/ogre/F06-linux-shaders.md). The arguments are the game objects to link.
set -eu
: "${OGRE_SOURCE:?Set OGRE_SOURCE to the pinned OGRE-Next source checkout}"
: "${OGRE_GL_BUILD:?Set OGRE_GL_BUILD to its GL3Plus build directory}"
source_dir=$(cd "$OGRE_SOURCE" && pwd -P)
build_dir=$(cd "$OGRE_GL_BUILD" && pwd -P)
grep -Fxq "OGRE_BUILD_RENDERSYSTEM_GL3PLUS:BOOL=ON" "$build_dir/CMakeCache.txt" ||
    { echo "OGRE_GL_BUILD must have OGRE_BUILD_RENDERSYSTEM_GL3PLUS=ON" >&2; exit 1; }
lib="$build_dir/lib/macosx"
deps_dir=$(sed -n 's/^OGRE_DEPENDENCIES_DIR:PATH=//p' "$build_dir/CMakeCache.txt")
# The frameworks name each other @executable_path/../Frameworks/...: the binary goes to build/gl/bin, beside a link.
mkdir -p build/gl/bin
ln -sfn "$lib" build/gl/Frameworks
# OGRE's plugin loader wants a .dylib name on macOS.
ln -sfn "$lib/RenderSystem_GL3Plus.framework/RenderSystem_GL3Plus" build/gl/RenderSystem_GL3Plus.dylib
"${CXX:-clang++}" -std=c++17 -O2 -fobjc-arc -Isrc -I"$source_dir/OgreMain/include" \
    -I"$source_dir/OgreMain/include/OSX" -I"$build_dir/include" \
    -I"$source_dir/Components/Hlms/Unlit/include" -I"$source_dir/Components/Hlms/Common/include" \
    -I"$source_dir/Components/Hlms/Pbs/include" -I"$source_dir/OgreMain/src/stbi" \
    -DDEADZONE_OGRE_MEDIA="\"$source_dir/Samples/Media\"" \
    -DDEADZONE_GL_PLUGIN="\"$(pwd -P)/build/gl/RenderSystem_GL3Plus.dylib\"" \
    src/platform/ogre/GlChecks.mm src/platform/ogre/OgreWorld.mm src/platform/ogre/OgreSoldier.mm \
    src/platform/ogre/OgreGun.mm src/platform/ogre/WorldListener.mm src/platform/ogre/WeatherCheck.mm \
    src/platform/ogre/MetalScreenshots.cpp src/platform/ogre/StbImages.cpp src/platform/ogre/GlCanvas.mm \
    src/platform/ogre/LensCheck.mm src/gfx/CanvasTransform.cpp src/gfx/CanvasShapes.cpp src/platform/ogre/StbFonts.cpp \
    -DDEADZONE_METAL_CANVAS -I"$deps_dir/include/imgui" -Wl,-dead_strip "$@" \
    -F"$lib" -framework Ogre -framework OgreHlmsPbs -framework OgreHlmsUnlit -Wl,-rpath,"$lib" \
    -framework Cocoa -framework OpenGL -Wl,-headerpad_max_install_names -o build/gl/bin/fpsgame-ogre-gl
