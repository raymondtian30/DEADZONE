// A fresh process gives the scanned-model texture registry the same initial state on every run.
#include "GameTest.h"
#include "MeshHash.h"
#include "world/MapGenerator.h"

#include <algorithm>
#include <cstdio>

int main() {
    for (int layout = 0; layout < MapGenerator::kLayoutCount; ++layout) {
        GameTest fixture(layout, 1);
        const auto mesh = fixture.worldMesh();
        if (mesh.v.empty() || mesh.idx.empty() || mesh.idx.size() % 3 ||
            std::any_of(mesh.idx.begin(), mesh.idx.end(), [&](uint32_t index) { return index >= mesh.v.size(); })) {
            std::fprintf(stderr, "Invalid world mesh for layout %d\n", layout);
            return 1;
        }
        std::printf("%d %016llx %zu %zu\n", layout, static_cast<unsigned long long>(meshHash(mesh)),
                    mesh.v.size(), mesh.idx.size());
    }
    return 0;
}
