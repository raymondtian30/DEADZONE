#include <algorithm>
#include <cmath>

#include "core/PerfStats.h"
#include "game/Game.h"
#include "game/TiltScope.h"
#include "gfx/Canvas.h"
#include "gfx/GunModels.h"
#include "gfx/MeleePose.h"
#include "gfx/Model3D.h"
#include "gfx/Raster3D.h"

using namespace cfg;

namespace {

// Java's (int) cast: viewmodel geometry snaps to whole pixels.
inline double ii(double v) { return static_cast<double>(static_cast<int>(v)); }

// Forearm: tapered sleeve from a hand out toward the screen edge, with a
// lighter cuff next to the hand.
RGBA gSleeve(40, 46, 38);  // set from the profile's uniform before the viewmodel is drawn

void sleeve(Canvas& g, double x, double y, double vx, double vy, double len, double w0, double w1) {
    double l = std::max(1e-6, std::hypot(vx, vy));
    vx /= l;
    vy /= l;
    double ox = -vy;
    double oy = vx;
    {
        const double xs[4] = {ii(x + ox * w0), ii(x - ox * w0), ii(x + vx * len - ox * w1), ii(x + vx * len + ox * w1)};
        const double ys[4] = {ii(y + oy * w0), ii(y - oy * w0), ii(y + vy * len - oy * w1), ii(y + vy * len + oy * w1)};
        g.setColor(gSleeve);
        g.fillPolygon(xs, ys, 4);
        // Shaded side and a seam / fold line give the fabric some form.
        const double xs2[4] = {ii(x), ii(x - ox * w0), ii(x + vx * len - ox * w1), ii(x + vx * len)};
        const double ys2[4] = {ii(y), ii(y - oy * w0), ii(y + vy * len - oy * w1), ii(y + vy * len)};
        g.setColor(RGBA(24, 28, 24, 150));
        g.fillPolygon(xs2, ys2, 4);
        g.setColor(RGBA(70, 80, 64, 120));
        g.setStroke(2);
        g.drawLine(x + ox * w0 * 0.45 + vx * 50, y + oy * w0 * 0.45 + vy * 50,
                   x + ox * w1 * 0.45 + vx * (len - 10), y + oy * w1 * 0.45 + vy * (len - 10));
        g.setStroke(1);
    }
    {
        // Glove cuff.
        const double xs[4] = {ii(x + ox * w0), ii(x - ox * w0),
                              ii(x + vx * 36 - ox * (w0 + 3)), ii(x + vx * 36 + ox * (w0 + 3))};
        const double ys[4] = {ii(y + oy * w0), ii(y - oy * w0),
                              ii(y + vy * 36 - oy * (w0 + 3)), ii(y + vy * 36 + oy * (w0 + 3))};
        g.setColor(RGBA(26, 27, 30));
        g.fillPolygon(xs, ys, 4);
        g.setColor(RGBA(60, 62, 68));
        g.setStroke(2);
        g.drawLine(x + ox * (w0 + 2) + vx * 34, y + oy * (w0 + 2) + vy * 34,
                   x - ox * (w0 + 2) + vx * 34, y - oy * (w0 + 2) + vy * 34);
        g.setStroke(1);
    }
}

// Gloved finger: round-capped segment with a knuckle highlight.
void finger(Canvas& g, Vec2 a, Vec2 b, double w, RGBA glove) {
    g.setColor(glove);
    g.setStroke(w, Cap::Round);
    g.drawLine(a.x, a.y, b.x, b.y);
    g.setColor(RGBA(std::min(255, glove.r + 26), std::min(255, glove.g + 26), std::min(255, glove.b + 30), 160));
    g.setStroke(w * 0.35, Cap::Round);
    g.drawLine(a.x + (b.x - a.x) * 0.15, a.y + (b.y - a.y) * 0.15 - w * 0.22, a.x + (b.x - a.x) * 0.85,
               b.y - w * 0.22 + (a.y - b.y) * 0.15 * 0);
    g.setStroke(1);
}

} // namespace

// ============================================================
// TRACERS / IMPACTS
// ============================================================


// One streak: from `len` behind the point (x, y, height h) along `angle`, up to that point. When the tail is the
// muzzle and the gun is in view (first person), the tail is drawn at the held gun's barrel tip on screen: the gun
// has its own camera, and a world point beside the eye does not project. False when nothing was drawn.
bool Game::drawStreak(Canvas& g, double x, double y, double h, double angle, double len, double tailH, bool fromGun,
                      double alpha, Vec2& barrel, bool& barrelKnown) const {
    if (len < 4 || alpha <= 0.01) {
        return false;
    }
    int headX, tailX = 0;
    double headDepth, tailDepth = 0;
    if (!worldToScreen(x, y, headX, headDepth) || occluded(headX, headDepth)) {
        return false;
    }
    int headY = projectHeight(std::max(1.0, headDepth), h).y;
    if (!tiltXY(headX, headY)) {
        return false;
    }
    int tailY = 0;
    const bool gunInView = !thirdPerson && !player.holstered && !meleeEquipped;
    bool tailOk = false;
    if (!(fromGun && gunInView)) {
        tailOk = worldToScreen(x - std::cos(angle) * len, y - std::sin(angle) * len, tailX, tailDepth);
        if (tailOk) {
            tailY = projectHeight(std::max(1.0, tailDepth), tailH).y;
            tailOk = tiltXY(tailX, tailY);
        }
    }
    if (!tailOk) {
        if (!gunInView) {
            return false;
        }
        if (!barrelKnown) {
            const ViewmodelSetup vs = viewmodelSetup();
            const m3::V3 tip = m3::project(vs.xf.apply(vs.gun->muzzle), vs.cam);
            barrel = sceneFromScreen(tip.x, tip.y);
            barrelKnown = true;
        }
        tailX = ii(barrel.x);
        tailY = ii(barrel.y);
    }
    const double fade = std::max(0.35, std::min(1.0, 900.0 / (headDepth + 300))) * alpha;
    g.setStroke(4, Cap::Round);
    g.setColor(RGBA(255, 170, 30, static_cast<int>(90 * fade)));
    g.drawLine(tailX, tailY, headX, headY);
    g.setStroke(2, Cap::Round);
    g.setColor(RGBA(255, 240, 180, static_cast<int>(220 * fade)));
    g.drawLine(tailX, tailY, headX, headY);
    g.setStroke(1);
    return true;
}

