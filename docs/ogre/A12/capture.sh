#!/bin/bash
# A12: the 108 A08 cases with --fixed-step, five interleaved rounds (odd rounds in manifest order, even rounds
# reversed), one frozen binary, /usr/bin/time -l for memory. Run from the repo root.
# Idle before each launch: 3 s (owner's choice, 2026-11-18). If macOS reports a serious or critical thermal state
# (./thermal: 2 or 3), the idle goes back to 10 s for the rest of the series and thermal-alert.txt records it; at
# serious or critical it also pauses until the state falls to fair or nominal (owner, 2026-11-18), then continues. Each log ends with the
# thermal state read just before its launch and the idle used.
set -u
out=build/ogre-baseline/A12
bin=$out/fpsgame
lines=(); while IFS= read -r l; do lines+=("$l"); done < "$out/cases.tsv"
n=${#lines[@]}
idle=3
[ -s "$out/thermal-alert.txt" ] && idle=10
for round in 1 2 3 4 5; do
    for ((k = 0; k < n; k++)); do
        if (( round % 2 )); then j=$k; else j=$((n - 1 - k)); fi
        name=${lines[$j]%%$'\t'*}
        args=${lines[$j]#*$'\t'}
        mkdir -p "$out/$name"
        log=$out/$name/run$round.log png=$out/$name/run$round.png
        [ -s "$png" ] && grep -q '^world_scale' "$log" 2>/dev/null && continue   # resumable
        for attempt in 1 2 3; do
            state=$("$out/thermal")
            if (( state >= 2 )) && (( idle < 10 )); then
                idle=10
                echo "$(date +%T) thermal state $state before $name run$round: idle raised to 10 s" >> "$out/thermal-alert.txt"
            fi
            while (( state >= 2 )); do
                echo "$(date +%T) thermal state $state: waiting to cool" >> "$out/thermal-alert.txt"
                sleep 30
                state=$("$out/thermal")
            done
            caffeinate -u -t 1
            sleep "$idle"
            # shellcheck disable=SC2086
            if /usr/bin/time -l "$bin" --screenshot "$png" $args > "$log" 2>&1 && [ -s "$png" ]; then
                echo "thermal_state_before $state idle_s $idle" >> "$log"
                break
            fi
            echo "$(date +%T) retry $attempt $name run$round" >> "$out/errors.txt"
        done
        echo "$(date +%T) round $round $((k + 1))/$n $name" >> "$out/progress.txt"
    done
done
echo "$(date +%T) done" >> "$out/progress.txt"
