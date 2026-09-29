#!/bin/bash
# Run script for FPS Game.
set -e
cd "$(dirname "$0")"
if [ ! -f "out/com/fpsgame/FPSGame.class" ]; then
  ./build.sh
fi
java -cp out com.fpsgame.FPSGame