void Game::drawTracers(Canvas& g) const {
    const Vec2 e = eye();

    // Impacts at their true 3D height with a shockwave ring.
    for (const Impact& impact : impacts) {
        double impactDist = std::hypot(impact.x - e.x, impact.y - e.y);
        int sx;
        double depth;
        if (!worldToScreen(impact.x, impact.y, sx, depth) || occluded(sx, depth)) {
            continue;
        }
        int radius = std::max(2, static_cast<int>(16 - impact.age * 90));
        double sizeScale = std::max(0.3, std::min(2.0, 500.0 / (impactDist + 200)));
        radius = std::max(2, static_cast<int>(radius * sizeScale));

        int centerY = projectHeight(std::max(1.0, depth), impact.height01).y;   // (spread is in the real height now)
        if (pixelHidden(sx, centerY, depth)) {
            continue;   // the far face of a wall it went through, or under the sill of a broken window
        }

        TiltScope tilt(g, *this, sx, centerY);
        if (!tilt.ok) {
            continue;
        }
        double f = std::max(0.0, std::min(1.0, 1.0 - impact.age / 0.25));
        int glowA = static_cast<int>(220 * f) + 35;

        g.setColor(RGBA(255, 170, 30, std::min(255, glowA)));
        g.fillOval(sx - radius, centerY - radius, radius * 2, radius * 2);
        g.setColor(RGBA(255, 240, 180, std::min(255, glowA + 20)));
        g.fillOval(sx - radius / 2, centerY - radius / 2, radius, radius);

        // Expanding shockwave ring.
        g.setColor(RGBA(255, 220, 140, static_cast<int>(140 * f)));
        g.setStroke(2);
        int ring = radius + static_cast<int>((1 - f) * 26 * sizeScale);
        g.drawOval(sx - ring, centerY - ring, ring * 2, ring * 2);
        g.setStroke(1);
    }

    // The one trail a shot leaves: a glowing streak behind the round, in the world, from the muzzle on. A round in
    // flight carries its own; a round that has just struck leaves the last of it for a moment (spentStreaks).
    Vec2 barrel{0, 0};
    bool barrelKnown = false;
    for (const Bullet& bullet : bullets) {
        bool fromGun = false;
        const double len = streakLength(bullet, bullet.x, bullet.y, fromGun);
        // Compute tail height accurately: account for gravity and convergence climb over the streak length.
        double tailH;
        if (fromGun) {
            tailH = bullet.oh;
        } else {
            const double t = len / std::max(1.0, bullet.speed);
            // Average vertical velocity over the interval (gravity reduces vVel forward in time, so it was higher before)
            const double avg_vVel = bullet.vVel + 0.5 * cfg::BULLET_DROP * t;
            tailH = bullet.height01 - avg_vVel * t;
            // Account for convergence climb (vConv) if it was active at the tail position
            const double flown = std::hypot(bullet.x - bullet.ox, bullet.y - bullet.oy);
            const double tailFlown = flown - len;
            if (tailFlown < bullet.convDist) {
                const double vConv_t = std::min(t, (bullet.convDist - tailFlown) / std::max(1.0, bullet.speed));
                tailH -= bullet.vConv * vConv_t;
            }
        }
        drawStreak(g, bullet.x, bullet.y, bullet.height01, bullet.angle, len, tailH, fromGun, bullet.trail, barrel,
                   barrelKnown);
    }
    for (const SpentStreak& s : spentStreaks) {
        const double f = std::max(0.0, std::min(1.0, 1.0 - s.age / std::max(0.01, s.life)));
        drawStreak(g, s.x, s.y, s.h, s.angle, s.len, s.tailH, s.fromGun, s.alpha * f, barrel, barrelKnown);
    }

    // Enemy rounds: only tracers are seen in flight (#167), a thin short orange-red streak with a soft glow, thinner
    // and fainter the further away, and no ball at its head.
    for (const Bullet& bullet : enemyBullets) {
        if (!bullet.tracer) {
            continue;
        }
        // At most TRACER_MAX_LEN of streak behind the head.
        const double flown = std::hypot(bullet.x - bullet.px, bullet.y - bullet.py);
        const double keep = flown > bal::TRACER_MAX_LEN ? bal::TRACER_MAX_LEN / flown : 1.0;
        const double tx = bullet.x - (bullet.x - bullet.px) * keep, ty = bullet.y - (bullet.y - bullet.py) * keep;
        int headX, tailX;
        double headDepth, tailDepth;
        bool headOk = worldToScreen(bullet.x, bullet.y, headX, headDepth);
        bool tailOk = worldToScreen(tx, ty, tailX, tailDepth);
        // Depth test uses the tail sample, as the Java build did.
        if (!headOk || !tailOk || occluded(headX, tailDepth)) {
            continue;
        }
        int headY = projectHeight(std::max(1.0, headDepth), bullet.height01).y;
        int tailY = projectHeight(std::max(1.0, tailDepth), bullet.height01).y;
        if (!tiltXY(headX, headY) || !tiltXY(tailX, tailY)) {
            continue;
        }
        const TracerLook look = tracerLook(headDepth);
        g.setStroke(look.glow, Cap::Round);
        g.setColor(RGBA(255, 96, 36, look.glowAlpha));
        g.drawLine(tailX, tailY, headX, headY);
        g.setStroke(look.core, Cap::Round);
        g.setColor(RGBA(255, 178, 96, look.coreAlpha));
        g.drawLine(tailX, tailY, headX, headY);
        g.setStroke(1);
    }
}

// ============================================================
// GRENADE
// ============================================================

