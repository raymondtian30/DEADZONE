#!/bin/bash
# Run script for FPS Game (libGDX).
set -e
cd "$(dirname "$0")"
CP="out"
for jar in lib/*.jar; do
    CP="$CP:$jar"
done
if [ ! -f "out/com/fpsgame/GdxGame.class" ]; then
  ./build.sh
fi
java -XstartOnFirstThread -Djava.awt.headless=true --enable-native-access=ALL-UNNAMED -cp "$CP" com.fpsgame.GdxGame