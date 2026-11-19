#include "game/Game.h"
#include "core/Parallel.h"
#include "core/PerfStats.h"
#include "gfx/SoldierGpu.h"
#include <algorithm>
#include <cmath>

using namespace cfg;

// Floor paint and zones, one texel per cell: this floor's grid, then (stacked below it) the grid of the other
// floor drawn with it (belowMesh), so that floor keeps its own carpets, tiles and lighting when seen from here.
// Both textures change only when the paint, the zones or the lamps do, so they are rebuilt and uploaded only then
// (the inputs they were built from are kept as a key and compared each frame).
void Game::uploadFloorGrids() {
    PERF_SCOPE("gpu paint+zone textures");
    const bool haveOther = belowLevel == curLevel && otherLevel >= 0 && otherLevel < static_cast<int>(levels.size());
    const LevelData* oth = haveOther ? &levels[static_cast<size_t>(otherLevel)] : nullptr;
    auto makeKey = [this](std::initializer_list<const std::vector<uint8_t>*> parts, std::initializer_list<int> nums) {
        std::vector<uint8_t>& k = gpuKeyScratch;
        k.clear();
        auto putInt = [&k](int n) {
            const uint8_t* b = reinterpret_cast<const uint8_t*>(&n);
            k.insert(k.end(), b, b + sizeof n);
        };
        for (int n : nums) {
            putInt(n);
        }
        for (const std::vector<uint8_t>* v : parts) {
            putInt(v ? static_cast<int>(v->size()) : -1);
            if (v) {
                k.insert(k.end(), v->begin(), v->end());
            }
        }
    };

    const int pw = mapW / PAINT_CELL, ph = mapH / PAINT_CELL;
    makeKey({&paint, oth ? &oth->paint : nullptr}, {pw, ph, mapW, mapH});
    if (gpuPaintKey.empty() || gpuKeyScratch != gpuPaintKey) {
        gpuPaintKey.swap(gpuKeyScratch);
        if (paint.empty() || pw <= 0 || ph <= 0) {
            const uint32_t none[2] = {0, 0};
            gpu->setPaint(none, 1, 2, static_cast<float>(std::max(mapW, mapH)));
        } else {
            gpuPaint.assign(static_cast<size_t>(pw) * ph * 2, 0);
            auto fill = [&](const std::vector<uint8_t>& src, size_t offset) {
                if (src.size() < static_cast<size_t>(pw) * ph) {
                    return;
                }
                for (int cy = 0; cy < ph; cy++) {
                    for (int cx = 0; cx < pw; cx++) {
                        uint32_t c = 0;   // 0xAABBGGRR
                        auto rgba = [](int r, int g, int b, int a) {
                            return static_cast<uint32_t>(a) << 24 | static_cast<uint32_t>(b) << 16 | static_cast<uint32_t>(g) << 8 | static_cast<uint32_t>(r);
                        };
                        switch (src[static_cast<size_t>(cy) * pw + cx]) {
                            case kPaintWhite: c = rgba(230, 230, 222, 235); break;
                            case kPaintYellow: c = rgba(236, 196, 52, 235); break;
                            case kPaintCarpetBlue: c = rgba(64, 80, 120, 255); break;
                            case kPaintCarpetSand: c = rgba(150, 128, 98, 255); break;
                            case kPaintStain: c = rgba(10, 10, 12, 90); break;
                            case kPaintHazard: c = ((cx + cy) & 1) ? rgba(236, 190, 40, 255) : rgba(30, 30, 30, 255); break;
                            case kPaintStairUp: c = rgba(214, 208, 196, 255); break;
                            case kPaintStairDown: c = rgba(60, 60, 58, 255); break;
                            case kPaintCrack: c = rgba(20, 20, 20, 110); break;
                            case kPaintManhole: c = rgba(76, 76, 82, 255); break;
                            case kPaintDrain: c = rgba(36, 36, 40, 255); break;
                            case kPaintScuff: c = rgba(10, 10, 10, 40); break;
                            case kPaintBlood: c = rgba(120, 10, 14, 225); break;
                            case kPaintGrass: c = ((cx * 7 + cy * 3) % 5) < 3 ? rgba(76, 89, 55, 55) : rgba(65, 78, 48, 42); break;
                            case kPaintGravel: c = ((cx * 5 + cy * 11) % 3) == 0 ? rgba(150, 146, 138, 170) : rgba(112, 108, 100, 150); break;
                            case kPaintPuddle: c = rgba(40, 52, 62, 170); break;
                            case kPaintPath: c = rgba(110, 95, 72, 85); break;
                            default: break;
                        }
                        gpuPaint[offset + static_cast<size_t>(cy) * pw + cx] = c;
                    }
                }
            };
            fill(paint, 0);
            if (oth) {
                fill(oth->paint, static_cast<size_t>(pw) * ph);
            }
            gpu->setPaint(gpuPaint.data(), pw, ph * 2, static_cast<float>(PAINT_CELL));
        }
    }

    // Indoors / out of doors and how lit, per grid cell.
    const size_t cells = static_cast<size_t>(gridW) * gridH;
    const bool othZones = oth && oth->gridW == gridW && oth->gridH == gridH;
    makeKey({&zoneGrid, &darkGrid, othZones ? &oth->zoneGrid : nullptr, othZones ? &oth->darkGrid : nullptr},
            {gridW, gridH, envLook.lampsOn ? 1 : 0});
    if (!gpuZoneKey.empty() && gpuKeyScratch == gpuZoneKey) {
        return;
    }
    gpuZoneKey.swap(gpuKeyScratch);
    gpuZones.assign(cells * 2, 0xFFFFFF00u);
    auto zoneFill = [&](const std::vector<uint8_t>& zg, const std::vector<uint8_t>& dg, size_t offset) {
        if (zg.size() < cells) {
            return;
        }
        for (size_t i = 0; i < cells; i++) {
            const ZoneType z = static_cast<ZoneType>(zg[i]);
            const bool open = outdoor(z);
            const int dark = dg.size() < cells ? 0 : dg[i];
            const int lit = open && !envLook.lampsOn ? 255 : 255 - dark * 102 / 255;
            const int dim = z == ZoneType::Basement ? 205 : 255;
            gpuZones[offset + i] = 0xFF000000u | static_cast<uint32_t>(dim) << 16 | static_cast<uint32_t>(lit) << 8
                                 | (open ? 0u : 255u);
        }
    };
    zoneFill(zoneGrid, darkGrid, 0);
    if (othZones) {
        zoneFill(oth->zoneGrid, oth->darkGrid, cells);
    } else {
        for (size_t i = 0; i < cells; i++) {
            gpuZones[cells + i] = gpuZones[i];
        }
    }
    gpu->setZones(gpuZones.data(), gridW, gridH * 2, static_cast<float>(GRID_CELL));
}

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
    const uint64_t sig = worldSignature();
    if (belowLevel != curLevel || wantedOtherFloor().first != otherLevel) {
        buildBelowMesh();
        gpuSignature = 0;
    }
    if (refreshUpperMeshes()) {
        gpuSignature = 0;
    }
    if (sig != gpuSignature) {
        PERF_SCOPE("gpu static mesh rebuild");
        gpuSignature = sig;
        buildWorldMesh(gpuStatic);
        gpu->setStatic(gpuStatic);
    }
    {
        PERF_SCOPE("gpu dynamic mesh");
        buildDynamicMesh(gpuDynamic);
        std::vector<w3d::SkinActor> skinActors;
        // The bind mesh lives on the GPU. Only each soldier's small bone palette changes each frame.
        const double px = player.x, py = player.y;
        for (const Enemy& enemy : enemies) {
            if (enemy.dead || std::hypot(enemy.x - px, enemy.y - py) > 850.0) continue;
            const double speed = std::hypot(enemy.vx, enemy.vy);
            SoldierPose pose;
            pose.walk = enemy.walk;
            pose.speed01 = std::clamp(speed / 120.0, 0.0, 1.0);
            pose.run = runBlend(speed);
            pose.idle = timeNow + enemy.id * 7.31;
            pose.raise = std::max(enemy.raise, enemy.aw.state == AwareState::Combat ? 1.0 : 0.0);
            pose.muzzle = enemy.muzzleT > 0;
            pose.weapon = static_cast<int>(enemy.type);
            const float ex=static_cast<float>(enemy.x),ey=static_cast<float>(enemy.y);
            const float ez=static_cast<float>(standZ(enemy) * WALL_WORLD_HEIGHT), ef=static_cast<float>(enemy.facing);
            const float eh=static_cast<float>(0.52 * WALL_WORLD_HEIGHT);
            if (gpu->skinReady()) {
                skinActors.push_back(soldiergpu::actor(pose,lookForEnemy(enemy),ex,ey,ez,ef,eh));
                // The rifle is a small dynamic attachment; the uniform and equipment use GPU skinning.
                soldiergpu::append(gpuDynamic,buildSoldierWeapon(pose,1),ex,ey,ez,ef,eh);
            } else {
                soldiergpu::append(gpuDynamic, buildSoldierModel(pose, lookForEnemy(enemy), 1),
                                   ex,ey,ez,ef,eh);
            }
            gpuSoldierActors.push_back(&enemy);
        }
        const Vec2 camEye = eye();
        if (thirdPerson && gpu->skinReady() && std::hypot(player.x-camEye.x,player.y-camEye.y)>=30.0) {
            SoldierPose pose;
            pose.armed = !player.holstered;
            pose.walk = gait;
            pose.speed01 = std::clamp(std::hypot(velX,velY)/230.0,0.0,1.0);
            pose.run = player.sprinting ? std::clamp((std::hypot(velX,velY)/std::max(1.0,player.speed)-0.6)/0.5,0.0,1.0) : 0.0;
            pose.idle = timeNow;
            pose.raise = std::max(ads01,timeNow-firedT<0.6?1.0:0.35);
            pose.crouch = player.crouchAmount;
            pose.lean = player.lean;
            pose.aimPitch = player.pitch;
            const float px=static_cast<float>(player.x),py=static_cast<float>(player.y);
            const float pz=static_cast<float>(std::max(player.jumpH,supportAt(player.x,player.y,22))*WALL_WORLD_HEIGHT);
            const float pf=static_cast<float>(player.angle-orbitYaw);
            const float ph=static_cast<float>((0.52-0.2*player.crouchAmount)*WALL_WORLD_HEIGHT);
            skinActors.push_back(soldiergpu::actor(pose,lookFromProfile(profile_),px,py,pz,pf,ph));
            if (pose.armed) {
                soldiergpu::append(gpuDynamic,buildSoldierWeapon(pose,1),px,py,pz,pf,ph);
            }
        }
        gpu->setSoldiers(skinActors);
        gpu->setDynamic(gpuDynamic);
        gpuVeil.clear();
        addAtmosphere(gpuVeil);
        gpu->setVeil(gpuVeil);
    }
    uploadFloorGrids();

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
    gpu->finish(worldRgba.data(), pixDepth.data(), groundDepth.data());
}
