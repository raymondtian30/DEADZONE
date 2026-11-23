#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
clang++ -arch arm64 -std=c++17 -fobjc-arc -DNDEBUG \
  -Iengine/OgreMain/include -Iengine/OgreMain/include/OSX -Imetal-ninja/include \
  -Iengine/Components/Hlms/Pbs/include -Iengine/Components/Hlms/Unlit/include -Iengine/Components/Hlms/Common/include -Iengine/RenderSystems/Metal/include s25/main.mm -Lmetal-ninja/lib/macosx -lOgreMain -lOgreHlmsUnlit -lOgreHlmsPbs \
  -Wl,-rpath,"$PWD/metal-ninja/lib/macosx" -framework AppKit -framework Metal -framework QuartzCore -o s25/s25-window