void drawGrenadeSprite(Canvas& g, double cx, double cy, double r, double roll, double blink, int kind, double lit,
                       const gunmodel::GrenadeInWorld* world) {
    if (gunmodel::grenadeModel(kind) != nullptr) {
        static thread_local m3::RasterOut out;
        if (gunmodel::rasterGrenade(kind, cx, cy, r, roll, lit, WIDTH, HEIGHT, world, out)) {
            g.drawPixelsRegion(out.rgba.data(), out.x0, out.y0, out.w, out.h, WIDTH, HEIGHT, false);
        }
        const double tx = cx + std::sin(roll) * r * 0.82, ty = cy - std::cos(roll) * r * 0.82;
        if (blink > 0 && world != nullptr && world->sceneDepth != nullptr && tx >= 0 && ty >= 0 && tx < WIDTH && ty < HEIGHT
            && world->sceneDepth[static_cast<size_t>(ty) * WIDTH + static_cast<size_t>(tx)] < world->depth - std::max(2.0, world->depth * 0.02)) {
            blink = 0;   // the fuse is behind scenery
        }
        if (blink > 0) {
            // The fuse light (or the flashbang's glint) pulsing on top: the top turns with the grenade as it rolls.
            const bool flash = kind == loadout::UTIL_FLASH;
            const double haze = world != nullptr ? std::clamp(world->haze, 0.0, 1.0) : 0.0;
            const auto hazed = [&](RGBA c, int a) {   // the fog takes the glint like the grenade under it
                const RGBA f = world != nullptr ? world->fog : c;
                return RGBA(static_cast<int>(c.r + (f.r - c.r) * haze), static_cast<int>(c.g + (f.g - c.g) * haze),
                            static_cast<int>(c.b + (f.b - c.b) * haze), static_cast<int>(a * (1.0 - haze)));
            };
            g.setColor(flash ? hazed(RGBA(255, 255, 220), static_cast<int>(170 * blink)) : hazed(RGBA(255, 70, 40), static_cast<int>(190 * blink)));
            g.fillOval(tx - r * 0.18, ty - r * 0.18, r * 0.36, r * 0.36);
            g.setColor(flash ? hazed(RGBA(255, 255, 220), static_cast<int>(60 * blink)) : hazed(RGBA(255, 90, 50), static_cast<int>(60 * blink)));
            g.fillOval(tx - r * 0.5, ty - r * 0.5, r, r);
        }
        return;
    }
    if (kind == loadout::UTIL_FLASH) {
        // Flashbang: grey aluminium canister with a black cap, vent holes, lever and pin.
        g.setColor(RGBA(24, 25, 28));
        g.fillRoundRect(cx - r * 0.66, cy - r * 1.02, r * 1.32, r * 2.04, r * 0.3, r * 0.3);
        g.setColor(RGBA(150, 154, 162));
        g.fillRoundRect(cx - r * 0.62, cy - r * 0.8, r * 1.24, r * 1.78, r * 0.2, r * 0.2);
        g.setColor(RGBA(196, 200, 208, 200));
        g.fillRect(cx - r * 0.46, cy - r * 0.76, r * 0.26, r * 1.66);
        g.setColor(RGBA(80, 84, 92, 170));
        g.fillRect(cx + r * 0.2, cy - r * 0.76, r * 0.38, r * 1.66);
        g.setColor(RGBA(30, 32, 36));
        g.fillRect(cx - r * 0.62, cy - r * 0.2, r * 1.24, r * 0.28);   // band
        if (r > 7) {
            g.setColor(RGBA(255, 214, 70));
            g.fillRect(cx - r * 0.62, cy + r * 0.34, r * 1.24, r * 0.1);
            g.setColor(RGBA(8, 9, 10));
            for (int k = 0; k < 3; k++) {
                g.fillOval(cx - r * 0.42 + k * r * 0.34, cy - r * 0.96, r * 0.18, r * 0.12);
            }
        }
        g.setColor(RGBA(150, 153, 142));
        g.setStroke(std::max(1.5, r * 0.18), Cap::Round);
        g.drawLine(cx + r * 0.34, cy - r * 1.02, cx + r * 0.7, cy - r * 0.7);
        g.drawLine(cx + r * 0.7, cy - r * 0.7, cx + r * 0.72, cy + r * 0.5);
        g.setStroke(std::max(1.0, r * 0.1));
        g.setColor(RGBA(214, 178, 70));
        g.drawOval(cx - r * 0.72, cy - r * 1.44, r * 0.46, r * 0.46);
        g.setStroke(1);
        if (blink > 0) {
            g.setColor(RGBA(255, 255, 220, static_cast<int>(200 * blink)));
            g.fillOval(cx - r * 0.9, cy - r * 1.4, r * 1.8, r * 1.2);
        }
        return;
    }
    if (kind == loadout::UTIL_DECOY) {
        // Decoy: squat olive puck with a speaker grille, antenna and a status light.
        g.setColor(RGBA(24, 26, 20));
        g.fillRoundRect(cx - r * 0.95, cy - r * 0.55, r * 1.9, r * 1.2, r * 0.3, r * 0.3);
        g.setColor(RGBA(74, 82, 56));
        g.fillRoundRect(cx - r * 0.9, cy - r * 0.6, r * 1.8, r * 1.1, r * 0.28, r * 0.28);
        g.setColor(RGBA(110, 120, 84, 190));
        g.fillOval(cx - r * 0.84, cy - r * 0.62, r * 1.68, r * 0.5);
        g.setColor(RGBA(18, 20, 16));
        for (int k = 0; k < 4; k++) {
            g.fillRect(cx - r * 0.55 + k * r * 0.3, cy - r * 0.1, std::max(1.0, r * 0.1), r * 0.5);
        }
        g.setColor(RGBA(40, 42, 36));
        g.setStroke(std::max(1.0, r * 0.08));
        g.drawLine(cx + r * 0.5, cy - r * 0.6, cx + r * 0.62, cy - r * 1.5);
        g.setStroke(1);
        g.setColor(blink > 0 ? RGBA(255, 70, 50) : RGBA(110, 30, 24));
        g.fillOval(cx - r * 0.18, cy - r * 0.52, r * 0.36, r * 0.3);
        if (blink > 0) {
            g.setColor(RGBA(255, 80, 50, 70));
            g.fillOval(cx - r * 0.6, cy - r * 0.9, r * 1.2, r * 0.9);
        }
        return;
    }
    if (kind == loadout::UTIL_BREACH) {
        // Breach charge: a flat tan block with two black straps and a red blasting cap.
        g.setColor(RGBA(40, 34, 24));
        g.fillRoundRect(cx - r * 1.05, cy - r * 0.7, r * 2.1, r * 1.4, r * 0.2, r * 0.2);
        g.setColor(RGBA(150, 126, 88));
        g.fillRoundRect(cx - r, cy - r * 0.65, r * 2.0, r * 1.3, r * 0.18, r * 0.18);
        g.setColor(RGBA(186, 162, 120, 180));
        g.fillRect(cx - r * 0.9, cy - r * 0.6, r * 1.8, r * 0.25);
        g.setColor(RGBA(26, 26, 24));
        g.fillRect(cx - r * 0.45, cy - r * 0.7, r * 0.22, r * 1.4);
        g.fillRect(cx + r * 0.2, cy - r * 0.7, r * 0.22, r * 1.4);
        g.setColor(blink > 0 ? RGBA(255, 70, 50) : RGBA(170, 30, 28));
        g.fillOval(cx + r * 0.5, cy - r * 0.35, r * 0.4, r * 0.4);
        return;
    }
    if (r < 4.5) {
        g.setColor(RGBA(70, 80, 54));
        g.fillOval(cx - r, cy - r, r * 2, r * 2);
        g.setColor(RGBA(150, 154, 142));
        g.fillRect(cx - r * 0.3, cy - r * 1.25, r * 0.6, r * 0.4);
        return;
    }
    // Body: three tones fake a lit sphere.
    g.setColor(RGBA(44, 50, 34));
    g.fillOval(cx - r, cy - r, r * 2, r * 2);
    g.setColor(RGBA(66, 76, 50));
    g.fillOval(cx - r * 0.9, cy - r * 0.92, r * 1.7, r * 1.7);
    g.setColor(RGBA(96, 110, 72, 200));
    g.fillOval(cx - r * 0.72, cy - r * 0.78, r * 1.05, r * 1.0);
    g.setColor(RGBA(150, 166, 120, 150));
    g.fillOval(cx - r * 0.5, cy - r * 0.6, r * 0.42, r * 0.3);

    // Fragmentation grid wrapped round the sphere: meridians roll with
    // `roll`, parallels stay level.
    g.setColor(RGBA(18, 22, 14, 170));
    g.setStroke(std::max(1.0, r * 0.06));
    for (int k = -2; k <= 2; k++) {
        double lat = k * 0.5;
        double y = std::sin(lat) * r;
        double half = std::cos(lat) * r * 0.97;
        g.drawLine(cx - half, cy + y, cx + half, cy + y);
    }
    for (int k = 0; k < 6; k++) {
        double lon = roll + k * kPi / 6;
        double c = std::cos(lon);
        double x = std::sin(lon) * r;
        if (c <= 0.05) {
            continue;
        }
        double half = r * 0.97;
        // Meridian drawn as a thin vertical strip squeezed by foreshortening.
        g.setColor(RGBA(18, 22, 14, static_cast<int>(60 + 110 * c)));
        g.drawLine(cx + x, cy - half * std::sqrt(std::max(0.0, 1 - (x / r) * (x / r))),
                   cx + x, cy + half * std::sqrt(std::max(0.0, 1 - (x / r) * (x / r))));
    }
    g.setStroke(1);

    // Fuze assembly, spoon lever and pin ring.
    g.setColor(RGBA(64, 66, 60));
    g.fillRoundRect(cx - r * 0.3, cy - r * 1.2, r * 0.6, r * 0.38, r * 0.1, r * 0.1);
    g.setColor(RGBA(34, 36, 32));
    g.fillRoundRect(cx - r * 0.38, cy - r * 1.42, r * 0.76, r * 0.3, r * 0.1, r * 0.1);
    g.setColor(RGBA(150, 153, 142));
    g.setStroke(std::max(1.5, r * 0.2), Cap::Round);
    g.drawLine(cx + r * 0.3, cy - r * 1.28, cx + r * 0.72, cy - r * 0.62);
    g.drawLine(cx + r * 0.72, cy - r * 0.62, cx + r * 0.78, cy + r * 0.16);
    g.setColor(RGBA(210, 214, 200, 150));
    g.setStroke(std::max(1.0, r * 0.06));
    g.drawLine(cx + r * 0.66, cy - r * 0.7, cx + r * 0.72, cy + r * 0.05);
    g.setColor(RGBA(214, 178, 70));
    g.setStroke(std::max(1.0, r * 0.1));
    g.drawOval(cx - r * 0.78, cy - r * 1.52, r * 0.46, r * 0.46);
    g.setStroke(1);
    if (blink > 0) {
        g.setColor(RGBA(255, 70, 40, static_cast<int>(190 * blink)));
        g.fillOval(cx - r * 0.1, cy - r * 1.32, r * 0.2, r * 0.2);
        g.setColor(RGBA(255, 90, 50, static_cast<int>(60 * blink)));
        g.fillOval(cx - r * 0.5, cy - r * 1.72, r, r);
    }
}

