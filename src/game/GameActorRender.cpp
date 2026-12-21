#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "core/Cosmetics.h"
#include "core/PerfStats.h"
#include "game/Game.h"
#include "game/RayMath.h"
#include "game/TiltScope.h"
#include "gfx/Canvas.h"
#include "gfx/SoldierGpu.h"
#include "gfx/SoldierSkin.h"
#include "gfx/Raster3D.h"

using namespace cfg;


// ============================================================
// ENEMIES
// ============================================================


namespace {
// Use the same bind mesh, palette and region colours for the preview and software passes.
// Keep procedural attachments and a fallback for missing skin data or unsupported poses.
m3::Model posedSoldier(const std::string& assetsDir, const SoldierPose& pose, const SoldierLook& look, int detail) {
    static const auto mesh = w3d::loadSoldierSkin(assetsDir + "/models/soldier/body.mhsk");
    if (mesh.empty() || (pose.handsUp && !pose.rag)) {
        // The skin palette has no raised-hands pose yet.
        return pose.rag ? buildSoldierRagdollModel(pose.rag, look, detail, pose.weapon)
                        : buildSoldierModel(pose, look, detail);
    }
    w3d::SkinActor actor;
    if (pose.rag) {
        // Undo ragdollToModel in a local frame one soldier tall.
        rag::P3 joints[rag::POINT_COUNT];
        for (int i = 0; i < rag::POINT_COUNT; ++i) {
            const auto& p = pose.rag[i];
            joints[i] = {p.z, p.x, p.y};
        }
        actor = soldiergpu::ragdoll(joints, look, 0, 0, 0, 1);
    } else {
        actor = soldiergpu::actor(pose, look, 0, 0, 0, 0, 1);
    }
    m3::Model model;
    model.polys.reserve(mesh.size() / 3);
    for (size_t i = 0; i < mesh.size(); i += 3) {
        m3::V3 points[3], normals[3];
        for (int j = 0; j < 3; ++j) {
            const auto& v = mesh[i + j];
            float m[16]{};
            for (int k = 0; k < 4; ++k) {
                if (!v.weight[k]) continue;
                const float* bone = actor.bones.data() + v.bone[k] * 16;
                for (int n = 0; n < 16; ++n) m[n] += bone[n] * v.weight[k];
            }
            // Skin coordinates are right/forward/up, m3 uses right/up/forward.
            auto transform = [&](float x, float y, float z, float w) {
                return m3::V3{m[0]*x + m[4]*y + m[8]*z + m[12]*w,
                              m[2]*x + m[6]*y + m[10]*z + m[14]*w,
                              m[1]*x + m[5]*y + m[9]*z + m[13]*w};
            };
            points[j] = transform(v.x, v.y, v.z, 1) * actor.height;
            normals[j] = m3::normalized(transform(v.nx, v.ny, v.nz, 0));
        }
        const int region = std::clamp(int(mesh[i].mat + 0.5f) / 128, 0, 5);
        const float* c = actor.colors.data() + region * 3;
        model.face(3, points, normals, RGBA(int(c[0]*255+.5), int(c[1]*255+.5), int(c[2]*255+.5)));
    }
    if (pose.rag) model.append(buildRagdollRifle(pose.rag, 1, pose.weapon));
    else if (pose.armed) model.append(buildSoldierWeapon(pose, 1));
    return model;
}

constexpr double kCorpseCullDist = 55;
}


