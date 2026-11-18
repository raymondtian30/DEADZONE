#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "game/Game.h"
#include "game/HeliModel.h"
#include "gfx/Canvas.h"
#include "gfx/Raster3D.h"

// The reinforcement helicopter and its ropes (with the men on them), drawn. Its flight is in GameHeli.cpp.

using namespace cfg;

namespace {
using Phase = Game::Heli::Phase;
} // namespace

void Game::drawHeli(Canvas& g) const {
    const bool shown = heli_.flying() || heli_.phase == Phase::Falling || heli_.phase == Phase::Wreck;
    if (!shown || curLevel != 0) {
        return;
    }
    // The raycaster keeps no depth for ceilings: from indoors there it would show through the roof.
    if (!gpuWorldFrame && !outdoor(zoneAt(player.x, player.y))) {
        return;
    }
    const helimodel::HeliModel& hm = helimodel::get(assetsDir);
    const double s = bal::HELI_SCALE;
    const bool wreck = heli_.phase == Phase::Wreck;

    const Vec2 e = eye();
    const double ca = std::cos(player.angle), sa = std::sin(player.angle);
    const double rx = -sa, ry = ca;
    const double dx = heli_.x - e.x, dy = heli_.y - e.y;
    const double camZ = dx * ca + dy * sa;
    const double reach = 10.5 * s;   // the rotor tips
    if (camZ < -reach && !tiltCam) {
        return;
    }
    // Falling it rolls; the wreck lies on its side a little.
    const double roll = heli_.phase == Phase::Falling ? std::min(0.6, heli_.t * 0.5) : wreck ? 0.22 : 0.0;
    const double pitch = heli_.phase == Phase::Inbound ? 0.08 : heli_.phase == Phase::Leaving ? 0.1 : 0.0;   // nose down under way
    m3::Xform xf;
    xf.r = m3::Mat3::rotY(heli_.heading - player.angle) * m3::Mat3::rotX(-pitch) * m3::Mat3::rotZ(roll);
    const double eyeZ = eyeFrac() * WALL_WORLD_HEIGHT;
    xf.t = {dx * rx + dy * ry, heli_.z - eyeZ, camZ};
    m3::Camera cam;
    cam.f = focal();
    cam.cx = WIDTH / 2.0;
    cam.cy = cameraHorizon();
    const double tp = tiltCam ? player.pitch : 0.0;
    if (tiltCam) {
        const m3::Mat3 tilt = m3::Mat3::rotX(-tp);
        xf.r = tilt * xf.r;
        xf.t = tilt.mul(xf.t);
        cam.cy = HEIGHT / 2.0;
        if (xf.t.z + reach < 4) {
            return;
        }
    }
    cam.nearZ = 2;
    m3::Light light;
    light.ambient = 0.5;
    light.brightness = std::max(0.25, 0.42 + 0.58 * std::min(1.0, ambientNow()));
    if (envLook.sunStrength > 0.05) {
        const double sx = std::cos(envLook.sunAz), sy = std::sin(envLook.sunAz), ce = std::cos(envLook.sunElev);
        light.dir = {(sx * rx + sy * ry) * ce, std::sin(envLook.sunElev), (sx * ca + sy * sa) * ce};
        if (tiltCam) {
            light.dir = m3::Mat3::rotX(-tp).mul(light.dir);
        }
    } else {
        light.dir = {-0.3, 0.85, -0.45};
    }
    // Body, then the rotors turned to this frame's angles (kept in one model, so the depth sorts them together).
    // The buffer lives between frames: the hull is copied in once, and the rotor polygons are rewritten in place
    // (no allocation), and not at all while the angles have not moved (the wreck, a paused game).
    static thread_local m3::Model scene;
    static thread_local const m3::Model* sceneBase = nullptr;
    static thread_local double sceneRotor = -1e9, sceneTail = -1e9;
    const m3::Model& base = wreck ? hm.wreck : hm.body;
    const double rotorA = wreck ? 0.4 : heli_.rotor, tailA = wreck ? 0.3 : heli_.tailRotor;
    const size_t nb = base.polys.size(), nr = hm.rotor.polys.size(), nt = hm.tail.polys.size();
    if (sceneBase != &base || scene.polys.size() != nb + nr + nt) {
        scene.polys = base.polys;
        scene.polys.resize(nb + nr + nt);
        sceneBase = &base;
        sceneRotor = sceneTail = -1e9;
    }
    auto setPart = [&](const m3::Model& part, size_t at, const m3::Mat3& r, m3::V3 t) {
        for (const m3::Poly3& p : part.polys) {
            m3::Poly3& q = scene.polys[at++];
            q = p;
            for (int c = 0; c < q.n; c++) {
                q.p[c] = r.mul(p.p[c]) + t;
                q.vn[c] = r.mul(p.vn[c]);
            }
            q.normal = r.mul(p.normal);
            if (wreck) {
                q.color = RGBA(20, 19, 18);
            }
        }
    };
    if (rotorA != sceneRotor) {
        setPart(hm.rotor, nb, m3::Mat3::rotY(rotorA), {0, hm.rotorZ * s, hm.rotorX * s});
        sceneRotor = rotorA;
    }
    if (tailA != sceneTail) {
        setPart(hm.tail, nb + nr, m3::Mat3::rotX(tailA), {-hm.tailY * s, hm.tailZ * s, hm.tailX * s});
        sceneTail = tailA;
    }
    static thread_local m3::RasterOut out;
    if (m3::rasterize(scene, xf, cam, light, WIDTH, HEIGHT, depthFor(false), 1.0, out, m3::RasterClip{})) {
        const double dz = heli_.z + 1.5 * s - eyeZ;
        m3::fogPixels(out.rgba, envLook.fogAmount(std::sqrt(dx * dx + dy * dy + dz * dz)), envLook.fog.r, envLook.fog.g,
                      envLook.fog.b);
        g.drawPixelsRegion(out.rgba.data(), out.x0, out.y0, out.w, out.h, WIDTH, HEIGHT, leanRoll() != 0);
    }
}

