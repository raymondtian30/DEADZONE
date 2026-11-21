#include "game/Game.h"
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
    gpu->finish(worldRgba.data(), pixDepth.data(), groundDepth.data());
}
