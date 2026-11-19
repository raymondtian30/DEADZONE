#!/bin/bash
# From the S25 scratch root. A fresh directory keeps each run together.
set -eu
out=$1
mkdir "$out"
for i in 1 2 3; do
    for load in combined actors rifle both; do
        case "$load" in
            combined) set -- ;;
            both) set -- actors rifle ;;
            *) set -- "$load" ;;
        esac
        sleep 45
        { date; pmset -g batt; pmset -g therm; pmset -g | grep lowpowermode; } > "$out/$i-$load.conditions"
        /usr/bin/time -l p00/benchmark combined serial "$@" > "$out/$i-$load.log" 2>&1
    done
done
