#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "core/Cosmetics.h"
#include "core/Lens.h"
#include "game/Game.h"
#include "game/RayMath.h"

// What the player can see and how the view is set up (visibility lines, culling, glass on a line of sight, the
// lens parameters, the depth buffer to clip against), without drawing anything. Kept apart from the drawing files
// so that simulation code and the tests can later be built without them (OGRE plan R03a).

using namespace cfg;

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

double Game::enemyCullAngle(double distance) {
    return 0.2 + std::min(0.35, 40.0 / std::max(1.0, distance));
}

uint32_t Game::glassOnRay(double dx, double dy, double dz, double maxDist, const std::vector<int>* only) const {
    if (std::hypot(dx, dy) < 1e-9) {
        return 0;
    }
    return glassOnRayFrom(eye(), eyeFrac() * WALL_WORLD_HEIGHT, dx, dy, dz, maxDist, only);
}

uint32_t Game::glassOnRayFrom(Vec2 e, double eyeZ, double dx, double dy, double dz, double maxDist,
                              const std::vector<int>* only) const {
    const double hl = std::hypot(dx, dy);
    if (hl < 1e-9) {
        return 0;
    }
    const double ca = dx / hl, sa = dy / hl, rise = dz / hl;   // height gained per unit over the ground
    const size_t n = only ? only->size() : walls.size();
    for (size_t k = 0; k < n; k++) {
        const int i = only ? (*only)[k] : static_cast<int>(k);
        const size_t si = static_cast<size_t>(i);
        const bool car = wallMat[si] == WallMat::Car && !(wallTint[si] & kTintCarGlassOut);
        if (!car && !isWindowWall(i)) {
            continue;
        }
        double t0, t1;
        if (!raymath::rayBoxSpan(e.x, e.y, ca, sa, walls[si], t0, t1) || t0 < 0 || t0 >= maxDist) {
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

lens::Params Game::lensParams() const {
    lens::Params p = lens::params(settings_.lens, ads01, thirdPerson, timeNow);
    p.dt = static_cast<float>(lastDt_);
    p.adapt = true;
    if (!p.on) {
        p.vigMax = 0;   // optics off: the canvas draws the old vignette under the gun, as before
    }
    if (nvgOn && profile_.nvg > 0) {
        const cosmetics::NvgDef& nd = cosmetics::nvg(profile_.nvg);
        p.nvg = true;
        p.nvgGain = static_cast<float>(nd.gain * nvgbat::flicker(nvgCharge, timeNow));
        p.nvgTint[0] = nd.tint.r / 255.0f;
        p.nvgTint[1] = nd.tint.g / 255.0f;
        p.nvgTint[2] = nd.tint.b / 255.0f;
        p.vigMax = 0;   // the tube has its own round field of view (and no closing in down the sights)
        p.grain = 0;    // the tube has its own noise
        p.flash = static_cast<float>(std::min(1.0, flashVisual() * 130 / 255.0));   // lightning, through the tube
    }
    if (!p.nvg) p.flashOver = static_cast<float>(std::min(1.0, flashVisual() * 130 / 255.0));   // F07c
    // Being hurt (GameInjury.cpp): seen even with the lens optics OFF, and in the shoulder camera (a lens too).
    {
        const double bpm = injury::heartRate(player.health, strain);
        const injury::Look look = injury::look(player.health, hurtPulse, injury::beatEnvelope(heartPhase * 60.0 / bpm));
        p.desat = p.nvg ? 0.0f : look.desat;
        p.blur = look.blur;
        p.tunnel = look.tunnel;
        p.dim = look.dim;
        if (player.concussT > 0 && player.concussLen > 0) {   // concussed (#155): blurred, washed out, a white flash first
            const double c = player.concussT / bal::CONCUSS_TIME;   // strength left
            const double since = player.concussLen - player.concussT;
            p.blur = std::max(p.blur, static_cast<float>(std::min(1.0, c * 1.2)));
            p.desat = p.nvg ? 0.0f : std::max(p.desat, static_cast<float>(c * 0.6));
            p.tunnel = std::max(p.tunnel, static_cast<float>(c * 0.4));
            if (since < 0.25) {
                p.flashOver = std::max(p.flashOver, static_cast<float>((1.0 - since / 0.25) * std::min(1.0, c * 1.5) * 0.8));
            }
        }
        if (suppressionLevel > 0) {   // rounds cracking past: soft focus and a closing vignette, like being hurt
            const suppression::Look sl = suppression::look(suppressionLevel);
            p.blur = std::max(p.blur, sl.blur);
            p.tunnel = std::max(p.tunnel, sl.tunnel);
            p.desat = p.nvg ? 0.0f : std::max(p.desat, sl.desat);
        }
        const double aspect = static_cast<double>(WIDTH) / HEIGHT;
        for (const injury::Drop& d : lensDrops.drops()) {
            if (p.drops >= lens::Params::kMaxDrops) {
                break;
            }
            float* a = &p.dropA[p.drops * 4];
            float* b = &p.dropB[p.drops * 4];
            a[0] = static_cast<float>(d.x * aspect);
            a[1] = -d.y;   // the shader's y runs up
            if (p.nvg) {
                // Inside the tube's round view, or the side of a hit would be lost in the black around it.
                lens::intoTube(d.x, -d.y, static_cast<float>(aspect), a[0], a[1]);
            }
            a[2] = d.r;
            a[3] = d.alpha();
            b[0] = d.trail;
            b[1] = static_cast<float>(d.kind);
            p.drops++;
        }
    }
    return p;
}

// F05e: the old screen vignette (GameOverlays.cpp applyVignette draws it on the canvas).
bool Game::screenVignette(double& r0, double& r1, double& maxAlpha) const {
    // Down the sights the dark edge closes in and gets stronger.
    const double aim = thirdPerson ? 0.0 : ads01;
    r0 = 0.62 - 0.24 * aim;
    r1 = 1.38 - 0.25 * aim;
    maxAlpha = (120 + 70 * aim) / 255.0;
    const lens::Params lp = lensParams();
    return !lp.on && !lp.nvg;
}

// The depth buffer restoreNearer clips a sprite against: pixDepth, or pixDepth with the ground in front for a
// soldier on another floor.
gunmodel::GrenadeInWorld Game::grenadeInWorld(double x, double y, double h, double depth, bool depthTest) const {
    gunmodel::GrenadeInWorld w;
    const Vec2 e = eye();
    const double dz = (h - eyeFrac()) * cfg::WALL_WORLD_HEIGHT;
    const double dist = std::sqrt((x - e.x) * (x - e.x) + (y - e.y) * (y - e.y) + dz * dz);
    // The same haze rule as a soldier (drawSoldier3D): the fog by distance, and mist between the eye and it.
    w.haze = 1.0 - (1.0 - envLook.fogAmount(dist)) * (1.0 - bal::MIST_FADE * mistCover(e.x, e.y, x, y));
    w.fog = envLook.fog;
    w.depth = depth;
    w.sceneDepth = depthTest && pixDepth.size() == static_cast<size_t>(cfg::WIDTH) * cfg::HEIGHT ? pixDepth.data() : nullptr;
    // Lit as the gun in hand is, from where it lies: sun (and a building's shadow), lamps in sight, the flashlight's
    // beam on it (#534).
    double flash = 0;
    if (flashlightOn()) {
        const double rel = normAng(std::atan2(y - player.y, x - player.x) - player.angle);
        flash = std::min(1.0, flashlightBoost(rel, std::hypot(x - player.x, y - player.y)));
    }
    w.light = heldLightM3(sceneLight(x, y, flash, false));
    w.hasLight = true;
    return w;
}

const float* Game::depthFor(bool otherFloor) const {
    if (!otherFloor) {
        return pixDepth.data();
    }
    if (!floorDepthFresh || floorDepth.size() != pixDepth.size()) {
        floorDepth.resize(pixDepth.size());
        for (size_t i = 0; i < pixDepth.size(); i++) {
            // Allow half a world unit of contact at the floor. The resolved depth
            // can sample a slightly nearer point than the software foot pixel.
            // Keep wall, railing and door depths exact.
            floorDepth[i] = std::min(pixDepth[i], groundDepth[i] + 0.5f);
        }
        floorDepthFresh = true;
    }
    return floorDepth.data();
}