void Game::drawEnemies(Canvas& g) {
    struct Item {
        double distance;
        int screenX;
        const Enemy* enemy;
        double drop;
    };
    std::vector<Item> list;

    const Vec2 e = eye();
    const double fov = viewFov();
    // Up on an upper floor, the soldiers on the ground outside are seen through a window with no glass left in it.
    std::vector<std::pair<const Enemy*, double>> who;
    who.reserve(enemies.size());
    // The adjacent mesh is displaced half a unit beyond a storey. Its terrain is
    // local to that floor, except that ragdoll joints already contain their height.
    auto addOnFloor = [&](const Enemy& enemy, int level, double drop) {
        const double hill = enemy.dead && enemy.rag.active ? 0.0 : slopeHeightOn(level, enemy.x, enemy.y);
        who.push_back({&enemy, drop * (1.0 + 0.5 / WALL_WORLD_HEIGHT) - hill});
    };
    for (const Enemy& enemy : enemies) {
        who.push_back({&enemy, 0.0});
    }
    if (groundBelow() && !brokenPanes.empty() && gpuWorldFrame) {   // the raycaster has no street below to stand them on
        for (const Enemy& enemy : levels[0].enemies) {
            if (outsideBuilding(enemy.x, enemy.y)) {
                addOnFloor(enemy, 0, 1.0);
            }
        }
    }
    // Soldiers on the floor up or down the stairwell beside you: drawn a storey up or down, hidden by this floor's
    // ceiling and floor except where the well opens (the scene depth does that, so no wall test for them).
    const size_t ownAndWindow = who.size();
    if (otherLevel >= 0 && otherLevel < static_cast<int>(levels.size()) && belowLevel == curLevel && gpuWorldFrame) {
        for (const Enemy& enemy : levels[static_cast<size_t>(otherLevel)].enemies) {
            const bool inThisBuilding = levelKind != 1 || levelFootprint.contains(enemy.x, enemy.y);
            bool nearWell = false;
            for (const Stair& st : stairs) {
                nearWell = nearWell || std::hypot(enemy.x - stairCentre(st).x, enemy.y - stairCentre(st).y) < 1100;
            }
            if (inThisBuilding && nearWell) {
                addOnFloor(enemy, otherLevel, -otherDz);
            }
        }
    }
    // In the street: soldiers on the upper floors drawn for real (refreshUpperMeshes), a storey up; the scene depth
    // hides them behind those walls and shows them in the windows.
    if (curLevel == 0 && gpuWorldFrame) {
        for (const UpperMesh& u : uppers_) {
            if (u.level == otherLevel && otherDz > 0) {
                continue;
            }
            for (const Enemy& enemy : levels[static_cast<size_t>(u.level)].enemies) {
                addOnFloor(enemy, u.level, -1.0);
            }
        }
    }
    // Soldiers on their way to this floor: seen walking the flight (up from below through the well, or down the
    // treads from above) at the height of the steps under them, instead of appearing at the foot of it from nowhere.
    std::vector<Enemy> walkers;
    std::vector<double> walkerRise;
    if (gpuWorldFrame) {
        walkers.reserve(transits.size());
        for (const Transit& t : transits) {
            Enemy w = t.enemy;
            double rise = 0;
            if (transitOnFlight(t, w, rise)) {
                walkers.push_back(w);
                walkerRise.push_back(rise);
            }
        }
        for (size_t k = 0; k < walkers.size(); k++) {
            who.push_back({&walkers[k], -walkerRise[k]});
        }
    }
    for (size_t wi = 0; wi < who.size(); wi++) {
        const Enemy& enemy = *who[wi].first;
        const double drop = who[wi].second;
        const bool viaWell = wi >= ownAndWindow;
        double dx = enemy.x - e.x;
        double dy = enemy.y - e.y;
        double distance = std::hypot(dx, dy);

        // Skip an enemy only if every part of them is behind a wall. A pole or a corner that hides
        // their middle must not hide the whole body, so look along several lines across their width;
        // restoreNearer then clips away exactly the pixels the scenery covers.
        if (distance <= 5 || (!viaWell && !partlyVisible(e, enemy.x, enemy.y))) {
            continue;
        }
        // A body underfoot would be drawn enormous across the bottom of the view; drop it once it is that close.
        if (enemy.dead && distance < kCorpseCullDist) {
            continue;
        }
        double angle = normAng(std::atan2(dy, dx) - player.angle);
        // A body is wide on screen: keep one whose middle is just outside the view (see enemyCullAngle).
        const double tiltReach = tiltCam ? std::min(1.2, 1.4 * std::fabs(std::sin(player.pitch))) : 0.0;   // see worldToScreen
        if (std::fabs(angle) < std::min(1.4, fov / 2 + enemyCullAngle(distance) + tiltReach)) {
            int sx = static_cast<int>(std::lround(screenXOfAngle(angle)));
            list.push_back({distance * std::cos(angle), sx, &enemy, drop});
        }
    }

    // Far enemies first.
    std::sort(list.begin(), list.end(), [](const Item& a, const Item& b) { return a.distance > b.distance; });
    // Close-up detail costs a lot: only the two nearest soldiers get it.
    closeDetailDist_ = list.size() >= 2 ? list[list.size() - 2].distance : 1e18;
    for (const Item& item : list) {
        drawOneEnemy(g, item.distance, item.screenX, *item.enemy, item.drop);
    }
}


