#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "core/Cosmetics.h"
#include "core/PerfStats.h"
#include "game/Game.h"
#include "game/TiltScope.h"
#include "gfx/Canvas.h"
#include "gfx/Raster3D.h"

using namespace cfg;

// How the player's profile dresses a soldier (third person and the character screen).
SoldierLook lookFromProfile(const Profile& p) {
    const cosmetics::UniformDef& u = cosmetics::uniform(p.uniform);
    SoldierLook look{u.uniform, u.uniformDark, u.pants, u.vest, u.helmet, u.gear, pal::Skin};
    look.helmetStyle = static_cast<int>(cosmetics::helmet(p.helmet).style);
    look.nvgType = p.nvg;
    look.skin = cosmetics::skinTone(p.skin);
    look.vest = cosmetics::vestStyleColor(p.vestStyle, u.vest);
    look.face = p.face;
    look.pack = p.pack;
    return look;
}

// ============================================================
// ENEMIES
// ============================================================

// Can any part of a body standing at (x, y) be seen from `from`? Lines go to the middle and to
// either side of it, so a pole in front of the middle does not hide the whole body.
bool Game::partlyVisible(Vec2 from, double x, double y) const {
    const double dx = x - from.x;
    const double dy = y - from.y;
    const double d = std::hypot(dx, dy);
    if (d < 1) {
        return true;
    }
    // Standing on a prop (a crate, a car roof), the eye is over it: anything no taller than what is underfoot
    // cannot hide a soldier. Without this the prop under the player blocked every line out of it, and no soldier
    // was drawn until the player stepped down.
    const double minH = std::max(0.45, player.jumpH + 0.01);
    for (double off : {0.0, -13.0, 13.0, -26.0, 26.0}) {
        if (los(from.x, from.y, x - dy / d * off, y + dx / d * off, minH)) {
            return true;
        }
    }
    return false;
}

// How far past the edge of the view a soldier's middle may be and still be drawn, because the body is wide on
// screen. Capped: close up the raw 40 / distance grows without limit, which kept bodies you had walked past
// (behind you) on the screen.
double Game::enemyWallHeight(double projScale, double depth) {
    return std::max(24.0, std::min(HEIGHT * 14.0, projScale / std::max(1.0, depth)));
}

namespace {
constexpr double kCorpseCullDist = 55;
}