// The throw: the gun dips and a gloved hand carries the grenade up and
// away from the lower right toward the crosshair.
void Game::drawThrowHand(Canvas& g) const {
    const bool flying = throwT > 0;
    if (!flying && !(utilEquipped && equipAnim > 0.04)) {
        return;
    }
    gSleeve = cosmetics::uniform(profile_.uniform).uniformDark;
    double x, y, r, roll, fade = 1.0;
    int kind;
    if (flying) {
        // The throw: the hand carries it up and away toward the crosshair.
        const double t = 1.0 - throwT / 0.5;
        double e = t * t * (3 - 2 * t);
        x = (WIDTH - 250) + (WIDTH / 2.0 + 110 - (WIDTH - 250)) * e;
        y = (HEIGHT - 60) + (HEIGHT / 2.0 + 90 - (HEIGHT - 60)) * e;
        r = 46 - 22 * e;
        fade = t > 0.8 ? (1 - t) / 0.2 : 1.0;
        roll = t * 6;
        kind = throwKind;
    } else {
        // In the hand, ready: raised a little more while aiming (G held).
        double aim = gDown ? std::max(0.0, std::min(1.0, (gDownT - 0.08) / 0.18)) : 0.0;
        x = (WIDTH - 250) - 70 * aim;
        y = (HEIGHT + 50) - 150 * equipAnim - 40 * aim + std::sin(timeNow * 2.2) * 3;
        r = 46;
        roll = timeNow * 0.4;
        kind = player.utilSel;
    }
    sleeve(g, x + r * 0.7, y + r * 0.8, 0.55, 0.84, 340, r * 0.55, r * 0.95);
    drawGrenadeSprite(g, x, y, r, roll, 0, kind, heldItemLit());   // lit like the gun in hand, not full-bright
    // Glove: palm under, fingers over the front, thumb on the lever.
    RGBA glove(30, 31, 34, static_cast<int>(255 * fade));
    g.setColor(glove);
    g.fillRoundRect(x - r * 0.2, y + r * 0.1, r * 1.3, r * 0.9, r * 0.35, r * 0.35);
    for (int k = 0; k < 4; k++) {
        finger(g, {x - r * 0.1 + k * r * 0.26, y + r * 0.7}, {x - r * 0.35 + k * r * 0.26, y - r * 0.15}, r * 0.26, glove);
    }
    finger(g, {x + r * 0.9, y + r * 0.6}, {x + r * 0.75, y - r * 0.35}, r * 0.3, glove);
}