void Game::drawOneEnemy(Canvas& g, double distance, int screenX, const Enemy& enemy, double drop) {
    const double wallH = enemyWallHeight(projScale(), distance);
    // Facing relative to the camera: front / side / back view and which
    // side of the screen the weapon points to.
    const Vec2 cam = eye();
    const double rel = normAng(enemy.facing - std::atan2(cam.y - enemy.y, cam.x - enemy.x));
    const double rightX = std::cos(player.angle + kPi / 2);
    const double rightY = std::sin(player.angle + kPi / 2);

    SoldierPose pose;
    pose.x = screenX;
    // Up on a hill the soldier stands that much higher (drop != 0 is the other-floor case, kept as its own flag).
    const double lift = drop == 0 && !(enemy.dead && enemy.rag.active) ? standZ(enemy) : 0.0;
    pose.feetY = cameraHorizon() + wallH * (eyeFrac() + drop - lift);
    pose.maxDetail = distance <= closeDetailDist_ + 1e-9 ? 2 : 1;
    pose.height = wallH * 0.52;
    pose.dir = std::cos(enemy.facing) * rightX + std::sin(enemy.facing) * rightY >= 0 ? 1 : -1;
    pose.front = enemy.dead ? 1.0 : std::cos(rel);
    pose.walk = enemy.walk;
    pose.speed01 = motion::weight(std::hypot(enemy.vx, enemy.vy));
    pose.strideDirection(enemy.vx, enemy.vy, enemy.facing);
    pose.run = runBlend(std::hypot(enemy.vx, enemy.vy));
    pose.idle = timeNow + enemy.id * 7.31;
    if (enemy.dead) {   // a body lies still
        pose.speed01 = 0;
        pose.run = 0;
        pose.idle = enemy.id * 7.31;
        pose.alpha = bal::bodyFade(enemy.deathT, enemy.bodyLife);   // fades out over its last seconds instead of vanishing
    }
    pose.raise = enemy.dead ? 0 : std::max(enemy.raise, enemy.aw.state == AwareState::Combat ? 1.0 : 0.0);
    pose.muzzle = enemy.muzzleT > 0;
    pose.weapon = enemyGunModel(enemy.type);
    if (enemy.surrendered) {   // kneeling, hands up, no rifle
        pose.armed = false;
        pose.handsUp = true;
        pose.crouch = 0.75;
        pose.raise = 0;
        pose.speed01 = 0;
        pose.run = 0;
    }
    // Soldiers stay readable at night but are clearly dimmer. Distance no longer darkens them: drawSoldier3D fades
    // them into the fog colour like the walls, and darkening as well turned far soldiers into black cut-outs.
    pose.brightness = static_cast<int>(230 * (0.42 + 0.58 * std::min(1.0, ambientNow() * litFactor(enemy.x, enemy.y))));
    pose.flash = false;   // (a hit shows as a jerk of the body, not a white flash: applyHitFlinch, #137)
    applyHitFlinch(enemy, pose);
    if (flashlightOn()) {
        const double height = lift - drop + (enemy.dead ? 0.06 : 0.3);
        const double beam = flashlightAt(enemy.x, enemy.y, height);
        pose.brightness = std::min(255, pose.brightness + static_cast<int>(230 * beam));
    }
    // Out in the sun the shadow lies away from it, long when the sun is low, and fades in the shade.
    if (envLook.sunStrength > 0.05 && outdoor(zoneAt(enemy.x, enemy.y))) {
        const double ca = std::cos(envLook.sunAz), sa = std::sin(envLook.sunAz);
        const double lateral = -(ca * rightX + sa * rightY);
        const double away = -(ca * std::cos(player.angle) + sa * std::sin(player.angle));
        const double len = std::min(2.4, 1.0 / std::tan(std::max(0.12, envLook.sunElev))) * pose.height * 0.9;
        pose.shadowDx = lateral * len;
        pose.shadowDy = -away * len * (tilted() ? 0.045 / 0.34 : 0.3);
        pose.shadowA = static_cast<int>(95 * envLook.sunStrength * std::min(1.0, shadeAt(enemy.x, enemy.y) / 0.8));
    }
    // The ground under a far soldier is fogged too, so his shadow fades with it (never to 0: that means the blob).
    const double groundFog = envLook.fogAmount(std::hypot(enemy.x - cam.x, enemy.y - cam.y));
    if (pose.shadowA > 0) {
        pose.shadowA = std::max(1, static_cast<int>(pose.shadowA * (1.0 - groundFog)));
    }

    // The flat work on the ground (shadow, blood) is drawn in the slid picture and carried into a tilted one.
    std::unique_ptr<TiltScope> groundTilt = std::make_unique<TiltScope>(g, *this, pose.x, pose.feetY);
    groundTilt->ground(*this, pose.x, pose.feetY, enemy.dead ? 0.1 : 0.045 / 0.34);
    // Already in the GPU world frame (appendSoldiers): skinned, with its own shadow there.
    const bool onGpu = std::find(gpuSoldierActors.begin(), gpuSoldierActors.end(), &enemy) != gpuSoldierActors.end();
    if (enemy.dead && !onGpu && groundTilt->ok) {
        // The shadow stays flat on the ground: drawn here, before the body topples, not inside the rotated figure.
        g.setColor(RGBA(0, 0, 0, static_cast<int>(70 * pose.alpha)));
        g.fillOval(pose.x - pose.height * 0.4, pose.feetY - pose.height * 0.03, pose.height * 0.8, pose.height * 0.08);
        pose.shadowA = -1;
    }

    SoldierLook look = lookForEnemy(enemy);

    // A soldier on another floor: his shadow is flat paint with no depth of its own, so it shows only where his
    // feet do. Under this floor's slab round a stairwell, half of it was left showing on the slab (#36).
    if (drop != 0 && pose.shadowA >= 0) {
        double fx = pose.x, fy = pose.feetY, d = distance;
        if (tiltCam) {
            d = tiltDepth(fx, fy, distance);
            tiltPoint(pose.x, pose.feetY, fx, fy);
        }
        const int ix = static_cast<int>(fx), iy = static_cast<int>(fy);
        // (depthFor(true): this floor's ground counts, as for restoreNearer; a GPU frame leaves pixDepth unfilled.)
        if (ix >= 0 && iy >= 0 && ix < WIDTH && iy < HEIGHT && depthFor(true)[static_cast<size_t>(iy) * WIDTH + ix] < d - 10) {
            pose.shadowA = -1;
        }
    }
    // Both floors already draw the paint grid. A second screen-space pool obscures the splatter.
    if (groundTilt->ok && !onGpu) {
        drawSoldierShadow(g, pose);
    }
    groundTilt.reset();
    restoreNearer(g, pose.x - pose.height * 0.9, pose.feetY - pose.height * 0.2, pose.x + pose.height * 0.9,
                  pose.feetY + pose.height * 0.12, distance, drop != 0);
    double facing = enemy.facing;
    m3::V3 joints[rag::POINT_COUNT];
    if (enemy.dead && enemy.rag.active) {
        // A body is drawn as its physics skeleton lies (crumpled, slumped against a wall, draped over cover).
        ragdollToModel(enemy.rag, enemy.x, enemy.y, 0.52 * WALL_WORLD_HEIGHT, joints);
        pose.rag = joints;
        facing = 0;
    }
    if (!onGpu) {
        drawSoldier3D(g, pose, look, enemy.x, enemy.y, (eyeFrac() + drop - lift) * WALL_WORLD_HEIGHT, facing, 0, 1, drop != 0);
    }

    // A sniper taking aim: his scope glints and a thin laser reaches out toward you, brighter as the shot nears.
    if (enemy.type == EnemyType::Sniper && !enemy.dead && enemy.aimT > bal::SNIPER_AIM_TIME * bal::SNIPER_GLINT_MIN
            && drop == 0 && !occluded(screenX, distance)) {
        const double k = std::min(1.0, enemy.aimT / bal::SNIPER_AIM_TIME);
        double gx, gy, gk;
        if (tiltPoint(screenX, pose.feetY - pose.height * 0.86, gx, gy, &gk)) {
            drawSniperGlint(g, gx, gy, pose.height * gk, k);
        }
    }

    // No marker over a soldier on another floor: it is drawn flat on the screen, with no floor to hide it.
    if (!enemy.dead && drop == 0 && !occluded(screenX, distance)) {
        double ox, oy, k;
        if (tiltPoint(screenX, pose.feetY - pose.height - 8, ox, oy, &k)) {
            drawAlertMarker(g, static_cast<int>(ox), static_cast<int>(oy), static_cast<int>(pose.height * k), enemy);
        }
    }
}

