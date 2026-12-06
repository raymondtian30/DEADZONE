#!/bin/bash
# Build script for FPS Game (C++17 + raylib). Output: build/fpsgame
# On a terminal it shows a one-line progress bar (compile and link steps); set NO_PROGRESS=1 for make's own output.
set -e
cd "$(dirname "$0")"
JOBS=$(sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 4)

# Plain make when the bar would not be seen (output piped or logged) or is turned off.
if [ ! -t 2 ] || [ -n "${NO_PROGRESS:-}" ]; then
  make -j"$JOBS"
  echo "Build complete. Run with ./run.sh"
  exit 0
fi

# The steps this build will run: every compile (-c) and the final link, as make would print them.
is_step() { [[ $1 == *" -c "* || $1 == *"-o build/fpsgame "* ]]; }
total=0
while IFS= read -r line; do
  if is_step "$line"; then total=$((total + 1)); fi
done < <(make -n -j1 2>/dev/null || true)

if [ "$total" -eq 0 ]; then
  echo "Build up to date. Run with ./run.sh" >&2
  exit 0
fi

bar() {   # bar DONE NAME: [#####-----]  50%  3/6  Menus.cpp
  local done=$1 name=$2 width=24
  local fill=$((done * width / total))
  local pct=$((done * 100 / total))
  local hashes dashes
  printf -v hashes '%*s' "$fill" ''
  printf -v dashes '%*s' "$((width - fill))" ''
  printf '\r\033[K[%s%s] %3d%%  %d/%d  %s' "${hashes// /#}" "${dashes// /-}" "$pct" "$done" "$total" "$name" >&2
}

log=$(mktemp)
trap 'rm -f "$log"' EXIT
bar 0 "starting"
set +e
make -j"$JOBS" 2>&1 | tee "$log" | {
  done=0
  while IFS= read -r line; do
    if is_step "$line"; then
      done=$((done + 1))
      [ "$done" -gt "$total" ] && done=$total
      if [[ $line == *"-o build/fpsgame "* ]]; then
        name="linking build/fpsgame"
      else
        name=$(grep -oE '[^ /]+\.(cpp|mm|c)( |$)' <<< "$line" | head -1)
      fi
      bar "$done" "${name% }"
    fi
  done
}
status=${PIPESTATUS[0]}
set -e
printf '\r\033[K' >&2
if [ "$status" -ne 0 ]; then
  grep -E "error|Error" "$log" >&2 || tail -20 "$log" >&2
  echo "Build failed (make exit $status)." >&2
  exit "$status"
fi
grep -E "warning:" "$log" >&2 || true
echo "Build complete ($total steps). Run with ./run.sh" >&2
