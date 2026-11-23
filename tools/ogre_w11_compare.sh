#!/bin/bash
# W11: the generated world against the legacy baseline, per category. Captures each layout's A07 day/clear view on
# the legacy and Metal builds (same flags, --fixed-step), then scores geometry alignment per category with
# tools/ogre_edge_alignment.py. Needs a display, build/fpsgame and build/fpsgame-ogre, and a Python with numpy
# and Pillow (PYTHON, default tools/modelgen/.venv/bin/python).
set -eu
cd "$(dirname "$0")/.."
python=${PYTHON:-tools/modelgen/.venv/bin/python}
out=build/w11
mkdir -p "$out"
for layout in 0 1 2 3 4 5 6 7 8; do
    flags=(--layout "$layout" --seed 1 --center --yaw 0.6 --pitch 0 --time 0 --weather 0 --frames 240 --fixed-step)
    build/fpsgame --screenshot "$out/l$layout-legacy.png" "${flags[@]}" > "$out/l$layout-legacy.log" 2>&1
    build/fpsgame-ogre --screenshot "$out/l$layout-ogre.png" "${flags[@]}" > "$out/l$layout-ogre.log" 2>&1
done
pairs() { for layout in "$@"; do echo "$out/l$layout-legacy.png" "$out/l$layout-ogre.png"; done; }
echo "terrain (ground half, every layout)"
"$python" -I tools/ogre_edge_alignment.py lower $(pairs 0 1 2 3 4 5 6 7 8)
echo "buildings and vegetation (above the horizon, every layout)"
"$python" -I tools/ogre_edge_alignment.py upper $(pairs 0 1 2 3 4 5 6 7 8)