// ============================================================
// SOLDIER MODEL
// ============================================================
//
// Soldiers are 3D figures (posedSoldier) put through the same camera as the walls and
// rasterised with a depth buffer (Raster3D), so they turn smoothly as you walk round them and scenery in front
// hides them pixel by pixel. Only the ground shadow is still painted flat.

void Game::drawSoldierShadow(Canvas& g, const SoldierPose& p) const {
    const double X = p.x, F = p.feetY, H = p.height;
    if (H < 10) {
        return;
    }
    if (p.shadowA > 4) {
        // A tapering shadow from the feet along the sun's line, over a soft blob.
        g.setColor(RGBA(0, 0, 0, p.shadowA));
        const double w = H * 0.1;
        const double xs[4] = {X - w, X + w, X + p.shadowDx * 0.9 + w * 0.3, X + p.shadowDx - w * 0.3};
        const double ys[4] = {F, F, F + p.shadowDy * 0.9 + H * 0.01, F + p.shadowDy};
        g.fillPolygon(xs, ys, 4);
        g.fillOval(X - H * 0.17, F - H * 0.022, H * 0.34, H * 0.045);
    } else if (p.shadowA == 0) {
        g.setColor(RGBA(0, 0, 0, 70));
        g.fillOval(X - H * 0.17, F - H * 0.022, H * 0.34, H * 0.045);
    }
}