// The throw path while G is held with a utility in hand: the arc (from the same simulation the thrown one runs), a
// dot where it bounces and a ring where it ends up.
void Game::drawTrajectory(Canvas& g) const {
    if (traj.size() < 2) {
        return;
    }
    const int kind = player.utilSel;
    const RGBA col = kind == loadout::UTIL_FRAG ? RGBA(255, 96, 70) : kind == loadout::UTIL_FLASH ? RGBA(255, 236, 140)
                     : kind == loadout::UTIL_SMOKE ? RGBA(200, 204, 210) : RGBA(120, 230, 140);
    bool havePrev = false;
    double px = 0, py = 0;
    for (size_t i = 0; i < traj.size(); i++) {
        int sx;
        double depth;
        if (!worldToScreen(traj[i].x, traj[i].y, sx, depth) || depth < 30 || occluded(sx, depth)) {
            havePrev = false;
            continue;
        }
        double sy = projectHeight(std::max(1.0, depth), traj[i].h).y;
        double fx = sx;
        if (!tiltXY(fx, sy)) {
            havePrev = false;
            continue;
        }
        double fadeIn = 1.0 - static_cast<double>(i) / traj.size() * 0.45;
        if (havePrev) {
            g.setColor(col.withAlpha(static_cast<int>(200 * fadeIn)));
            g.setStroke(2.5);
            g.drawLine(px, py, fx, sy);
            g.setStroke(1);
        }
        px = fx;
        py = sy;
        havePrev = true;
    }
    // World point to screen (false when behind the view or hidden by a wall).
    auto toScreen = [&](double wx, double wy, double h, double& ox, double& oy) {
        int sx;
        double depth;
        if (!worldToScreen(wx, wy, sx, depth) || depth < 30 || occluded(sx, depth)) {
            return false;
        }
        oy = projectHeight(std::max(1.0, depth), h).y;
        ox = sx;
        return tiltXY(ox, oy);
    };
    for (const TrajPt& b : trajBounces) {
        double bx, by;
        if (toScreen(b.x, b.y, b.h, bx, by)) {
            g.setColor(RGBA(20, 20, 22, 170));
            g.fillOval(bx - 5, by - 5, 10, 10);
            g.setColor(col.withAlpha(230));
            g.fillOval(bx - 3.5, by - 3.5, 7, 7);
        }
    }
    // Landing ring on the floor (or the prop top) it comes to rest on.
    const int n = 20;
    const double ringR = 26;
    double lx = 0, ly = 0;
    bool haveL = false;
    g.setStroke(2);
    for (int k = 0; k <= n; k++) {
        const double a = k * 2 * kPi / n;
        double rx, ry;
        if (!toScreen(trajLanding.x + std::cos(a) * ringR, trajLanding.y + std::sin(a) * ringR, trajLandingH, rx, ry)) {
            haveL = false;
            continue;
        }
        if (haveL) {
            g.setColor(col.withAlpha(220));
            g.drawLine(lx, ly, rx, ry);
        }
        lx = rx;
        ly = ry;
        haveL = true;
    }
    g.setStroke(1);
    double cx, cy;
    if (toScreen(trajLanding.x, trajLanding.y, trajLandingH, cx, cy)) {
        g.setColor(col.withAlpha(240));
        g.fillOval(cx - 2.5, cy - 2.5, 5, 5);
    }
}

// ============================================================
// PLAYER GUN
// ============================================================

// The melee swing: ready, windup back and up, a fast cut across and down, recover.
void Game::drawMelee(Canvas& g) const {
    if (heldOnGpu_) {
        return;   // C06a: the first-person pass draws the blade (heldItem)
    }
    double t = meleeProgress();
    if (t < 0) {
        if (!meleeEquipped) {
            return;
        }
        t = 0;   // out and ready between swings
    }
    using namespace m3;
    const cosmetics::UniformDef& u = cosmetics::uniform(profile_.uniform);
    const RGBA sleeve(std::min(255, u.uniformDark.r + 18), std::min(255, u.uniformDark.g + 18), std::min(255, u.uniformDark.b + 18));
    const Model model = gunmodel::buildMelee(player.melee, RGBA(52, 54, 60), sleeve);

    const Xform xf = gunmodel::meleePose(t);
    const Camera cam = viewmodelCamera();
    Light light;
    light = heldLightM3(heldLight());
    drawHeldModel(g, model, xf, cam, light);
}

