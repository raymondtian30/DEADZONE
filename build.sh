#!/bin/bash
# Build script for FPS Game.
# Compiles all sources under src/ into out/.
set -e
cd "$(dirname "$0")"
mkdir -p out
find src -name "*.java" > out/sources.txt
javac -encoding UTF-8 -d out @out/sources.txt
echo "Build complete. Run with ./run.sh"