void Game::drawSoldier3D(Canvas& g, const SoldierPose& pose, const SoldierLook& look, double wx, double wy,
                         double feetDrop, double facing, double topple, double squash, bool otherFloor) const {
    const Vec2 e = eye();
    const double ca = std::cos(player.angle), sa = std::sin(player.angle);
    const double rx = -sa, ry = ca;   // the camera's right
    const double dx = wx - e.x, dy = wy - e.y;
    const double camZ = dx * ca + dy * sa;
    // A tilted camera turns the view about its right axis (pitch + up): (y, z) -> (y cos - z sin, z cos + y sin).
    const double tp = tiltCam ? player.pitch : 0.0;
    if (camZ < 4 && !tiltCam) {
        return;
    }
    const double tall = 0.52 * WALL_WORLD_HEIGHT;
    const int lod = std::min(soldierDetailFor(pose.height), pose.maxDetail);

    // #793: only bodies are cached. A living soldier's pose carries his idle clock (timeNow plus his id), so his
    // key changed every frame: the cache never hit for him, rebuilt his model anyway, and churned the LRU so the
    // bodies (whose ragdolls settle and do hit) were evicted. He is built into a reused scratch model instead.
    // A body's key covers its joints (to the millimetre), the detail, the gun and the look: two bodies with the
    // same joints but different uniforms no longer share each other's colours.
    m3::Model* modelPtr = nullptr;
    if (pose.rag == nullptr) {
        PERF_SCOPE("soldier model build");
        static thread_local m3::Model scratch;
        scratch = buildSoldierModel(pose, look, lod);
        modelPtr = &scratch;
    } else {
        uint64_t h = 1469598103934665603ull;   // FNV offset basis
        auto mix = [&](uint64_t u) {
            h ^= u + 0x9e3779b97f4a7c15ull;
            h *= 1099511628211ull;
        };
        for (int i = 0; i < rag::POINT_COUNT; ++i) {
            const m3::V3& j = pose.rag[i];
            mix(static_cast<uint64_t>(std::llround(j.x * 1000.0)));
            mix(static_cast<uint64_t>(std::llround(j.y * 1000.0)));
            mix(static_cast<uint64_t>(std::llround(j.z * 1000.0)));
        }
        mix(static_cast<uint64_t>(lod));
        mix(static_cast<uint64_t>(pose.weapon));
        mix(soldierLookKey(look));
        const uint64_t cacheKey = h;

        // Thread-local model cache (LRU, max 16 entries)
        struct CachedModel {
            uint64_t key = 0;
            m3::Model model;
            int lastUsed = 0;
        };
        static thread_local std::vector<CachedModel> modelCache;
        static thread_local int frameCounter = 0;
        frameCounter++;
        for (auto& cm : modelCache) {
            if (cm.key == cacheKey) {
                cm.lastUsed = frameCounter;
                modelPtr = &cm.model;
                break;
            }
        }
        if (!modelPtr) {
            PERF_SCOPE("soldier model build");
            m3::Model built = buildSoldierRagdollModel(pose.rag, look, lod, pose.weapon);
            if (modelCache.size() < 16) {
                modelCache.push_back({cacheKey, std::move(built), frameCounter});
                modelPtr = &modelCache.back().model;
            } else {
                size_t lruIdx = 0;
                for (size_t i = 1; i < modelCache.size(); ++i) {
                    if (modelCache[i].lastUsed < modelCache[lruIdx].lastUsed) {
                        lruIdx = i;
                    }
                }
                modelCache[lruIdx] = {cacheKey, std::move(built), frameCounter};
                modelPtr = &modelCache[lruIdx].model;
            }
        }
    }
    const m3::Mat3 body = m3::Mat3::rotZ(topple) * m3::Mat3::scale(tall, tall * squash, tall);
    double lift = 0;   // a body toppling about its feet would sink its far shoulder into the floor
    if (topple != 0) {
        for (const m3::Poly3& p : modelPtr->polys) {
            for (int i = 0; i < p.n; i++) {
                lift = std::max(lift, -body.mul(p.p[i]).y);
            }
        }
    }
    m3::Xform xf;
    xf.r = m3::Mat3::rotY(facing - player.angle) * body;
    xf.t = {dx * rx + dy * ry, lift - feetDrop, camZ};
    m3::Camera cam;
    cam.f = focal();
    cam.cx = WIDTH / 2.0;
    cam.cy = cameraHorizon();
    if (tiltCam) {
        const m3::Mat3 tilt = m3::Mat3::rotX(-tp);   // rotX(a) maps (y, z) to (y cos a + z sin a, z cos a - y sin a)
        xf.r = tilt * xf.r;
        xf.t = tilt.mul(xf.t);
        cam.cy = HEIGHT / 2.0;
        if (xf.t.z + tall < 4) {
            return;   // the whole body is behind the tilted view
        }
    }
    cam.nearZ = 2;
    m3::Light light;
    light.ambient = 0.5;
    light.brightness = std::max(0.25, pose.brightness / 225.0);
    light.flash = pose.flash ? 0.55 : 0;
    if (envLook.sunStrength > 0.05 && outdoor(zoneAt(wx, wy))) {
        // Out of doors the key light is the sun, turned into the camera's frame.
        const double sx = std::cos(envLook.sunAz), sy = std::sin(envLook.sunAz), ce = std::cos(envLook.sunElev);
        light.dir = {(sx * rx + sy * ry) * ce, std::sin(envLook.sunElev), (sx * ca + sy * sa) * ce};
        if (tiltCam) {
            light.dir = m3::Mat3::rotX(-tp).mul(light.dir);   // the sun stays put in the world as the view tilts
        }
    } else {
        light.dir = {-0.3, 0.85, -0.45};
    }
    m3::RasterClip clip;
    static thread_local m3::RasterOut out;
    PERF_SCOPE("soldier raster+upload");
    if (m3::rasterize(*modelPtr, xf, cam, light, WIDTH, HEIGHT, depthFor(otherFloor), 1.0, out, clip)) {
        // Fade into the haze by the same rule as the world, measured from the eye to the middle of the body.
        const double dz = feetDrop - tall * 0.5;
        // Mist between the eye and him hides him the way it slows his eye on you.
        const double haze = 1.0 - (1.0 - envLook.fogAmount(std::sqrt(dx * dx + dy * dy + dz * dz)))
                                      * (1.0 - bal::MIST_FADE * mistCover(e.x, e.y, wx, wy));
        m3::fogPixels(out.rgba, haze, envLook.fog.r, envLook.fog.g, envLook.fog.b);
        tintBehindGlass(out.rgba, out.x0, out.y0, out.w, out.h, cam, tp, wx, wy);
        if (pose.alpha < 1) {
            const uint32_t a = static_cast<uint32_t>(std::lround(std::max(0.0, pose.alpha) * 255));
            for (uint32_t& px : out.rgba) {
                px = (px & 0x00FFFFFFu) | ((((px >> 24) * a) / 255) << 24);
            }
        }
        g.drawPixelsRegion(out.rgba.data(), out.x0, out.y0, out.w, out.h, WIDTH, HEIGHT, leanRoll() != 0);
    }
}