// A gun with its attachments, turning slowly side-on, for the gunsmith. (cx, cy) is the middle of it
// and `length` how long it should look on screen.
Game::PreviewHandles Game::gunPreview(Canvas* g, double cx, double cy, double length, int weapon,
                                      const attach::Fit& fit, double time, bool still, double viewYaw,
                                      double viewPitch, double zoom) const {
    PreviewHandles handles;
    gunmodel::Params params;
    params.weapon = weapon;
    params.fit = fit;
    const gunmodel::Result gun = gunmodel::build(params);
    m3::Model model;   // the hands stay out of the shop window
    double zMin = 1e9, zMax = -1e9;
    for (const m3::Poly3& q : gun.model.polys) {
        if (q.layer != 0) {
            continue;
        }
        model.polys.push_back(q);
        for (int i = 0; i < q.n; i++) {
            zMin = std::min(zMin, q.p[i].z);
            zMax = std::max(zMax, q.p[i].z);
        }
    }
    if (model.polys.empty()) {
        return handles;
    }
    const double dist = 1.4;
    m3::Camera cam;
    cam.f = length * zoom * dist / std::max(0.2, zMax - zMin);
    cam.cx = cx;
    cam.cy = cy;
    m3::Xform xf;
    const bool turned = std::fabs(viewYaw) > 1e-3 || std::fabs(viewPitch) > 1e-3;
    xf.r = turned ? m3::Mat3::rotY(1.35 + viewYaw) * m3::Mat3::rotX(viewPitch)
                  : m3::Mat3::rotY(still ? 1.35 : 1.35 + 0.22 * std::sin(time * 0.7)) * m3::Mat3::rotX(still ? 0.0 : 0.12);
    const m3::V3 mid = xf.r.mul({0.0, 0.0, (zMin + zMax) / 2});
    xf.t = {-mid.x, 0.015 - mid.y, dist - mid.z};
    if (g != nullptr) {
        m3::Light light;
        drawHeldModel(*g, model, xf, cam, light);
    }
    // Handles for the parts that slide on the rails.
    auto screen = [&](const m3::V3& p) {
        const m3::V3 s = m3::project(xf.apply(p), cam);
        return Vec2{s.x, s.y};
    };
    auto isSet = [&](const m3::V3& p) { return p.x != 0 || p.y != 0 || p.z != 0; };
    auto along = [](const m3::V3& p, double cm) { return m3::V3{p.x, p.y, p.z + cm * 0.01}; };
    // A side-rail part on the far side of the gun: deeper from the camera than the bore at the same point.
    auto farSide = [&](const m3::V3& p) { return xf.apply(p).z > xf.apply(m3::V3{0.0, p.y, p.z}).z + 1e-4; };
    if (isSet(gun.opticMid)) {
        handles.hasOptic = true;
        handles.optic = screen(gun.opticMid);
        handles.opticA = screen(along(gun.opticMid, -7.0));
        handles.opticB = screen(along(gun.opticMid, 7.0));
    }
    if (isSet(gun.gripMid)) {
        handles.hasGrip = true;
        handles.grip = screen(gun.gripMid);
        handles.gripA = screen(along(gun.gripMid, -2.6));
        handles.gripB = screen(along(gun.gripMid, 2.6));
    }
    if (isSet(gun.laserLens)) {
        handles.hasLaser = true;
        handles.laser = screen(gun.laserLens);
        handles.laserA = screen(along(gun.laserLens, -6.5));   // the lens is the front of the module
        handles.laserB = handles.laser;
        handles.laserFar = farSide(gun.laserLens);
    }
    if (isSet(gun.lightLens)) {
        handles.hasLight = true;
        handles.light = screen(gun.lightLens);
        handles.lightA = screen(along(gun.lightLens, -9.6));
        handles.lightB = handles.light;
        handles.lightFar = farSide(gun.lightLens);
    }
    if (isSet(gun.magnifierMid)) {
        handles.hasMag = true;
        handles.mag = screen(gun.magnifierMid);
        handles.magA = screen(along(gun.magnifierMid, -attach::kMagnifierLength / 2));
        handles.magB = screen(along(gun.magnifierMid, attach::kMagnifierLength / 2));
    }
    for (int i = 0; i < 4; i++) {
        if (isSet(gun.railSpot[i])) {
            handles.hasSpots = true;
            handles.spot[i] = screen(gun.railSpot[i]);
        }
    }
    handles.spot[4] = screen(gun.muzzleSpot);
    handles.spot[5] = screen(gun.magSpot);
    const Vec2 a = screen({0, 0, 0.0}), b2 = screen({0, 0, 0.01});
    handles.pxPerCm = std::max(0.5, std::hypot(b2.x - a.x, b2.y - a.y));
    return handles;
}

namespace {
// The held gun, hands or blade through the software rasteriser: lit per pixel, with adaptive supersampling.
bool rasterHeld(const m3::Model& model, const m3::Xform& xf, const m3::Camera& cam, m3::Light light, m3::RasterClip clip,
                m3::RasterOut& out) {
    PERF_SCOPE("held model raster");
    light.perPixel = true;
    return m3::rasterize(model, xf, cam, light, WIDTH, HEIGHT, nullptr, 1.0, out, clip);
}
} // namespace

struct Game::ViewmodelPrep {
    unsigned long serial = ~0ul;   // the render() it was made for
    ViewmodelSetup setup;
    m3::RasterOut out;
    bool drawn = false;

    bool reusable(const ViewmodelSetup& next, bool needDepth) const {
        if (!drawn || setup.gun != next.gun || (needDepth && !out.keepDepth)) return false;
        const auto& cam = setup.cam;
        if (cam.f != next.cam.f || cam.nearZ != next.cam.nearZ ||
            cam.cx != next.cam.cx || cam.cy != next.cam.cy) return false;
        const auto& xf = setup.xf;
        if (!std::equal(xf.r.m, xf.r.m + 9, next.xf.r.m) || xf.t.z != next.xf.t.z) return false;
        // Even a surface at the near plane moves less than half a pixel. Compare to the
        // last rasterised pose so small movements accumulate until a redraw is due.
        if (std::hypot(xf.t.x - next.xf.t.x, xf.t.y - next.xf.t.y) * cam.f > 0.5 * cam.nearZ) return false;
        const auto& a = setup.light;
        const auto& b = next.light;
        return a.dir.x == b.dir.x && a.dir.y == b.dir.y && a.dir.z == b.dir.z &&
               a.ambient == b.ambient && a.brightness == b.brightness && a.flash == b.flash &&
               std::equal(a.key, a.key + 3, b.key) && std::equal(a.ambCol, a.ambCol + 3, b.ambCol);
    }
};

