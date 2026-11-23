#!/bin/bash
# S25 measurement protocol. Run from the scratch root on AC power with the display awake.
# Usage: bash s25/protocol.sh <game repo root>
set -euo pipefail
repo=$1
out=s25/run; mkdir -p "$out"
lib="$PWD/metal-ninja/lib/macosx"
metal() { local name=$1; shift; /usr/bin/time -l env DYLD_LIBRARY_PATH="$lib" s25/s25-window "$@" >"$out/$name.log" 2>&1; }
cond() { { date '+%F %T'; pmset -g batt; pmset -g therm; } >"$out/conditions-$1.txt" 2>&1; }
cond start
# Cold compile: a unique salt piece per run forces fresh Metal compilation.
for n in 1 2 3; do
  salt="$out/salt-$n-$(date +%s)"; mkdir -p "$salt"
  printf '@piece( custom_vs_preExecution )\n// s25 salt %s\n@end\n' "$salt" >"$salt/Salt_piece_vs.metal"
  printf '@piece( custom_ps_preExecution )\n// s25 salt %s\n@end\n' "$salt" >"$salt/Salt_piece_ps.metal"
  metal "cold-$n" combined "salt=$salt"
  metal "warm-after-cold-$n" combined "salt=$salt"
done
cond after-cold
# Five interleaved sets of the warm comparison.
for i in 1 2 3 4 5; do
  ( cd "$repo" && /usr/bin/time -l build/fpsgame --screenshot "$OLDPWD/$out/legacy-$i.png" --layout 0 --seed 1 \
      --center --yaw 0.6 --pitch 0 --time 0 --weather 0 --frames 240 --perf --fixed-step ) >"$out/legacy-$i.log" 2>&1
  metal "opaque-paced-$i"
  metal "opaque-unpaced-$i" unpaced
  metal "combined-paced-$i" combined
  metal "combined-unpaced-$i" combined unpaced
  cond "set-$i"
done
cond end