void Game::tintBehindGlass(std::vector<uint32_t>& rgba, int x0, int y0, int w, int h, const m3::Camera& cam, double tilt,
                           double wx, double wy) const {
    const Vec2 e = eye();
    const double dist = std::hypot(wx - e.x, wy - e.y);
    if (dist < 1 || w <= 0 || h <= 0) {
        return;
    }
    // #803: the glass walls (windows, car glass) are picked out of every wall once per frame, not once per soldier,
    // and the scratch lists are reused instead of allocated on every call. (Thread-local: no shared state between
    // threads; keyed on the game, its clock and the wall count, so a new frame or a changed map rebuilds it.)
    struct GlassCache {
        const Game* game = nullptr;
        double at = -1;
        size_t wallCount = 0;
        std::vector<int> glass;
    };
    static thread_local GlassCache cache;
    if (cache.game != this || cache.at != timeNow || cache.wallCount != walls.size()) {
        cache.game = this;
        cache.at = timeNow;
        cache.wallCount = walls.size();
        cache.glass.clear();
        for (size_t i = 0; i < walls.size(); i++) {
            if ((wallMat[i] == WallMat::Car && !(wallTint[i] & kTintCarGlassOut)) || isWindowWall(static_cast<int>(i))) {
                cache.glass.push_back(static_cast<int>(i));
            }
        }
    }
    // Only glass near the line to him can be in front of him.
    static thread_local std::vector<int> near;
    near.clear();
    const double ux = (wx - e.x) / dist, uy = (wy - e.y) / dist;
    for (const int gi : cache.glass) {
        const size_t i = static_cast<size_t>(gi);
        const IRect& r = walls[i];
        const IRect grown{r.x - 40, r.y - 40, r.width + 80, r.height + 80};
        double t0, t1;
        if (raymath::rayBoxSpan(e.x, e.y, ux, uy, grown, t0, t1) && t0 < dist) {
            near.push_back(static_cast<int>(i));
        }
    }
    if (near.empty()) {
        return;
    }
    const double ca = std::cos(player.angle), sa = std::sin(player.angle);
    const double tc = std::cos(tilt), ts = std::sin(tilt);
    // The glass over pixel (x, y) of the sprite.
    auto glassAt = [&](int x, int y) {
        // The pixel's ray in the camera (x right, y up, z ahead), turned back out of the tilt into the world.
        const double cx = (x0 + x + 0.5 - cam.cx) / cam.f, cy = (cam.cy - (y0 + y + 0.5)) / cam.f;
        const double ly = tc * cy + ts, lz = -ts * cy + tc;
        const double dx = ca * lz - sa * cx, dy = sa * lz + ca * cx;
        const double hl = std::hypot(dx, dy);
        // He is about this far along this ray over the ground (the figure is a few units deep).
        const double reach = dist * (hl > 1e-9 ? (dx * ux + dy * uy) / hl : 1.0) - 8;
        return glassOnRay(dx, dy, ly, std::max(0.0, reach), &near);
    };
    auto blend = [](uint32_t& px, uint32_t g) {
        const uint32_t k = g >> 24, keep = 255 - k;
        const uint32_t gr = (g >> 16) & 0xFF, gg = (g >> 8) & 0xFF, gb = g & 0xFF;
        const uint32_t r = ((px & 0xFF) * keep + gr * k) / 255;
        const uint32_t gn = (((px >> 8) & 0xFF) * keep + gg * k) / 255;
        const uint32_t b = (((px >> 16) & 0xFF) * keep + gb * k) / 255;
        px = (px & 0xFF000000u) | (b << 16) | (gn << 8) | r;
    };
    // Tracing every pixel's ray through the glass was the cost of a close figure behind a window: sample the
    // corners of 4 px blocks instead, and fill a block whose four corners agree with that answer. Only blocks a
    // pane's edge crosses (the corners disagree) are traced pixel by pixel, so the edge stays sharp.
    constexpr int B = 4;
    const int gw = (w + B - 1) / B + 1, gh = (h + B - 1) / B + 1;
    static thread_local std::vector<uint32_t> grid;   // (#803: reused, not allocated per soldier)
    grid.assign(static_cast<size_t>(gw) * gh, 0);
    for (int gy = 0; gy < gh; gy++) {
        for (int gx = 0; gx < gw; gx++) {
            grid[static_cast<size_t>(gy) * gw + gx] = glassAt(std::min(gx * B, w - 1), std::min(gy * B, h - 1));
        }
    }
    for (int by = 0; by + 1 < gh; by++) {
        for (int bx = 0; bx + 1 < gw; bx++) {
            const uint32_t c00 = grid[static_cast<size_t>(by) * gw + bx], c10 = grid[static_cast<size_t>(by) * gw + bx + 1];
            const uint32_t c01 = grid[static_cast<size_t>(by + 1) * gw + bx], c11 = grid[static_cast<size_t>(by + 1) * gw + bx + 1];
            const bool same = c00 == c10 && c00 == c01 && c00 == c11;
            if (same && c00 == 0) {
                continue;
            }
            const int ye = std::min(h, (by + 1) * B), xe = std::min(w, (bx + 1) * B);
            for (int y = by * B; y < ye; y++) {
                for (int x = bx * B; x < xe; x++) {
                    uint32_t& px = rgba[static_cast<size_t>(y) * w + x];
                    if ((px >> 24) == 0) {
                        continue;
                    }
                    const uint32_t g = same ? c00 : glassAt(x, y);
                    if (g != 0) {
                        blend(px, g);
                    }
                }
            }
        }
    }
}

