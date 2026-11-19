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
#include <cstring>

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
    // On the ground at the middle of the first flight up (the first flight when none goes up), with the floor up
    // that flight and the live upper floors of the buildings near it merged in, as the game's GPU path does before
    // each static rebuild.
    w3d::MeshData groundAdjacent() {
        const Stair* at = nullptr;
        for (const Stair& st : game.stairs) {
            if (at == nullptr || (st.up && !at->up)) at = &st;
        }
        if (at != nullptr) {
            game.player.x = at->rect.x + at->rect.width / 2.0;
            game.player.y = at->rect.y + at->rect.height / 2.0;
        }
        game.buildBelowMesh();
        game.refreshUpperMeshes();
        return mesh();
    }
    // Up (kind +1) or down (kind -1) the first ground flight that reaches such a floor, arriving where the flight
    // puts you, with the floor below or above built as the game does on arrival. False when the layout has none.
    bool enterFloor(int kind) {
        for (const Stair& st : game.stairs) {
            const auto to = static_cast<size_t>(st.toLevel);
            if (to > 0 && to < game.levels.size() && game.levels[to].kind == kind) {
                game.switchLevel(st.toLevel, st.arrive);
                game.buildBelowMesh();
                return true;
            }
        }
        return false;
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

int main(int argc, char** argv) {
    // --reverse builds the layouts in descending order: the manifest must not depend on build order.
    const bool reverse = argc > 1 && std::strcmp(argv[1], "--reverse") == 0;
    auto layoutAt = [&](int k) { return reverse ? MapGenerator::kLayoutCount - 1 - k : k; };
    // Ground meshes first, in ascending layout order, from fresh fixtures (the R08 cases).
    for (int k = 0; k < MapGenerator::kLayoutCount; ++k) {
        const int layout = layoutAt(k);
        GameTest fixture(layout);
        if (!print(layout, "ground", fixture.mesh())) return 1;
    }
    // Then the multi-floor paths: the uppers merge and the floor beside a flight, an upper floor (its ground
    // below, the storey branches and the upper-floor clip) and a basement.
    for (int k = 0; k < MapGenerator::kLayoutCount; ++k) {
        const int layout = layoutAt(k);
        GameTest fixture(layout);
        if (!print(layout, "ground-adjacent", fixture.groundAdjacent())) return 1;
        for (const auto& [kind, name] : {std::pair{1, "upper"}, std::pair{-1, "basement"}}) {
            GameTest floor(layout);
            if (floor.enterFloor(kind)) {
                if (!print(layout, name, floor.mesh())) return 1;
            } else {
                std::printf("%d %s none\n", layout, name);
            }
        }
    }
    return 0;
}
