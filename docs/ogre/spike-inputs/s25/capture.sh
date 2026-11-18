#!/bin/bash
# Usage: bash s25/capture.sh <name> [args...]  (run from scratch root). Holds 1800 frames, captures at ~3 s.
set -euo pipefail
name=$1; shift
DYLD_LIBRARY_PATH="$PWD/metal-ninja/lib/macosx" s25/s25-window hold "$@" >"s25/$name.log" 2>&1 &
process=$!
sleep 4
bash capture-window.sh S25 "s25/$name.png"
wait "$process" || true