// A soldier wearing what the profile says, for the character screen: a fixed pose for comparing outfits.
void Game::drawCharacterPreview(Canvas& g, double cx, double feetY, double height, const Profile& p, double yaw) const {
    SoldierPose pose;
    pose.armed = false;
    const SoldierLook look = lookFromProfile(p);

    // Cache key: everything the figure is built from (the pose here is fixed; only the turn changes over time).
    const uint64_t lookKey = soldierLookKey(look);

    // Thread-local cache (max 8 entries, LRU)
    struct CachedPreviewModel {
        uint64_t key = 0;
        m3::Model model;
        int lastUsed = 0;
    };
    static thread_local std::vector<CachedPreviewModel> previewCache;
    static thread_local int frameCounter = 0;
    frameCounter++;

    m3::Model* modelPtr = nullptr;
    for (auto& cm : previewCache) {
        if (cm.key == lookKey) {
            cm.lastUsed = frameCounter;
            modelPtr = &cm.model;
            break;
        }
    }

    m3::Model modelStorage;
    if (!modelPtr) {
        modelStorage = posedSoldier(assetsDir, pose, look, 2);
        modelPtr = &modelStorage;
        if (previewCache.size() < 8) {
            previewCache.push_back({lookKey, std::move(modelStorage), frameCounter});
            modelPtr = &previewCache.back().model;
        } else {
            int lruIdx = 0, lruFrame = frameCounter;
            for (int i = 0; i < 8; ++i) {
                if (previewCache[i].lastUsed < lruFrame) {
                    lruFrame = previewCache[i].lastUsed;
                    lruIdx = i;
                }
            }
            previewCache[lruIdx] = {lookKey, std::move(modelStorage), frameCounter};
            modelPtr = &previewCache[lruIdx].model;
        }
    }

    const double depth = 3.2;
    m3::Xform xf;
    xf.r = m3::Mat3::rotY(kPi + 0.5 + yaw);
    xf.t = {0, 0, depth};
    m3::Camera cam;
    cam.f = height * depth;
    cam.cx = cx;
    cam.cy = feetY;
    cam.nearZ = 0.1;
    m3::Light light;
    light.dir = {-0.45, 0.75, -0.5};
    light.ambient = 0.5;
    light.brightness = 1.05;
    static thread_local m3::RasterOut out;
    if (m3::rasterize(*modelPtr, xf, cam, light, WIDTH, HEIGHT, nullptr, 1.0, out)) {
        g.drawPixelsRegion(out.rgba.data(), out.x0, out.y0, out.w, out.h, WIDTH, HEIGHT, false);
    }
}

void Game::drawSniperGlint(Canvas& g, double gx, double gy, double bodyH, double k) const {
    const double pulse = 0.75 + 0.25 * std::sin(timeNow * 18.0);
    const int a = static_cast<int>(255 * k * pulse);
    g.setStroke(1.2);
    g.setColor(RGBA(255, 40, 30, static_cast<int>(110 * k)));
    g.drawLine(gx, gy, WIDTH * 0.5 + (gx - WIDTH * 0.5) * 0.15, HEIGHT * 0.62);
    const double r = std::max(3.0, bodyH * 0.07) * (0.6 + 0.8 * k) * pulse;
    g.setColor(RGBA(255, 250, 225, a));
    g.fillOval(gx - r * 0.5, gy - r * 0.5, r, r);
    const double xs[4] = {gx - r * 2.2, gx, gx + r * 2.2, gx};
    const double ys[4] = {gy, gy - r * 0.18, gy, gy + r * 0.18};
    g.fillPolygon(xs, ys, 4);
    const double xs2[4] = {gx, gx - r * 0.18, gx, gx + r * 0.18};
    const double ys2[4] = {gy - r * 1.6, gy, gy + r * 1.6, gy};
    g.fillPolygon(xs2, ys2, 4);
    g.setStroke(1);
}

void Game::drawWorldActorMarks(Canvas& g) const {
    w3d::View view;
    fillWorldCamera(view);
    static std::vector<WorldActorMark> marks;   // main thread only (the HUD)
    worldActorMarks(view, marks);
    for (const WorldActorMark& m : marks) {
        // (Legacy draws these before the gun, which hides them; here the gun is already on screen: skip covered ones.)
        if (m.glint && !heldItemCovers(m.gx, m.gy)) drawSniperGlint(g, m.gx, m.gy, m.bodyH, m.aim);
        if (!heldItemCovers(m.x, m.top + 6))
            drawAlertMarker(g, static_cast<int>(m.x), static_cast<int>(m.top), static_cast<int>(m.bodyH), *m.enemy);
    }
}

