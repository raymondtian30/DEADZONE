#!/bin/bash
# Screenshots the aim-down-sights view of every gun with its own sights, and of every optic on every gun that takes
# it, into a folder, so blocked sights can be seen at a glance. Needs a display (and `make` done).
#   tools/sightcheck.sh [out_dir]        (default: /tmp/sightcheck)
# The headless guard for the same thing is the test `every_sight_can_be_seen_through_when_aiming`.
set -euo pipefail
cd "$(dirname "$0")/.."
out="${1:-/tmp/sightcheck}"
mkdir -p "$out"
primaries="0 1 2 3 4 5 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26"
secondaries="6 7 8 27 28 29"
optics="1 2 3 4 5 11 20 23 24 31 32"   # core/Attachments.h: dots, holo, ACOG, scopes, irons, micro, LPVO, reflex, prism
{
  for w in $primaries; do echo "w${w}_own --primary $w"; done
  for w in $secondaries; do echo "w${w}_own --secondary $w --weapon 1"; done
  for w in $primaries; do for o in $optics; do echo "w${w}_o${o} --primary $w --attach $w $o 0 0 0 0 0"; done; done
  for w in $secondaries; do for o in 1 23 31; do echo "w${w}_o${o} --secondary $w --weapon 1 --attach $w $o 0 0 0 0 0"; done; done
} | xargs -P 5 -L 1 sh -c 'n=$0; build/fpsgame --screenshot "'"$out"'/$n.png" "$@" --aim --outside --seed 3 --frames 45 >/dev/null 2>&1 || echo "failed: $n"'
echo "$(ls "$out" | wc -l) screenshots in $out (an optic a gun cannot take shows the gun's own sights)"
