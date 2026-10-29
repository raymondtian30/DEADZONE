#!/bin/bash
# Run script for FPS Game: builds if needed (make is incremental), then launches.
set -e
cd "$(dirname "$0")"
./build.sh >/dev/null
exec ./build/fpsgame "$@"