// "?" / "!" over the head of a visible enemy: faint while they are
// noticing something, yellow when suspicious, orange alert, red in combat.
void Game::drawAlertMarker(Canvas& g, int screenX, int topY, int bodyH, const Enemy& enemy) const {
    if (enemy.surrendered) {
        return;
    }
    const AwareState st = enemy.aw.state;
    RGBA col;
    std::string mark;
    switch (st) {
        case AwareState::Unaware: {
            double hint = std::max(enemy.aw.suspicion / bal::SUSPICIOUS_AT, enemy.aw.sight / bal::GLIMPSE_AT);
            if (hint < 0.3) {
                return;
            }
            col = RGBA(255, 255, 255, static_cast<int>(std::min(1.0, hint) * 150));
            mark = "?";
            break;
        }
        case AwareState::Suspicious: col = RGBA(255, 214, 60); mark = "?"; break;
        case AwareState::Alert: col = RGBA(255, 140, 40); mark = "!"; break;
        case AwareState::Combat: col = RGBA(255, 62, 50); mark = "!"; break;
    }
    int size = bodyH < 70 ? 14 : bodyH < 150 ? 20 : 28;
    if (enemy.markerT < 0.25 && st != AwareState::Unaware) {
        size = size == 14 ? 20 : 28;  // pop when the state just changed
    }
    g.setFont(size, true);
    int w = g.stringWidth(mark);
    g.setColor(RGBA(0, 0, 0, col.a / 2));
    g.drawString(mark, screenX - w / 2 + 1, topY + 1);
    g.setColor(col);
    g.drawString(mark, screenX - w / 2, topY);
}

// #860: a soldier noticing you from off screen (behind or to the side) gets a chevron on a ring round the crosshair
// pointing his way, and that edge of the screen takes a faint tint in his alert colour. Same colours and threshold
// as the "?" / "!" over a visible soldier (drawAlertMarker), so a guard filling his sight meter behind you is not
// silent.
void Game::drawOffscreenDetection(Canvas& g) const {
    if (player.health <= 0 || missionDone) {
        return;
    }
    const Vec2 e = eye();
    const double half = viewFov() / 2;
    const double cx = WIDTH / 2.0, cy = HEIGHT / 2.0;
    const double ring = std::min(WIDTH, HEIGHT) * 0.17;
    double tintL = 0, tintR = 0;
    RGBA colL(255, 255, 255, 0), colR(255, 255, 255, 0);
    for (const Enemy& en : enemies) {
        if (en.dead || en.surrendered) {
            continue;
        }
        const AwareState st = en.aw.state;
        double k;
        RGBA col;
        switch (st) {
            case AwareState::Unaware: {
                const double hint = std::max(en.aw.suspicion / bal::SUSPICIOUS_AT, en.aw.sight / bal::GLIMPSE_AT);
                if (hint < 0.3 && en.aw.sight <= 0.3) {
                    continue;
                }
                k = std::min(1.0, std::max(hint, en.aw.sight));
                col = RGBA(255, 255, 255);
                break;
            }
            case AwareState::Suspicious: k = 1.0; col = RGBA(255, 214, 60); break;
            case AwareState::Alert: k = 1.0; col = RGBA(255, 140, 40); break;
            case AwareState::Combat: k = 1.0; col = RGBA(255, 62, 50); break;
            default: continue;
        }
        const double rel = normAng(std::atan2(en.y - e.y, en.x - e.x) - player.angle);
        if (std::fabs(rel) < half) {
            continue;   // in the view: drawAlertMarker marks him over his head
        }
        // The chevron: rel 0 is straight up from the crosshair, positive to the right, behind is straight down.
        const double pulse = st == AwareState::Unaware ? 0.75 + 0.25 * std::sin(timeNow * 7.0) : 1.0;
        const int a = static_cast<int>(std::min(1.0, k) * 210 * pulse);
        const double dx = std::sin(rel), dy = -std::cos(rel);
        const double px = cx + dx * ring, py = cy + dy * ring;
        const double nx = -dy, ny = dx;   // across the arrow
        const double tip = 14, back = 6, wide = 11;
        const double xs[4] = {px + dx * tip, px - dx * back + nx * wide, px, px - dx * back - nx * wide};
        const double ys[4] = {py + dy * tip, py - dy * back + ny * wide, py, py - dy * back - ny * wide};
        g.setColor(RGBA(0, 0, 0, a / 2));
        const double xsS[4] = {xs[0] + 1, xs[1] + 1, xs[2] + 1, xs[3] + 1};
        const double ysS[4] = {ys[0] + 1, ys[1] + 1, ys[2] + 1, ys[3] + 1};
        g.fillPolygon(xsS, ysS, 4);
        g.setColor(col.withAlpha(a));
        g.fillPolygon(xs, ys, 4);
        // The edge tint: the strongest threat on each side sets its colour.
        double& t = rel > 0 ? tintR : tintL;
        RGBA& c = rel > 0 ? colR : colL;
        const double w = k * (st == AwareState::Unaware ? 0.6 : 1.0) * pulse;
        if (w > t) {
            t = w;
            c = col;
        }
    }
    // A soft band down each threatened edge, fading inward.
    constexpr int kStrips = 8;
    const double bandW = WIDTH * 0.06;
    for (int side = 0; side < 2; side++) {
        const double t = side == 0 ? tintL : tintR;
        if (t <= 0) {
            continue;
        }
        const RGBA c = side == 0 ? colL : colR;
        for (int i = 0; i < kStrips; i++) {
            const double f = 1.0 - static_cast<double>(i) / kStrips;
            g.setColor(c.withAlpha(static_cast<int>(70 * t * f * f)));
            const double sw = bandW / kStrips;
            const double x = side == 0 ? i * sw : WIDTH - (i + 1) * sw;
            g.fillRect(x, 0, sw + 0.5, HEIGHT);
        }
    }
}
