#!/bin/bash
# Build script for FPS Game (C++17 + raylib). Output: build/fpsgame
set -e
cd "$(dirname "$0")"
JOBS=$(sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 4)
make -j"$JOBS"
echo "Build complete. Run with ./run.sh"
