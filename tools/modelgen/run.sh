#!/bin/bash
# Builds the game's 3D models from tools/modelgen/assets/*/*.py. Sets up its own Python (uv + a Python 3.12 venv in
# tools/modelgen/.venv) the first time. The game itself does not need this: the generated .glb files are committed.
#   tools/modelgen/run.sh [asset names...] [--list]
set -euo pipefail
cd "$(dirname "$0")"

if [ ! -x .venv/bin/python ] || ! .venv/bin/python -c "import build123d, trimesh, xatlas, fast_simplification, PIL" 2>/dev/null; then
  if ! command -v uv >/dev/null 2>&1; then
    if command -v brew >/dev/null 2>&1; then
      echo "Installing uv with Homebrew..."
      brew install uv
    else
      echo "Installing uv..."
      curl -LsSf https://astral.sh/uv/install.sh | sh
      export PATH="$HOME/.local/bin:$PATH"
    fi
  fi
  echo "Setting up the model generator's Python environment..."
  uv venv -q --python 3.12 .venv
  uv pip install -q --python .venv/bin/python -r requirements.txt
fi

exec .venv/bin/python generate.py "$@"