void Game::drawHeldModel(Canvas& g, const m3::Model& model, const m3::Xform& xf, const m3::Camera& cam,
                         m3::Light light) const {
    m3::RasterClip clip;
    int cx, cy, cw, ch;
    if (g.clipRect(cx, cy, cw, ch)) {   // the gunsmith stage: no need to shade what the scissor throws away
        clip.x0 = cx;
        clip.y0 = cy;
        clip.x1 = cx + cw;
        clip.y1 = cy + ch;
    }
    static thread_local m3::RasterOut out;
    if (rasterHeld(model, xf, cam, light, clip, out)) {
        g.drawPixelsRegion(out.rgba.data(), out.x0, out.y0, out.w, out.h, WIDTH, HEIGHT, false);
    }
}


// Whether the laser's beam is drawn this frame: a visible laser, switched on, from the hip (the infrared one only
// through night vision).
bool Game::laserBeamShown() const {
    const int laser = wdef().laser;
    return laser > 0 && laser < 4 && player.laserOn && ads01 < 0.5 && (laser != 3 || (nvgOn && profile_.nvg > 0));
}


// Builds and rasterises the gun in hand for this frame's drawViewmodel ahead of time, so the work overlaps the GPU
// drawing the world. Only when the HUD is going to draw the gun (the same test as drawHUD).
void Game::prepareViewmodel() {
    if (!hudThisFrame || thirdPerson || (player.holstered && player.meleeT <= 0) || player.meleeT > 0 || meleeEquipped) {
        return;
    }
    PERF_SCOPE("prepare viewmodel");
    if (!vmPrep) {
        vmPrep = std::make_shared<ViewmodelPrep>();
    }
    const ViewmodelSetup next = viewmodelSetup();
    const bool needDepth = laserBeamShown();
    vmPrep->serial = renderSerial;
    if (vmPrep->reusable(next, needDepth)) return;
    vmPrep->setup = next;
    vmPrep->out.keepDepth = needDepth;   // the beam is hidden where the gun is in front of it
    vmPrep->drawn = rasterHeld(vmPrep->setup.gun->model, vmPrep->setup.xf, vmPrep->setup.cam, vmPrep->setup.light,
                               m3::RasterClip(), vmPrep->out);
}

// The gun in perspective, pointing down the view, with the player's gloved
// hands and sleeves. Built each frame (a few hundred polygons).
void Game::drawViewmodel(Canvas& g) const {
    // Usually built and rasterised already this frame, while the GPU drew the world (prepareViewmodel).
    int clipX, clipY, clipW, clipH;
    const bool usePrep = vmPrep && vmPrep->serial == renderSerial && !g.clipRect(clipX, clipY, clipW, clipH);
    ViewmodelSetup fresh;
    if (!usePrep) {
        fresh = viewmodelSetup();
    }
    const ViewmodelSetup& vs = usePrep ? vmPrep->setup : fresh;
    const gunmodel::Result& gun = *vs.gun;
    const m3::Xform& xf = vs.xf;
    const m3::Camera& cam = vs.cam;
    const m3::Light& light = vs.light;
    // Muzzle flash at the muzzle, in 3D (muzzleFlashTris). Aiming down the sights the muzzle is beyond the gun, so
    // the flash is painted first and the gun's own body stays in front of it; from the hip it goes on top.
    auto drawFlash = [&]() {
        static thread_local std::vector<muzzleflash::Vert> tris;
        muzzleFlashTris(gun, xf, tris);
        if (tris.empty()) {
            return;
        }
        g.beginTriangles();
        for (size_t t = 0; t + 2 < tris.size(); t += 3) {
            if (tris[t].p.z <= cam.nearZ || tris[t + 1].p.z <= cam.nearZ || tris[t + 2].p.z <= cam.nearZ) {
                continue;
            }
            for (size_t k = t; k < t + 3; k++) {
                const m3::V3 p = m3::project(tris[k].p, cam);
                g.vertex(p.x, p.y, tris[k].c);
            }
        }
        g.endTriangles();
    };
    const bool flashBehind = ads01 > 0.25;
    if (flashBehind && !heldOnGpu_) {   // (on the GPU path the aimed flash is a disc behind the gun: heldItem)
        drawFlash();
    }
    g.setStroke(1);
    const int laser = wdef().laser;
    const bool beamOn = laserBeamShown();
    const m3::RasterOut* gunPixels = nullptr;   // the gun as drawn, with its depth when the beam needs it
    if (!heldOnGpu_) {
        if (usePrep) {
            if (vmPrep->drawn) {
                const m3::RasterOut& out = vmPrep->out;
                g.drawPixelsRegion(out.rgba.data(), out.x0, out.y0, out.w, out.h, WIDTH, HEIGHT, false);
                gunPixels = &out;
            }
        } else if (beamOn) {
            static thread_local m3::RasterOut own;
            own.keepDepth = true;
            m3::RasterClip clip;
            if (g.clipRect(clipX, clipY, clipW, clipH)) {
                clip.x0 = clipX;
                clip.y0 = clipY;
                clip.x1 = clipX + clipW;
                clip.y1 = clipY + clipH;
            }
            if (rasterHeld(gun.model, xf, cam, light, clip, own)) {
                g.drawPixelsRegion(own.rgba.data(), own.x0, own.y0, own.w, own.h, WIDTH, HEIGHT, false);
                gunPixels = &own;
            }
        } else {
            drawHeldModel(g, gun.model, xf, cam, light);
        }
    }
    if (!flashBehind) {
        drawFlash();
    }

    // A laser sight: a faint beam from the muzzle and a dot where the rounds will land. It is only
    // a hip-fire aid, and the infrared one shows only through night vision.
    if (beamOn) {
        // Gone while the gun is lowered to reload, swap, throw or sprint: the beam goes with the module.
        const double k = std::max(0.0, 1.0 - ads01 * 2.0)
                       * std::max(0.0, 1.0 - 3.0 * (reloadDip() + throwDip()))
                       * std::max(0.0, 1.0 - sprint01);
        const m3::V3 lensView = xf.apply(gun.laserLens);
        const m3::V3 lens = m3::project(lensView, cam);   // the beam starts at the module, on the side of the gun
        const RGBA col = laser == 1 ? RGBA(255, 60, 50) : laser == 2 ? RGBA(70, 255, 110) : RGBA(200, 255, 200);
        const double cx = WIDTH / 2.0, cy = HEIGHT / 2.0;
        // The dot exists only where the beam lands: on a wall, a door or a soldier within range. Pointed at the sky
        // or down a long street, there is no dot (and no beam to speak of). (While sprinting the gun is lowered and
        // the beam fades out with it, above, so it never points at the centre from a lowered gun.)
        const Vec2 eyePos = eye();
        const RayHit surf = raycast(eyePos.x, eyePos.y, player.angle, 3200, 0.5);
        double landDist = (surf.idx >= 0 || surf.door >= 0) ? surf.dist : -1;
        for (const Enemy& en : enemies) {
            if (en.dead) {
                continue;
            }
            const double ed = std::hypot(en.x - eyePos.x, en.y - eyePos.y);
            if (ed < 3200 && (landDist < 0 || ed < landDist)
                && std::fabs(normAng(std::atan2(en.y - eyePos.y, en.x - eyePos.x) - player.angle)) < (en.radius + 4) / std::max(1.0, ed)) {
                landDist = ed;
            }
        }
        if (landDist > 0) {
            g.setStroke(laser == 2 ? 1.0 : 0.8);
            g.setColor(col.withAlpha(static_cast<int>(laser == 2 ? 120 * k : 85 * k)));
            // Only the stretches of the beam that are not behind the gun: a module on the far side or under the
            // barrel shines past the gun, not through it.
            if (heldOnGpu_ && k > 0 && lensView.z > 1e-6) {
                // The GPU already shaded the model. Only pixels sampled along the beam need depth.
                m3::RasterClip clip;
                const double lx = std::clamp(lens.x, 0.0, static_cast<double>(WIDTH));
                const double ly = std::clamp(lens.y, 0.0, static_cast<double>(HEIGHT));
                clip.x0 = static_cast<int>(std::floor(std::min(lx, cx)));
                clip.y0 = static_cast<int>(std::floor(std::min(ly, cy)));
                clip.x1 = static_cast<int>(std::floor(std::max(lx, cx))) + 1;
                clip.y1 = static_cast<int>(std::floor(std::max(ly, cy))) + 1;
                clip.depthOnly = true;
                clip.alwaysSupersample = true;
                static thread_local m3::RasterOut depth;
                if (rasterHeld(gun.model, xf, cam, light, clip, depth)) gunPixels = &depth;
            }
            if (gunPixels && lensView.z > 1e-6) {
                for (const auto& run : m3::visibleRuns(*gunPixels, lens.x, lens.y, 1.0 / lensView.z, cx, cy, 0.0)) {
                    if ((run.second - run.first) * std::hypot(cx - lens.x, cy - lens.y) >= 1.5) {
                        g.drawLine(lens.x + (cx - lens.x) * run.first, lens.y + (cy - lens.y) * run.first,
                                   lens.x + (cx - lens.x) * run.second, lens.y + (cy - lens.y) * run.second);
                    }
                }
            } else {
                g.drawLine(lens.x, lens.y, cx, cy);
            }
            g.setStroke(1);
            // A small spot on the surface: smaller the farther away it is.
            const double r = std::max(1.3, std::min(5.0, projScale() / landDist * 0.011));
            g.setColor(col.withAlpha(static_cast<int>(245 * k)));
            g.fillOval(cx - r, cy - r, r * 2, r * 2);
        }
    }
    drawShell(g, cam, light);
}

