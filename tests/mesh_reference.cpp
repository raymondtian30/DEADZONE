// Prints the world-mesh manifest: one line per layout and case, "layout case hash vertices indices".
// A fresh process gives the scanned-model texture registry the same initial state on every run.
//
// Self-contained on purpose: tools/mesh_reference_compare.sh builds this file against older sources (the
// commit before the R09 extraction), so it uses only Game members that existed there and its own GameTest
// (the friend name Game grants), not tests/GameTest.h.
#include "MeshHash.h"
#include "audio/Audio.h"
#include "game/Game.h"
#include "world/MapGenerator.h"

#include <algorithm>
#include <cstdio>

struct GameTest {
    Audio audio;  // never initialised: every sound call is a silent no-op
    Game game;

    static GameOptions options(int layout) {
        GameOptions o;
        o.layout = layout;
        o.seed = 1;
        o.enemies = false;
        o.reinforcements = false;
        return o;
    }
    explicit GameTest(int layout) : game(audio, "assets", options(layout)) {}

    w3d::MeshData mesh() const {
        w3d::MeshData m;
        game.buildWorldMesh(m);
        return m;
    }
};

namespace {

bool print(int layout, const char* name, const w3d::MeshData& mesh) {
    if (mesh.v.empty() || mesh.idx.empty() || mesh.idx.size() % 3 ||
        std::any_of(mesh.idx.begin(), mesh.idx.end(), [&](uint32_t index) { return index >= mesh.v.size(); })) {
        std::fprintf(stderr, "Invalid world mesh for layout %d (%s)\n", layout, name);
        return false;
    }
    std::printf("%d %s %016llx %zu %zu\n", layout, name, static_cast<unsigned long long>(meshHash(mesh)),
                mesh.v.size(), mesh.idx.size());
    return true;
}

} // namespace

int main() {
    // Ground meshes in ascending layout order, from fresh fixtures (the R08 cases).
    for (int layout = 0; layout < MapGenerator::kLayoutCount; ++layout) {
        GameTest fixture(layout);
        if (!print(layout, "ground", fixture.mesh())) return 1;
    }
    return 0;
}
