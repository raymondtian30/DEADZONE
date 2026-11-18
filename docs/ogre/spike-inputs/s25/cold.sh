#!/bin/bash
# Cold-compile pairs: a unique salt piece per run forces fresh Metal compilation; the warm run reuses it.
# Usage: bash s25/cold.sh [out dir]   (scratch root, AC power, Low Power Mode off)
set -euo pipefail
out=${1:-s25/cold}; mkdir -p "$out"
lib="$PWD/metal-ninja/lib/macosx"
{ date '+%F %T'; pmset -g batt; pmset -g | grep lowpowermode; uptime; } >"$out/conditions.txt"
for n in 1 2 3; do
  salt="$out/salt-$n-$(date +%s)"; mkdir -p "$salt"
  printf '@piece( custom_vs_preExecution )\n// s25 salt %s\n@end\n' "$salt" >"$salt/Salt_piece_vs.metal"
  printf '@piece( custom_ps_preExecution )\n// s25 salt %s\n@end\n' "$salt" >"$salt/Salt_piece_ps.metal"
  sleep 20
  /usr/bin/time -l env DYLD_LIBRARY_PATH="$lib" s25/s25-window combined serial "salt=$salt" >"$out/cold-$n.log" 2>&1
  sleep 20
  /usr/bin/time -l env DYLD_LIBRARY_PATH="$lib" s25/s25-window combined serial "salt=$salt" >"$out/warm-$n.log" 2>&1
done