// The spent cases in the air (#152): each a short brass (or red-hulled shell) capsule seen through the viewmodel's
// lens, so it shrinks as it flies off, turning as it spins, and lit by the light the gun is lit by.
void Game::drawShell(Canvas& g, const m3::Camera& cam, const m3::Light& light) const {
    auto shade = [&](RGBA c, int i) {
        const double k = std::clamp(light.ambient * light.ambCol[i] + (1 - light.ambient) * light.key[i] * 1.1, 0.25, 1.15) * light.brightness;
        return static_cast<int>(std::min(255.0, (i == 0 ? c.r : i == 1 ? c.g : c.b) * k));
    };
    auto lit = [&](RGBA c, int a) { return RGBA(shade(c, 0), shade(c, 1), shade(c, 2), a); };
    for (const brass::Case& c : brass_.cases) {
        if (!c.live() || c.z <= cam.nearZ) {
            continue;
        }
        const m3::V3 mid = m3::project({c.x, c.y, c.z}, cam);
        const double pxPerM = cam.f / c.z;
        const double len = std::max(2.0, brass::length(c.kind) * pxPerM);
        const double wide = std::max(1.2, brass::diameter(c.kind) * pxPerM);
        // Tumbling end over end: the case looks shorter when it points at the eye.
        const double along = len * (0.35 + 0.65 * std::fabs(std::cos(c.angle * 0.7)));
        const double ax = std::cos(c.angle) * along * 0.5, ay = std::sin(c.angle) * along * 0.5;
        const int a = static_cast<int>(255 * std::min(1.0, (bal::BRASS_LIFE - c.age) / 0.15));
        const bool shell = c.kind == brass::Kind::Shell;
        g.setStroke(wide, Cap::Round);
        g.setColor(lit(shell ? RGBA(170, 32, 28) : RGBA(196, 148, 58), a));
        g.drawLine(mid.x - ax, mid.y - ay, mid.x + ax, mid.y + ay);
        // The brass head of a shotgun shell; on a case, a bright streak along it.
        g.setStroke(std::max(0.8, wide * 0.4), Cap::Round);
        if (shell) {
            g.setColor(lit(RGBA(214, 172, 80), a));
            g.drawLine(mid.x + ax * 0.55, mid.y + ay * 0.55, mid.x + ax, mid.y + ay);
        } else {
            g.setColor(lit(RGBA(255, 226, 150), a));
            g.drawLine(mid.x - ax * 0.7, mid.y - ay * 0.7 - wide * 0.2, mid.x + ax * 0.7, mid.y + ay * 0.7 - wide * 0.2);
        }
    }
    g.setStroke(1);
}