// The fast ropes hanging from both doors while it unloads, and the soldiers sliding down them.
void Game::drawRopes(Canvas& g) const {
    if (curLevel != 0 || heli_.phase != Phase::Hover || heli_.landed()) {
        return;
    }
    if (!gpuWorldFrame && !outdoor(zoneAt(player.x, player.y))) {
        return;
    }
    const helimodel::HeliModel& hm = helimodel::get(assetsDir);
    const double s = bal::HELI_SCALE;
    const Vec2 e = eye();
    const double ca = std::cos(player.angle), sa = std::sin(player.angle);
    const double rx = -sa, ry = ca;
    const double eyeZ = eyeFrac() * WALL_WORLD_HEIGHT;
    const double tp = tiltCam ? player.pitch : 0.0, tc = std::cos(-tp), ts = std::sin(-tp);
    const float* depth = depthFor(false);
    auto project = [&](double wx, double wy, double wz, double& sx, double& sy, double& z) {
        const double dx = wx - e.x, dy = wy - e.y;
        double X = dx * rx + dy * ry, Y = wz - eyeZ, Z = dx * ca + dy * sa;
        if (tiltCam) {
            const double y2 = Y * tc + Z * ts, z2 = Z * tc - Y * ts;
            Y = y2;
            Z = z2;
        }
        if (Z < 4) {
            return false;
        }
        sx = WIDTH / 2.0 + focal() * X / Z;
        sy = (tiltCam ? HEIGHT / 2.0 : cameraHorizon()) - focal() * Y / Z;
        z = Z;
        return true;
    };
    // A rope in short pieces, each drawn only where nothing nearer stands in front of it.
    auto rope = [&](Vec2 top, double topZ, Vec2 bottom) {
        const int n = 12;
        double px = 0, py = 0, pz = 0;
        bool have = false;
        g.setStroke(2.0);
        g.setColor(RGBA(40, 34, 26, 230));
        for (int i = 0; i <= n; i++) {
            const double k = i / static_cast<double>(n);
            const double sway = std::sin(timeNow * 2.3 + k * 3.0) * 6.0 * k;
            double sx, sy, z;
            if (!project(top.x + (bottom.x - top.x) * k + sway, top.y + (bottom.y - top.y) * k, topZ * (1 - k), sx, sy, z)) {
                have = false;
                continue;
            }
            if (have) {
                const int mx = static_cast<int>((sx + px) / 2), my = static_cast<int>((sy + py) / 2);
                const bool hidden = depth != nullptr && mx >= 0 && my >= 0 && mx < WIDTH && my < HEIGHT
                        && depth[static_cast<size_t>(my) * WIDTH + mx] < (z + pz) / 2;
                if (!hidden) {
                    g.drawLine(px, py, sx, sy);
                }
            }
            px = sx;
            py = sy;
            pz = z;
            have = true;
        }
        g.setStroke(1);
    };
    for (int side : {1, -1}) {
        const Vec2 top = heliLocal(hm.ropeX, side * hm.ropeY);
        rope(top, heli_.z + hm.ropeZ * s, top);
    }
    static const SoldierLook kLook{RGBA(66, 84, 60), RGBA(42, 56, 40), RGBA(56, 66, 50), RGBA(72, 78, 56),
                                   RGBA(70, 78, 58), RGBA(30, 33, 28), RGBA(214, 170, 134)};
    for (const Heli::Roper& r : heli_.ropers) {
        Vec2 at;
        double feetZ = 0;
        roperPlace(r, at, feetZ);
        const double wx = at.x, wy = at.y;
        SoldierPose pose;
        pose.height = 100;
        pose.handsUp = true;   // both hands up on the rope
        pose.armed = false;
        pose.brightness = static_cast<int>(230 * (0.42 + 0.58 * std::min(1.0, ambientNow())));
        pose.idle = timeNow;
        SoldierLook look = kLook;
        look.hostile = true;
        drawSoldier3D(g, pose, look, wx, wy, eyeZ - feetZ, heli_.heading + r.side * kPi / 2, 0, 1, false);
    }
}
