#include "game/Game.h"
#include "game/WorldSprites.h"
#include "core/Parallel.h"
#include "core/PerfStats.h"
#include "gfx/SoldierGpu.h"
#include <algorithm>
#include <cmath>

using namespace cfg;

bool Game::renderWorldGpu() {
    gpuSoldierActors.clear();
    if (options.classicRenderer) {
        return false;
    }
    if (!gpu) {
        gpu = w3d::makeWorldRenderer(assetsDir);
    }
    if (!gpu->ready()) {
        return false;
    }
    syncStaticMesh(*gpu);
    {
        PERF_SCOPE("gpu dynamic mesh");
        buildDynamicMesh(gpuDynamic);
        // The stairwell neighbour is excluded from uppers_. Use live doors
        // so opening a door never requires rebuilding the cached floor mesh.
        if (belowLevel == curLevel && otherLevel >= 0 && !belowMesh.v.empty()) {
            const size_t start = gpuDynamic.v.size();
            worldsprites::doors(gpuDynamic, levels[static_cast<size_t>(otherLevel)].doors,
                                otherDz * (WALL_WORLD_HEIGHT + 0.5f));
            for (size_t i = start; i < gpuDynamic.v.size(); ++i) gpuDynamic.v[i].mat += 64;
        }
        std::vector<w3d::SkinActor> skinActors;
        appendSoldiers(skinActors, gpuDynamic, gpu->skinReady());
        gpu->setSoldiers(skinActors);
        gpu->setDynamic(gpuDynamic);
        gpuVeil.clear();
        addAtmosphere(gpuVeil);
        gpu->setVeil(gpuVeil);
    }
    syncFloorGrids(*gpu);

    w3d::View view;
    fillWorldView(view);
    floorDepthFresh = false;
    gpu->setSupersample(smoothGov_.scale);
    gpu->submit(view);   // the GPU draws while the CPU works on; finishWorldGpu() collects the pixels
    PERF_SCOPE("gpu zbuffer raycasts");

    // Sprites still ask each screen column how far the first full wall is.
    const Vec2 e = eye();
    parallelFor(0, NUM_RAYS, [&](int begin, int end) {
        for (int i = begin; i < end; i++) {
            const double rayAngle = player.angle + columnAngle((i + 0.5) * WIDTH / static_cast<double>(NUM_RAYS));
            RayHit hit = raycast(e.x, e.y, rayAngle, VIEW_DIST, 0.999);
            if (hit.idx >= 0 && !brokenPanes.empty()) {
                const int pane = paneKey(hit.idx, hit.hx, hit.hy);
                if (pane >= 0 && paneBroken(pane)) {
                    hit = raycastBeyond(hit, rayAngle, VIEW_DIST, nullptr);   // sprites seen through the gap
                }
            }
            zbuffer[static_cast<size_t>(i)] = std::max(1.0, hit.dist * std::cos(rayAngle - player.angle));
        }
    });
    return true;
}

void Game::finishWorldGpu() {
    PERF_SCOPE("gpu wait+readback");
    // The picture comes back to the CPU only when something there uses it this frame (#205): a canvas that cannot draw
    // the GPU's texture, the aiming blur, or night vision done on the CPU. restoreNearer draws from the texture.
    worldColourRead_ = !canvasGl_ || (ads01 >= 0.04 && !thirdPerson) || (nvgOn && profile_.nvg > 0 && !nvgShader_);
    gpu->finish(worldColourRead_ ? worldRgba.data() : nullptr, pixDepth.data(), groundDepth.data());
}
