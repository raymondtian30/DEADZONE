#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
clang++ -arch arm64 -std=c++17 -fobjc-arc -DNDEBUG \
  -Iengine/OgreMain/include -Iengine/OgreMain/include/OSX -Imetal-ninja/include \
  s06/main.mm -Lmetal-ninja/lib/macosx -lOgreMain \
  -Wl,-rpath,"$PWD/metal-ninja/lib/macosx" -framework AppKit -o s06/s06-window
