#!/bin/bash
# V07: A12's method on the OGRE build: interleaved rounds, 3 s idle, thermal check, /usr/bin/time -l.
set -u
out=build/v07; bin=$out/fpsgame-ogre; thermal=build/ogre-baseline/A12/thermal
lines=(); while IFS= read -r l; do lines+=("$l"); done < "$out/cases.tsv"; n=${#lines[@]}
for round in 1 2 3 4 5; do
  for ((k = 0; k < n; k++)); do
    if (( round % 2 )); then j=$k; else j=$((n - 1 - k)); fi
    name=${lines[$j]%%$'\t'*}; args=${lines[$j]#*$'\t'}
    mkdir -p "$out/$name"; log=$out/$name/run$round.log png=$out/$name/run$round.png
    state=$("$thermal" 2>/dev/null || echo -1)
    while (( state >= 2 )); do sleep 30; state=$("$thermal"); done
    caffeinate -u -t 1; sleep 3
    /usr/bin/time -l "$bin" --screenshot "$png" $args > "$log" 2>&1
    echo "thermal_state_before $state idle_s 3" >> "$log"
    echo "$(date +%T) round $round $((k + 1))/$n $name" >> "$out/progress.txt"
  done
done
echo done >> "$out/progress.txt"
