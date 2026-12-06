#!/bin/bash
# Screenshots the aim-down-sights view of every gun with its own sights, and of every optic on every gun that takes
# it, into a folder, so blocked sights can be seen at a glance. Needs a display (and `make` done).
#   tools/sightcheck.sh [out_dir]        (default: /tmp/sightcheck)
# The headless guard for the same thing is the test `every_sight_can_be_seen_through_when_aiming`.
set -euo pipefail
cd "$(dirname "$0")/.."
out="${1:-/tmp/sightcheck}"
mkdir -p "$out"
# Each run starts empty so an earlier PNG cannot make a failed capture pass.
scratch=$(mktemp -d "${TMPDIR:-/tmp}/sightcheck.XXXXXXXX")
trap 'rm -rf "$scratch"' EXIT
export scratch out
if ! build/fpsgame --screenshot "$scratch/probe.png" --layout 0 --seed 3 --frames 1 >"$scratch/probe.log" 2>&1 || [[ ! -s "$scratch/probe.png" ]]; then
  cat "$scratch/probe.log" >&2
  echo "Could not capture a game frame. Check the display and renderer before running sightcheck." >&2
  exit 1
fi
primaries="0 1 2 3 4 5 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26"
secondaries="6 7 8 27 28 29"
optics="1 2 3 4 5 11 20 23 24 31 32"   # core/Attachments.h: dots, holo, ACOG, scopes, irons, micro, LPVO, reflex, prism
{
  for w in $primaries; do echo "w${w}_own --primary $w"; done
  for w in $secondaries; do echo "w${w}_own --secondary $w --weapon 1"; done
  for w in $primaries; do for o in $optics; do echo "w${w}_o${o} --primary $w --attach $w $o 0 0 0 0 0"; done; done
  for w in $secondaries; do for o in 1 23 31; do echo "w${w}_o${o} --secondary $w --weapon 1 --attach $w $o 0 0 0 0 0"; done; done
} | xargs -P 5 -L 1 sh -c '
  name=$0
  if build/fpsgame --screenshot "$scratch/$name.png" "$@" --aim --outside --seed 3 --frames 45 >"$scratch/$name.log" 2>&1 && [ -s "$scratch/$name.png" ]; then
    mv "$scratch/$name.png" "$out/$name.png"
  else
    cat "$scratch/$name.log" >&2
    echo "Capture failed for $name" >&2
    exit 1
  fi'
echo "Sight captures completed in $out (an unsupported optic shows the gun's own sights)"
