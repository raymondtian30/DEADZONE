#!/bin/bash
# CI smoke test: the game binary starts, builds each map and menu, renders a few frames and writes a screenshot,
# without crashing. Not a picture comparison: a run passes when the game exits 0 and the PNG is there and not tiny.
#   tools/ci_smoke.sh [game binary] [output dir]
# Without a display the game says "no display available"; then every case is reported as skipped and the script
# passes (a headless runner cannot check this, so it must not fail the build).
set -uo pipefail
game=${1:-build/fpsgame}
out=${2:-build/smoke}
mkdir -p "$out"
if ! command -v timeout >/dev/null 2>&1; then   # (stock macOS has no GNU timeout)
    timeout() { local t=$1; shift; perl -e 'alarm shift; exec @ARGV' "$t" "$@"; }
fi

cases=()
for layout in 0 1 2 3 4 5 6 7 8; do
    cases+=("layout$layout|--layout $layout --seed 1")
done
cases+=(
    "town-night-rain|--layout 3 --seed 2 --time 2 --weather 1"
    "town-dusk-fog|--layout 3 --seed 2 --time 1 --weather 3"
    "town-outside|--layout 3 --seed 2 --outside"
    "storm|--layout 0 --seed 3 --weather 2"
    "aim-rifle|--layout 1 --seed 1 --aim --primary 0"
    "aim-sniper|--layout 1 --seed 1 --aim --primary 4"
    "aim-shotgun|--layout 1 --seed 1 --aim --primary 3"
    "lmg|--layout 1 --seed 1 --primary 5"
    "classic|--layout 2 --seed 1 --classic"
    "classic-hud|--layout 2 --seed 1 --classic-hud"
    "menu|--menu"
    "menu-loadout|--menu --tab 1"
    "menu-character|--menu --tab 2"
    "debrief|--debrief"
    "debrief-dead|--debrief-dead"
    "pause|--pause"
)

failed=0
skipped=0
for c in "${cases[@]}"; do
    name=${c%%|*}
    args=${c#*|}
    png="$out/$name.png"
    log="$out/$name.log"
    rm -f "$png"
    # shellcheck disable=SC2086
    timeout 300 "$game" --screenshot "$png" --frames 5 $args >"$log" 2>&1
    rc=$?
    if grep -q "no display available" "$log"; then
        echo "SKIP $name (no display)"
        skipped=$((skipped + 1))
        continue
    fi
    size=$(wc -c <"$png" 2>/dev/null || echo 0)
    if [ "$rc" -ne 0 ] || [ "$size" -lt 20000 ]; then
        echo "FAIL $name: exit $rc, png $size bytes ($args)"
        tail -20 "$log"
        failed=$((failed + 1))
    else
        echo "ok   $name ($size bytes)"
    fi
done
echo "${#cases[@]} cases, $failed failed, $skipped skipped"
[ "$failed" -eq 0 ]
