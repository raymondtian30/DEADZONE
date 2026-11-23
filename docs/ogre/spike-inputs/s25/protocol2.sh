#!/bin/bash
# S25 cooled protocol: 45 s idle before every run, three interleaved sets. AC power, display awake.
# Usage: bash s25/protocol2.sh <game repo root> [out dir]
set -euo pipefail
repo=$1
out=${2:-s25/run2}; mkdir -p "$out"
lib="$PWD/metal-ninja/lib/macosx"
cool() { sleep 45; }
metal() { local name=$1; shift; cool; /usr/bin/time -l env DYLD_LIBRARY_PATH="$lib" s25/s25-window "$@" >"$out/$name.log" 2>&1; }
cond() { { date '+%F %T'; pmset -g batt; pmset -g therm; pmset -g | grep lowpowermode; uptime; } >"$out/conditions-$1.txt" 2>&1; }
cond start
for i in 1 2 3; do
  cool
  ( cd "$repo" && /usr/bin/time -l build/fpsgame --screenshot "$OLDPWD/$out/legacy-$i.png" --layout 0 --seed 1 \
      --center --yaw 0.6 --pitch 0 --time 0 --weather 0 --frames 240 --perf --fixed-step ) >"$out/legacy-$i.log" 2>&1
  metal "opaque-serial-$i" serial
  metal "combined-serial-$i" combined serial
  metal "combined-paced-$i" combined
  cond "set-$i"
done
