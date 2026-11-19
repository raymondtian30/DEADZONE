#!/bin/bash
# Toolchain-agnostic world-mesh check. Builds this checkout's tests/mesh_reference.cpp and tests/MeshHash.h
# against the sources of BASE (default dcdbbc0, the last commit before the R09 builder extraction) with the
# current compiler and flags, builds the same program from the current sources, runs both from the repository
# root (same assets) and diffs the manifests. Any difference is a change in the generated world mesh.
#
#   tools/mesh_reference_compare.sh [BASE]
#
# Rebase rule: dcdbbc0 stays the default until a reviewed block changes the world mesh on purpose (a W block, a
# model or asset regeneration, a builder change). That block records the diff, explains every changed row in its
# handoff entry and moves the default BASE to its own commit in the same change.
set -euo pipefail
base=${1:-dcdbbc0}
root=$(git rev-parse --show-toplevel)
cd "$root"
wt=build/mesh-base
git worktree prune   # a killed run whose worktree was deleted (make clean) is still registered
if [ -e "$wt" ]; then
    git worktree remove --force "$wt"
fi
git worktree add --detach "$wt" "$base" >/dev/null
trap 'git worktree remove --force "$wt"' EXIT
cp tests/mesh_reference.cpp tests/MeshHash.h "$wt/tests/"
jobs=$(sysctl -n hw.ncpu 2>/dev/null || nproc)
# A build/obj/ goal makes the older Makefile set up the native raylib flags.
make -C "$wt" -f Makefile -f "$root/tools/mesh_reference.mk" -j"$jobs" build/mesh_reference build/obj/game/GameWorld3D.o >/dev/null
make -j"$jobs" build/mesh_reference >/dev/null
"$wt/build/mesh_reference" > build/mesh-base.txt
build/mesh_reference > build/mesh-current.txt
diff -u build/mesh-base.txt build/mesh-current.txt
echo "World meshes match $base ($(wc -l < build/mesh-current.txt | tr -d ' ') cases)."
