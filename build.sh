#!/bin/bash
# Build script for FPS Game (libGDX).
# Compiles all sources under src/ into out/ with the libGDX jars on the classpath.
set -e
cd "$(dirname "$0")"
mkdir -p out
# Assemble classpath: out/ first, then every jar in lib/.
CP="out"
for jar in lib/*.jar; do
    CP="$CP:$jar"
done
find src -name "*.java" > out/sources.txt
javac -encoding UTF-8 -cp "$CP" -d out @out/sources.txt
echo "Build complete. Run with ./run.sh"