double Game::enemyCullAngle(double distance) {
    return 0.2 + std::min(0.35, 40.0 / std::max(1.0, distance));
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
    for (const Enemy& enemy : enemies) {
        who.push_back({&enemy, 0.0});
    }
    if (groundBelow() && !brokenPanes.empty() && gpuWorldFrame) {   // the raycaster has no street below to stand them on
        for (const Enemy& enemy : levels[0].enemies) {
            if (outsideBuilding(enemy.x, enemy.y)) {
                who.push_back({&enemy, 1.0});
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
                who.push_back({&enemy, -static_cast<double>(otherDz)});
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
                who.push_back({&enemy, -1.0});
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

SoldierLook lookForEnemy(const Enemy& enemy) {
    static const SoldierLook kLooks[3] = {
        // Woodland, desert, urban.
        {RGBA(66, 84, 60), RGBA(42, 56, 40), RGBA(56, 66, 50), RGBA(72, 78, 56), RGBA(70, 78, 58),
         RGBA(30, 33, 28), pal::Skin},
        {RGBA(150, 128, 96), RGBA(110, 92, 66), RGBA(128, 110, 82), RGBA(118, 104, 76), RGBA(136, 118, 88),
         RGBA(58, 50, 40), RGBA(198, 150, 112)},
        {RGBA(76, 82, 96), RGBA(50, 54, 66), RGBA(58, 62, 74), RGBA(40, 44, 50), RGBA(46, 50, 56),
         RGBA(26, 28, 32), RGBA(170, 126, 96)},
    };
    SoldierLook look = kLooks[enemy.variant % 3];
    look.hostile = true;
    if (enemy.type == EnemyType::MachineGunner) {
        look.uniform = RGBA(58, 60, 54);
        look.uniformDark = RGBA(38, 40, 36);
        look.pants = RGBA(48, 50, 46);
        look.vest = RGBA(34, 36, 34);
        look.helmet = RGBA(44, 48, 42);
        look.helmetStyle = static_cast<int>(cosmetics::HelmetStyle::Heavy);
        look.pack = 0;
    } else if (enemy.type == EnemyType::Sniper) {
        look.uniform = RGBA(84, 98, 58);
        look.uniformDark = RGBA(58, 70, 40);
        look.pants = RGBA(74, 84, 52);
        look.vest = RGBA(92, 96, 64);
        look.helmet = RGBA(96, 104, 66);
        look.helmetStyle = static_cast<int>(cosmetics::HelmetStyle::Boonie);
        look.face = 4;
        look.pack = 3;
    }
    return look;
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
    pose.speed01 = std::max(0.0, std::min(1.0, std::hypot(enemy.vx, enemy.vy) / 120.0));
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
    pose.weapon = static_cast<int>(enemy.type);
    // Soldiers stay readable at night but are clearly dimmer. Distance no longer darkens them: drawSoldier3D fades
    // them into the fog colour like the walls, and darkening as well turned far soldiers into black cut-outs.
    pose.brightness = static_cast<int>(230 * (0.42 + 0.58 * std::min(1.0, ambientNow() * litFactor(enemy.x, enemy.y))));
    pose.flash = enemy.flash > 0;
    if (flashlightOn()) {
        const double rel = normAng(std::atan2(enemy.y - cam.y, enemy.x - cam.x) - player.angle);
        pose.brightness = std::min(255, static_cast<int>(pose.brightness * (1.0 + 0.7 * flashlightBoost(rel, distance))));
    }
    // Out in the sun the shadow lies away from it, long when the sun is low, and fades in the shade.
    if (envLook.sunStrength > 0.05 && outdoor(zoneAt(enemy.x, enemy.y))) {
        const double ca = std::cos(envLook.sunAz), sa = std::sin(envLook.sunAz);
        const double lateral = -(ca * rightX + sa * rightY);
        const double away = -(ca * std::cos(player.angle) + sa * std::sin(player.angle));
        const double len = std::min(2.4, 1.0 / std::tan(std::max(0.12, envLook.sunElev))) * pose.height * 0.9;
        pose.shadowDx = lateral * len;
        pose.shadowDy = -away * len * 0.3;
        pose.shadowA = static_cast<int>(95 * envLook.sunStrength * std::min(1.0, shadeAt(enemy.x, enemy.y) / 0.8));
    }
    // The ground under a far soldier is fogged too, so his shadow fades with it (never to 0: that means the blob).
    const double groundFog = envLook.fogAmount(std::hypot(enemy.x - cam.x, enemy.y - cam.y));
    if (pose.shadowA > 0) {
        pose.shadowA = std::max(1, static_cast<int>(pose.shadowA * (1.0 - groundFog)));
    }

    // The flat work on the ground (shadow, blood) is drawn in the slid picture and carried into a tilted one.
    std::unique_ptr<TiltScope> groundTilt = std::make_unique<TiltScope>(g, *this, pose.x, pose.feetY);
    if (enemy.dead) {
        // The shadow stays flat on the ground: drawn here, before the body topples, not inside the rotated figure.
        g.setColor(RGBA(0, 0, 0, static_cast<int>(70 * pose.alpha)));
        g.fillOval(pose.x - pose.height * 0.4, pose.feetY - pose.height * 0.03, pose.height * 0.8, pose.height * 0.08);
        pose.shadowA = -1;
    }

    SoldierLook look = lookForEnemy(enemy);
    if (pose.flash) {
        look.skin = pal::White;
    }

    if (enemy.dead && settings_.gore && groundTilt->ok && !gpuWorldFrame) {
        // A pool spreading under the body for the first few seconds. (The GPU floor draws the real pool, soft-edged,
        // from the paint grid: this flat oval on top of it was a pixelated second pool.)
        const double grow = std::min(1.0, enemy.deathT / 4.0);
        const double w = pose.height * (0.18 + 0.5 * std::sqrt(grow));
        g.setColor(RGBA(96, 8, 10, static_cast<int>(200 * pose.alpha)));
        g.fillOval(pose.x - w, pose.feetY - w * 0.14, w * 2, w * 0.3);
        g.setColor(RGBA(130, 14, 16, static_cast<int>(120 * pose.alpha)));
        g.fillOval(pose.x - w * 0.7, pose.feetY - w * 0.1, w * 1.4, w * 0.2);
    }
    if (groundTilt->ok && std::find(gpuSoldierActors.begin(), gpuSoldierActors.end(), &enemy) == gpuSoldierActors.end()) {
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
    if (std::find(gpuSoldierActors.begin(), gpuSoldierActors.end(), &enemy) == gpuSoldierActors.end()) {
        drawSoldier3D(g, pose, look, enemy.x, enemy.y, (eyeFrac() + drop - lift) * WALL_WORLD_HEIGHT, facing, 0, 1, drop != 0);
    }

    // A sniper taking aim: his scope glints and a thin laser reaches out toward you, brighter as the shot nears.
    if (enemy.type == EnemyType::Sniper && !enemy.dead && enemy.aimT > bal::SNIPER_AIM_TIME * bal::SNIPER_GLINT_MIN
            && drop == 0 && !occluded(screenX, distance)) {
        const double k = std::min(1.0, enemy.aimT / bal::SNIPER_AIM_TIME);
        double gx, gy, gk;
        if (tiltPoint(screenX, pose.feetY - pose.height * 0.86, gx, gy, &gk)) {
            const double pulse = 0.75 + 0.25 * std::sin(timeNow * 18.0);
            const int a = static_cast<int>(255 * k * pulse);
            g.setStroke(1.2);
            g.setColor(RGBA(255, 40, 30, static_cast<int>(110 * k)));
            g.drawLine(gx, gy, WIDTH * 0.5 + (gx - WIDTH * 0.5) * 0.15, HEIGHT * 0.62);
            const double r = std::max(3.0, pose.height * gk * 0.07) * (0.6 + 0.8 * k) * pulse;
            g.setColor(RGBA(255, 250, 225, a));
            g.fillOval(gx - r * 0.5, gy - r * 0.5, r, r);
            const double xs[4] = {gx - r * 2.2, gx, gx + r * 2.2, gx};
            const double ys[4] = {gy, gy - r * 0.18, gy, gy + r * 0.18};
            g.fillPolygon(xs, ys, 4);
            const double xs2[4] = {gx, gx - r * 0.18, gx, gx + r * 0.18};
            const double ys2[4] = {gy - r * 1.6, gy, gy + r * 1.6, gy};
            g.fillPolygon(xs2, ys2, 4);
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
// Soldiers are 3D figures (buildSoldierModel, SoldierModel.cpp) put through the same camera as the walls and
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
    const double tp = tiltCam ? player.pitch : 0.0, tc = std::cos(tp), ts = std::sin(tp);
    if (camZ < 4 && !tiltCam) {
        return;
    }
    const double tall = 0.52 * WALL_WORLD_HEIGHT;
    const int lod = std::min(soldierDetailFor(pose.height), pose.maxDetail);
    m3::Model model;
    {
        PERF_SCOPE("soldier model build");
        model = pose.rag != nullptr ? buildSoldierRagdollModel(pose.rag, look, lod, pose.weapon)
                                    : buildSoldierModel(pose, look, lod);
    }
    const m3::Mat3 body = m3::Mat3::rotZ(topple) * m3::Mat3::scale(tall, tall * squash, tall);
    double lift = 0;   // a body toppling about its feet would sink its far shoulder into the floor
    if (topple != 0) {
        for (const m3::Poly3& p : model.polys) {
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
    if (m3::rasterize(model, xf, cam, light, WIDTH, HEIGHT, depthFor(otherFloor), 1.0, out, clip)) {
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

namespace {
// Where a ray from (x, y) along (ca, sa) enters and leaves a box, as distances; false when it misses.
bool rayBox(double x, double y, double ca, double sa, const IRect& r, double& t0, double& t1) {
    t0 = -1e18;
    t1 = 1e18;
    const double lo[2] = {static_cast<double>(r.x), static_cast<double>(r.y)};
    const double hi[2] = {static_cast<double>(r.x + r.width), static_cast<double>(r.y + r.height)};
    const double o[2] = {x, y}, d[2] = {ca, sa};
    for (int k = 0; k < 2; k++) {
        if (std::fabs(d[k]) < 1e-12) {
            if (o[k] < lo[k] || o[k] > hi[k]) {
                return false;
            }
            continue;
        }
        const double a = (lo[k] - o[k]) / d[k], b = (hi[k] - o[k]) / d[k];
        t0 = std::max(t0, std::min(a, b));
        t1 = std::min(t1, std::max(a, b));
    }
    return t1 >= std::max(0.0, t0);
}
}

uint32_t Game::glassOnRay(double dx, double dy, double dz, double maxDist, const std::vector<int>* only) const {
    const double hl = std::hypot(dx, dy);
    if (hl < 1e-9) {
        return 0;
    }
    const Vec2 e = eye();
    const double ca = dx / hl, sa = dy / hl, rise = dz / hl;   // height gained per unit over the ground
    const double eyeZ = eyeFrac() * WALL_WORLD_HEIGHT;
    const size_t n = only ? only->size() : walls.size();
    for (size_t k = 0; k < n; k++) {
        const int i = only ? (*only)[k] : static_cast<int>(k);
        const size_t si = static_cast<size_t>(i);
        const bool car = wallMat[si] == WallMat::Car && !(wallTint[si] & kTintCarGlassOut);
        if (!car && !isWindowWall(i)) {
            continue;
        }
        double t0, t1;
        if (!rayBox(e.x, e.y, ca, sa, walls[si], t0, t1) || t0 < 0 || t0 >= maxDist) {
            continue;
        }
        const IRect& r = walls[si];
        if (car) {
            // The cabin (carBody): between the waist and the roof, from a little behind the bonnet to ahead of the boot.
            const double top = wallHeight[si] * WALL_WORLD_HEIGHT;
            const bool alongX = r.width >= r.height;
            const double a0 = alongX ? r.x : r.y, len = alongX ? r.width : r.height;
            for (double t : {t0, std::min(t1, maxDist), (t0 + std::min(t1, maxDist)) * 0.5}) {
                const double z = eyeZ + rise * t;
                const double along = (alongX ? e.x + ca * t : e.y + sa * t) - a0;
                if (z >= top * 0.52 - 1 && z <= top - 3 && along >= len * 0.15 && along <= len * 0.8) {
                    return 0xA0000000u | 0x24303c;   // dark tinted car glass
                }
            }
        } else {
            const double z = eyeZ + rise * t0;
            const int key = paneKey(i, e.x + ca * t0, e.y + sa * t0);
            if (key >= 0 && !paneBroken(key) && z >= windows::kLow * WALL_WORLD_HEIGHT && z <= windows::kHigh * WALL_WORLD_HEIGHT) {
                return 0x60000000u | 0x7d9ab4;   // a window pane
            }
        }
    }
    return 0;
}

void Game::tintBehindGlass(std::vector<uint32_t>& rgba, int x0, int y0, int w, int h, const m3::Camera& cam, double tilt,
                           double wx, double wy) const {
    const Vec2 e = eye();
    const double dist = std::hypot(wx - e.x, wy - e.y);
    if (dist < 1 || w <= 0 || h <= 0) {
        return;
    }
    // Only glass near the line to him can be in front of him.
    std::vector<int> near;
    const double ux = (wx - e.x) / dist, uy = (wy - e.y) / dist;
    for (size_t i = 0; i < walls.size(); i++) {
        if (!(wallMat[i] == WallMat::Car && !(wallTint[i] & kTintCarGlassOut)) && !isWindowWall(static_cast<int>(i))) {
            continue;
        }
        const IRect& r = walls[i];
        const IRect grown{r.x - 40, r.y - 40, r.width + 80, r.height + 80};
        double t0, t1;
        if (rayBox(e.x, e.y, ux, uy, grown, t0, t1) && t0 < dist) {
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
    std::vector<uint32_t> grid(static_cast<size_t>(gw) * gh);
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

// A soldier wearing what the profile says, for the character screen: turning slowly on the spot.
void Game::drawCharacterPreview(Canvas& g, double cx, double feetY, double height, const Profile& p, double time) const {
    SoldierPose pose;
    pose.raise = 0.55;
    pose.idle = time;
    SoldierLook look = lookFromProfile(p);
    look.nvgDown = p.nvg > 0 && std::sin(time * 0.9) > 0.2;  // flips the tubes down every few seconds
    const double depth = 3.2;
    m3::Xform xf;
    xf.r = m3::Mat3::rotY(kPi + 0.5 + 0.4 * std::sin(time * 0.45));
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
    m3::RasterOut out;
    if (m3::rasterize(buildSoldierModel(pose, look, 2), xf, cam, light, WIDTH, HEIGHT, nullptr, 1.0, out)) {
        g.drawPixelsRegion(out.rgba.data(), out.x0, out.y0, out.w, out.h, WIDTH, HEIGHT, false);
    }
}

// "?" / "!" over the head of a visible enemy: faint while they are
// noticing something, yellow when suspicious, orange alert, red in combat.
void Game::drawAlertMarker(Canvas& g, int screenX, int topY, int bodyH, const Enemy& enemy) const {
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
