#!/bin/sh
# #239: repeatable views of the visual mismatches tracked there, so a fix can be checked before and after.
# Usage: tools/parity/capture.sh OUTDIR   (needs a display and a built build/fpsgame)
#  gun_*     held gun against its surroundings (#210, fixed in v12.4.0): day, dusk, night, night with lamps out
#  car_*     parked/driving car on the roadside, truck_* the scanned field truck (#194, still open)
set -e
out=${1:?usage: capture.sh OUTDIR}
mkdir -p "$out"
cd "$(dirname "$0")/../.."
g=build/fpsgame
for t in 0 1 2; do
    $g --screenshot "$out/gun_time$t.png" --layout 3 --seed 2 --outside --time "$t" --frames 30
done
$g --screenshot "$out/gun_night_dark.png" --layout 1 --seed 2 --time 2 --darken --frames 30
$g --screenshot "$out/car_roadside.png" --layout 0 --seed 2 --car --frames 30
$g --screenshot "$out/truck_field.png" --truck --frames 30
