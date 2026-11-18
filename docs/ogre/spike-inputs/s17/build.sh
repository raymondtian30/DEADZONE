#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
clang++ -arch arm64 -std=c++17 -fobjc-arc -DNDEBUG \
  -Iengine/OgreMain/include -Iengine/OgreMain/include/OSX -Imetal-ninja/include \
  -Iengine/Components/Hlms/Pbs/include -Iengine/Components/Hlms/Unlit/include -Iengine/Components/Hlms/Common/include s17/main.mm -Lmetal-ninja/lib/macosx -lOgreMain -lOgreHlmsUnlit -lOgreHlmsPbs \
  -Wl,-rpath,"$PWD/metal-ninja/lib/macosx" -framework AppKit -o s17/s17-window
