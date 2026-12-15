#!/bin/bash
# Runs a test binary as TEST_SHARD=i/N for every i, up to P shards at a time on one machine (CI, #201).
# Together the shards run every test exactly once, as when each shard had its own runner.
#   tools/ci_run_shards.sh <test binary> <shards N> <parallel P> <log dir>
# Each shard runs in its own work folder: symlinks to everything at the repository root except build/, its own
# build/ holding links to the built binaries, and its own HOME and TMPDIR. Tests that write fixed paths under
# build/, in the temp folder or in the home folder therefore never share a file with another shard.
# Shards start highest-numbered first. Every log is printed, grouped, once all shards have finished. The script
# exits non-zero if any shard failed and names those shards.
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
    (cd "$work" && HOME="$work/home" TMPDIR="$work/tmp/" TEST_SHARD="$i/$n" "$bin") > "$logs/shard-$i.log" 2>&1
    status=$?
    echo "$status" > "$logs/shard-$i.status"
    echo "Shard $i/$n finished in $(( $(date +%s) - start ))s with exit status $status"
    exit 0
fi

if [ $# -ne 4 ]; then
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
