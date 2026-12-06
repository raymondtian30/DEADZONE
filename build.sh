#!/bin/bash
# Build script for FPS Game (C++17 + raylib). Output: build/fpsgame
# Shows a progress bar while building: one redrawn line on a terminal, a line per tenth when the output is not a
# terminal (an editor's run button, a log). NO_PROGRESS=1 runs plain make with its own output.
set -e
cd "$(dirname "$0")"
JOBS=$(sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 4)

if [ -n "${NO_PROGRESS:-}" ]; then
  make -j"$JOBS"
  echo "Build complete. Run with ./run.sh"
  exit 0
fi

tty=0
[ -t 2 ] && tty=1

# The steps this build will run: every compile (-c) and the final link, as make would print them.
is_step() { [[ $1 == *" -c "* || $1 == *"-o build/fpsgame "* ]]; }
total=0
while IFS= read -r line; do
  if is_step "$line"; then total=$((total + 1)); fi
done < <(make -n -j1 2>/dev/null || true)

bar() {   # bar DONE TOTAL NAME: [#####-----]  50%  3/6  Menus.cpp
  local done=$1 all=$2 name=$3 width=24
  local fill=$((all > 0 ? done * width / all : width))
  local pct=$((all > 0 ? done * 100 / all : 100))
  local hashes dashes
  printf -v hashes '%*s' "$fill" ''
  printf -v dashes '%*s' "$((width - fill))" ''
  if [ "$tty" -eq 1 ]; then
    printf '\r\033[K[%s%s] %3d%%  %s' "${hashes// /#}" "${dashes// /-}" "$pct" "$name" >&2
  else
    printf '[%s%s] %3d%%  %s\n' "${hashes// /#}" "${dashes// /-}" "$pct" "$name" >&2
  fi
}

if [ "$total" -eq 0 ]; then
  bar 1 1 "build up to date"
  [ "$tty" -eq 1 ] && printf '\n' >&2
  exit 0
fi

log=$(mktemp)
trap 'rm -f "$log"' EXIT
bar 0 "$total" "building ($total steps)"
set +e
make -j"$JOBS" 2>&1 | tee "$log" | {
  done=0
  shown=0   # without a terminal: the last tenth printed
  while IFS= read -r line; do
    if is_step "$line"; then
      done=$((done + 1))
      [ "$done" -gt "$total" ] && done=$total
      if [[ $line == *"-o build/fpsgame "* ]]; then
        name="linking build/fpsgame"
      else
        name=$(grep -oE '[^ /]+\.(cpp|mm|c)( |$)' <<< "$line" | head -1)
      fi
      tenth=$((done * 10 / total))
      if [ "$tty" -eq 1 ] || [ "$tenth" -gt "$shown" ]; then
        shown=$tenth
        bar "$done" "$total" "$done/$total  ${name% }"
      fi
    fi
  done
}
status=${PIPESTATUS[0]}
set -e
[ "$tty" -eq 1 ] && printf '\n' >&2
if [ "$status" -ne 0 ]; then
  grep -E "error|Error" "$log" >&2 || tail -20 "$log" >&2
  echo "Build failed (make exit $status)." >&2
  exit "$status"
fi
grep -E "warning:" "$log" >&2 || true
echo "Build complete. Run with ./run.sh" >&2
