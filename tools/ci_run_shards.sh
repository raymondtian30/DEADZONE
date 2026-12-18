#!/bin/bash
# Runs a test binary as TEST_SHARD=i/N for every i, up to P shards at a time on one machine (CI, #201).
# Together the shards run every test exactly once, as when each shard had its own runner.
#   tools/ci_run_shards.sh <test binary> <shards N> <parallel P> <log dir>
# Each shard runs in its own work folder: symlinks to everything at the repository root except build/, its own
# build/ holding links to the built binaries, and its own HOME and TMPDIR. Tests that write fixed paths under
# build/, in the temp folder or in the home folder therefore never share a file with another shard.
# Shards start highest-numbered first. Every log is printed, grouped, once all shards have finished. The script
# exits non-zero if any shard failed and names those shards. A shard that runs longer than SHARD_TIMEOUT seconds
# (default 2400) is stopped and fails with status 124.
set -uo pipefail

if [ "${1:-}" = --one ]; then
    # One shard (called through xargs below): --one <i> <N> <absolute binary> <absolute root> <absolute log dir>
    i=$2; n=$3; bin=$4; root=$5; logs=$6
    work="$root/build/shard-work/$i"
    rm -rf "$work"
    mkdir -p "$work/build" "$work/home" "$work/tmp"
    for entry in "$root"/* "$root"/.[!.]*; do
        [ -e "$entry" ] || continue
        name=$(basename "$entry")
        [ "$name" = build ] && continue
        ln -s "$entry" "$work/$name"
    done
    for file in "$root"/build/*; do
        [ -f "$file" ] && ln -s "$file" "$work/build/$(basename "$file")"
    done
    start=$(date +%s)
    (cd "$work" && HOME="$work/home" TMPDIR="$work/tmp/" TEST_SHARD="$i/$n" exec "$bin") > "$logs/shard-$i.log" 2>&1 &
    pid=$!
    # A watchdog (macOS has no timeout(1)): a shard that hangs is stopped after SHARD_TIMEOUT seconds with status
    # 124, so its log is still printed and named, instead of the whole job running into its own time limit and
    # printing nothing.
    limit=${SHARD_TIMEOUT:-2400}
    timed_out=0
    while kill -0 "$pid" 2>/dev/null; do
        if [ $(( $(date +%s) - start )) -ge "$limit" ]; then
            timed_out=1
            kill -TERM "$pid" 2>/dev/null
            sleep 5
            kill -KILL "$pid" 2>/dev/null
            break
        fi
        sleep 1
    done
    wait "$pid"
    status=$?
    if [ "$timed_out" = 1 ]; then
        echo "Shard $i/$n: no result after ${limit}s, stopped (SHARD_TIMEOUT)" >> "$logs/shard-$i.log"
        status=124
    fi
    echo "$status" > "$logs/shard-$i.status"
    echo "Shard $i/$n finished in $(( $(date +%s) - start ))s with exit status $status"
    exit 0
fi

if [ $# -ne 4 ] || ! [[ "$2" =~ ^[1-9][0-9]*$ && "$3" =~ ^[1-9][0-9]*$ ]]; then
    echo "usage: tools/ci_run_shards.sh <test binary> <shards> <parallel> <log dir>" >&2
    exit 2
fi
root=$(pwd)
bin="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"
n=$2
p=$3
mkdir -p "$4"
logs="$(cd "$4" && pwd)"
rm -f "$logs"/shard-*.log "$logs"/shard-*.status
[ -x "$bin" ] || { echo "not an executable: $bin" >&2; exit 2; }

seq $((n - 1)) -1 0 | xargs -P "$p" -I{} "$0" --one {} "$n" "$bin" "$root" "$logs"

failed=()
for ((i = 0; i < n; i++)); do
    echo "::group::Shard $i/$n log"
    cat "$logs/shard-$i.log" 2>/dev/null || echo "(no log)"
    echo "::endgroup::"
    status=$(cat "$logs/shard-$i.status" 2>/dev/null || echo missing)
    [ "$status" = 0 ] || failed+=("$i (exit $status)")
done
if [ ${#failed[@]} -gt 0 ]; then
    for shard in "${failed[@]}"; do
        echo "::error::Shard $shard failed (of $n shards): see its log group above"
    done
    exit 1
fi
echo "All $n shards passed."
