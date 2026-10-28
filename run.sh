#!/bin/bash
# Run script for FPS Game (libGDX).
set -e
cd "$(dirname "$0")"
CP="out:natives"
for jar in lib/*.jar; do
    CP="$CP:$jar"
done
if [ ! -f "out/com/fpsgame/GdxGame.class" ]; then
  ./build.sh
fi
java -XstartOnFirstThread --enable-native-access=ALL-UNNAMED -Djava.library.path="natives" -cp "$CP" com.fpsgame.GdxGame
