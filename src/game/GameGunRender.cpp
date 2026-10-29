#include <algorithm>
#include <cmath>

#include "game/Game.h"
#include "gfx/Canvas.h"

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

// Axis-aligned frame of the gun: s along the bore, n across (positive n is
// the bottom of the gun on screen).
struct GunFrame {
    double px, py, dx, dy, nx, ny;
    Vec2 at(double s, double n) const { return {ii(px + dx * s + nx * n), ii(py + dy * s + ny * n)}; }
};

// Shaded block: base colour, lit top edge, dark underside.
void block(Canvas& g, const GunFrame& f, double s0, double n0, double s1, double n1, RGBA base,
           double lit = 0.22) {
    Vec2 a = f.at(s0, n0), b = f.at(s1, n0), c = f.at(s1, n1), d = f.at(s0, n1);
    const double xs[4] = {a.x, b.x, c.x, d.x};
    const double ys[4] = {a.y, b.y, c.y, d.y};
    g.setColor(base);
    g.fillPolygon(xs, ys, 4);
    const double th = (n1 - n0) * lit;
    Vec2 a2 = f.at(s0, n0 + th), b2 = f.at(s1, n0 + th);
    const double lx[4] = {a.x, b.x, b2.x, a2.x};
    const double ly[4] = {a.y, b.y, b2.y, a2.y};
    g.setColor(RGBA(std::min(255, base.r + 34), std::min(255, base.g + 34), std::min(255, base.b + 38), 190));
    g.fillPolygon(lx, ly, 4);
    Vec2 a3 = f.at(s0, n1 - th * 0.8), b3 = f.at(s1, n1 - th * 0.8);
    const double dx2[4] = {a3.x, b3.x, c.x, d.x};
    const double dy2[4] = {a3.y, b3.y, c.y, d.y};
    g.setColor(RGBA(0, 0, 0, 90));
    g.fillPolygon(dx2, dy2, 4);
}

void tick(Canvas& g, const GunFrame& f, double s, double n0, double n1, double w, RGBA c) {
    Vec2 a = f.at(s, n0), b = f.at(s, n1);
    g.setColor(c);
    g.setStroke(w);
    g.drawLine(a.x, a.y, b.x, b.y);
    g.setStroke(1);
}

void along(Canvas& g, const GunFrame& f, double s0, double s1, double n, double w, RGBA c) {
    Vec2 a = f.at(s0, n), b = f.at(s1, n);
    g.setColor(c);
    g.setStroke(w);
    g.drawLine(a.x, a.y, b.x, b.y);
    g.setStroke(1);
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

        int centerY = projectHeight(std::max(1.0, depth), impact.height01).y
                - static_cast<int>(impact.vSpread * 300);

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

    // Player tracers carry real screen-space endpoints (muzzle ->
    // crosshair), so draw them directly with a fast fade. This is the ONE
    // visible trail per shot; rounds in flight are not drawn separately.
    for (const Tracer& tracer : tracers) {
        double f = std::max(0.0, std::min(1.0, 1.0 - tracer.age / std::max(0.01, tracer.life)));
        int alpha = static_cast<int>(230 * f);
        if (alpha <= 0) {
            continue;
        }
        double x1 = ii(tracer.s1x), y1 = ii(tracer.s1y);
        double x2 = ii(tracer.s2x), y2 = ii(tracer.s2y);
        g.setStroke(6, Cap::Round);
        g.setColor(RGBA(255, 170, 30, alpha / 2));
        g.drawLine(x1, y1, x2, y2);
        g.setStroke(2, Cap::Round);
        g.setColor(RGBA(255, 240, 180, alpha));
        g.drawLine(x1, y1, x2, y2);
        g.setStroke(1);
    }

    // Enemy projectiles: bright cores with a short glowing trail.
    for (const Bullet& bullet : enemyBullets) {
        int headX, tailX;
        double headDepth, tailDepth;
        bool headOk = worldToScreen(bullet.x, bullet.y, headX, headDepth);
        bool tailOk = worldToScreen(bullet.px, bullet.py, tailX, tailDepth);
        // Depth test uses the tail sample, as the Java build did.
        if (!headOk || !tailOk || occluded(headX, tailDepth)) {
            continue;
        }
        int cy = static_cast<int>(cameraHorizon());
        g.setStroke(5, Cap::Round);
        g.setColor(RGBA(255, 70, 35, 150));
        g.drawLine(tailX, cy, headX, cy);
        g.setStroke(2, Cap::Round);
        g.setColor(pal::White);
        g.drawLine(tailX, cy, headX, cy);
        g.fillOval(headX - 4, cy - 4, 8, 8);
        g.setStroke(1);
    }
}

// ============================================================
// GRENADE
// ============================================================

void drawGrenadeSprite(Canvas& g, double cx, double cy, double r, double roll, double blink, int kind) {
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
    if (throwT <= 0) {
        return;
    }
    gSleeve = cosmetics::uniform(profile_.uniform).uniformDark;
    const double t = 1.0 - throwT / 0.5;
    double e = t * t * (3 - 2 * t);
    double x = (WIDTH - 250) + (WIDTH / 2.0 + 110 - (WIDTH - 250)) * e;
    double y = (HEIGHT - 60) + (HEIGHT / 2.0 + 90 - (HEIGHT - 60)) * e;
    double r = 46 - 22 * e;
    double fade = t > 0.8 ? (1 - t) / 0.2 : 1.0;
    g.setColor(RGBA(0, 0, 0, 0));
    sleeve(g, x + r * 0.7, y + r * 0.8, 0.55, 0.84, 340, r * 0.55, r * 0.95);
    drawGrenadeSprite(g, x, y, r, t * 6, 0, throwKind);
    // Glove: palm under, fingers over the front, thumb on the lever.
    RGBA glove(30, 31, 34, static_cast<int>(255 * fade));
    g.setColor(glove);
    g.fillRoundRect(x - r * 0.2, y + r * 0.1, r * 1.3, r * 0.9, r * 0.35, r * 0.35);
    for (int k = 0; k < 4; k++) {
        finger(g, {x - r * 0.1 + k * r * 0.26, y + r * 0.7}, {x - r * 0.35 + k * r * 0.26, y - r * 0.15}, r * 0.26, glove);
    }
    finger(g, {x + r * 0.9, y + r * 0.6}, {x + r * 0.75, y - r * 0.35}, r * 0.3, glove);
}

// ============================================================
// PLAYER GUN
// ============================================================

Vec2 Game::gunRearPivot() const {
    double amp = 1 - ads01 * 0.85;
    double sx = (bobX + swayX) * amp;
    double sy = (bobY + swayY) * amp;
    double rx = WIDTH - 200 + sx;
    double ry = HEIGHT - 118 + sy + recoil * 1.4 + (reloadDip() + throwDip()) * 120 + player.crouchAmount * 35;
    if (ads01 > 0) {
        rx += (WIDTH / 2.0 - rx) * ads01 * 0.55;
        ry += (HEIGHT / 2.0 + 60 - ry) * ads01 * 0.55;
    }
    return {rx, ry};
}

// Unit bore direction: from the rear pivot toward the crosshair, so the
// barrel converges on it by construction.
void Game::gunMuzzleDir(double& dx, double& dy) const {
    Vec2 r = gunRearPivot();
    dx = WIDTH / 2.0 - r.x;
    dy = HEIGHT / 2.0 - r.y;
    double len = std::max(1.0, std::hypot(dx, dy));
    dx /= len;
    dy /= len;
}

namespace {

// How one long gun is built (distances are s along the bore, authored so
// the muzzle ends around muzzleEnd).
struct LongLook {
    double butt;        // rear of the stock
    int stock;          // 0 collapsible, 1 wood, 2 wire, 3 sniper, 4 fixed heavy
    double recEnd;      // end of the upper receiver
    double guardStart;
    double guardEnd;
    double barrelEnd;   // where the muzzle device / suppressor starts
    double muzzleEnd;
    int mag;            // 0 curved STANAG, 1 AK, 2 straight long, 3 box, 4 short internal, 5 under-barrel tube
    int optic;          // 0 red dot, 1 iron sights, 2 scope, 3 carry-handle / rail only
    bool wood;          // wood furniture
    bool pump;
    bool bipod;
    bool bolt;
    int muzzle;         // 0 flash hider, 1 AK brake, 2 bare, 3 shroud, 4 heavy perforated, 5 big brake
    double handS;       // support hand position
};

LongLook lookFor(loadout::GunStyle st) {
    using loadout::GunStyle;
    switch (st) {
        case GunStyle::Ak: return {-134, 1, 90, 60, 166, 200, 228, 1, 1, true, false, false, false, 1, 108};
        case GunStyle::Smg: return {-96, 2, 66, 36, 126, 146, 176, 2, 1, false, false, false, false, 3, 78};
        case GunStyle::Shotgun: return {-132, 1, 74, 80, 196, 210, 236, 5, 1, true, true, false, false, 2, 134};
        case GunStyle::Sniper: return {-138, 3, 100, 70, 178, 208, 242, 4, 2, false, false, true, true, 5, 124};
        case GunStyle::Lmg: return {-132, 4, 96, 62, 184, 206, 238, 3, 3, false, false, true, false, 4, 126};
        default: return {-138, 0, 92, 62, 172, 204, 228, 0, 0, false, false, false, false, 0, 112};
    }
}

} // namespace

void Game::drawGun(Canvas& g) const {
    if (player.weapon == 1) {
        drawSecondaryGun(g);
        return;
    }
    gSleeve = cosmetics::uniform(profile_.uniform).uniformDark;
    const loadout::WeaponDef& wd = wdef();
    const LongLook L = lookFor(wd.style);
    Vec2 rear = gunRearPivot();
    double dx, dy;
    gunMuzzleDir(dx, dy);
    const GunFrame f{rear.x, rear.y, dx, dy, dy, -dx};
    const double px = f.px, py = f.py;

    const Affine old = g.getTransform();
    g.setStroke(1);
    // Suppressor fit / removal: the rifle swings in and tips up so the
    // muzzle comes into view while the support hand works the can.
    const double fit = suppressorFit01();
    const double env = fit > 0 ? std::sin(fit * kPi) : 0.0;
    if (env > 0) {
        g.translate(-170 * env, -40 * env);
        g.rotate(-0.3 * env, px, py);
    }
    double wob = reloadDip() * std::sin(player.reloadT * 10) * 6.0;
    g.translate(wob * f.nx, std::fabs(wob) * 0.5);
    // Scale about the rear pivot so the drawn muzzle reaches the tracer
    // spawn point (the model is authored muzzleEnd long).
    double gunK = (300 * wd.viewLen - ads01 * 90) / L.muzzleEnd;
    g.translate(px, py);
    g.scale(gunK, gunK);
    g.translate(-px, -py);
    const double slide = slideKick * 10;

    const bool wood = L.wood;
    const RGBA black(18, 19, 22);
    const RGBA body = wd.style == loadout::GunStyle::Lmg ? RGBA(40, 42, 40) : RGBA(34, 35, 40);
    const RGBA mid = wd.style == loadout::GunStyle::Sniper ? RGBA(44, 50, 46) : RGBA(48, 50, 56);
    const RGBA glove(30, 31, 34);
    const RGBA woodC(118, 74, 40);
    const RGBA woodD(84, 52, 28);

    // Pump: the forend slides back and forward after each shot.
    double pumpOff = 0;
    if (L.pump && pumpT > 0) {
        double phase = 1.0 - pumpT / std::max(0.01, wd.fireDelay * 0.9);
        pumpOff = (phase > 0.2 && phase < 0.85) ? std::sin((phase - 0.2) / 0.65 * kPi) * 34 : 0.0;
    }

    // ---- forearms first (under the gun) ----
    const bool throwing = throwT > 0;
    Vec2 gripPos = f.at(-28, 52);
    if (!throwing) {
        sleeve(g, gripPos.x + 2, gripPos.y + 22, 0.36, 0.93, 300, 22, 36);
    }
    double canOff = suppressedNow() ? 0.0 : 1.0;
    if (fit > 0) {
        auto ease = [](double t) {
            t = std::max(0.0, std::min(1.0, t));
            return t * t * (3 - 2 * t);
        };
        canOff = player.suppressorFitting ? 1.0 - ease((fit - 0.12) / 0.4) : ease((fit - 0.45) / 0.4);
    }
    const double canS0 = L.barrelEnd - 2 + canOff * 140;
    const double canLen = 76;
    double handBlend = std::min(1.0, env * 1.7);
    double handS = L.handS - pumpOff + (canS0 + canLen * 0.5 - L.handS) * handBlend;
    Vec2 wrist = f.at(handS, 46 - 8 * handBlend);
    sleeve(g, wrist.x, wrist.y + 6, 0.2, 0.98, 300, 21, 34);

    // ---- bipod (folded under the barrel) ----
    if (L.bipod) {
        block(g, f, L.guardEnd - 52, 20, L.guardEnd + 14, 27, RGBA(22, 23, 26), 0.3);
        block(g, f, L.guardEnd - 40, 26, L.guardEnd + 4, 31, RGBA(16, 17, 19), 0.0);
    }

    // ---- stock ----
    {
        if (L.stock == 2) {
            // Wire stock: two struts and a small butt plate.
            along(g, f, L.butt, -58, -14, 3, RGBA(60, 62, 68));
            along(g, f, L.butt, -58, 16, 3, RGBA(60, 62, 68));
            tick(g, f, L.butt, -18, 20, 3, RGBA(40, 42, 46));
            block(g, f, L.butt - 6, -16, L.butt, 20, RGBA(14, 15, 17));
        } else {
            const bool w = L.stock == 1;
            const RGBA sc = w ? woodC : (wd.style == loadout::GunStyle::Sniper ? RGBA(40, 48, 42) : RGBA(26, 28, 32));
            if (L.stock == 0) {
                block(g, f, -70, -6, -38, 16, RGBA(24, 26, 29));  // buffer tube
            }
            double top = L.stock == 3 ? -34 : -26;
            double bot = L.stock == 3 ? 20 : L.stock == 4 ? 38 : 34;
            Vec2 a = f.at(L.butt, top), b = f.at(-70, top - 2), c = f.at(-58, 12), d = f.at(L.butt + 4, bot);
            const double xs[4] = {a.x, b.x, c.x, d.x};
            const double ys[4] = {a.y, b.y, c.y, d.y};
            g.setColor(sc);
            g.fillPolygon(xs, ys, 4);
            along(g, f, L.butt + 4, -72, top, 2.5, w ? RGBA(160, 112, 66, 200) : RGBA(70, 74, 82, 200));
            if (!w) {
                for (int k = 0; k < 4; k++) {
                    tick(g, f, L.butt + 10 + k * 10, top + 6, bot - 10 - k * 3, 1.5, RGBA(10, 11, 13, 160));
                }
            }
            block(g, f, L.butt - 10, top, L.butt, bot, w ? woodD : RGBA(12, 13, 15));  // butt pad
            if (L.stock == 3) {
                block(g, f, -112, -44, -72, -34, RGBA(46, 54, 48));  // tall cheek riser
            } else if (!w) {
                block(g, f, -112, -36, -78, -26, RGBA(40, 42, 48));
            }
        }
    }

    // ---- lower receiver, trigger guard, pistol grip ----
    block(g, f, -58, -2, 42, 22, body);
    {
        Vec2 a = f.at(-46, 18), b = f.at(-18, 18), c = f.at(-10, 82), d = f.at(-40, 82);
        const double xs[4] = {a.x, b.x, c.x, d.x};
        const double ys[4] = {a.y, b.y, c.y, d.y};
        g.setColor(wood && wd.style == loadout::GunStyle::Ak ? RGBA(96, 60, 34) : RGBA(24, 25, 29));
        g.fillPolygon(xs, ys, 4);
        for (int k = 0; k < 6; k++) {
            Vec2 l0 = f.at(-44 + k * 0.7, 28 + k * 9), l1 = f.at(-20 + k * 0.7, 28 + k * 9);
            g.setColor(RGBA(50, 52, 58, 170));
            g.drawLine(l0.x, l0.y, l1.x, l1.y);
        }
    }
    along(g, f, -12, 24, 28, 3, RGBA(14, 15, 18));  // trigger guard
    tick(g, f, 24, 20, 30, 3, RGBA(14, 15, 18));
    tick(g, f, -12, 20, 30, 3, RGBA(14, 15, 18));
    tick(g, f, 6, 20, 34, 3, RGBA(90, 92, 100));  // trigger

    // ---- magazine ----
    {
        double fill = static_cast<double>(player.mag[player.weapon]) / std::max(1, wd.magSize);
        auto mag = [&](Vec2 a, Vec2 b, Vec2 c, Vec2 d, RGBA col) {
            const double xs[4] = {a.x, b.x, c.x, d.x};
            const double ys[4] = {a.y, b.y, c.y, d.y};
            g.setColor(col);
            g.fillPolygon(xs, ys, 4);
        };
        switch (L.mag) {
            case 0:  // STANAG
                mag(f.at(2, 20), f.at(34, 20), f.at(48, 78), f.at(22, 78), RGBA(24, 25, 29));
                mag(f.at(22, 78), f.at(48, 78), f.at(54, 96), f.at(26, 94), RGBA(30, 31, 36));
                for (int k = 0; k < 6; k++) {
                    Vec2 r0 = f.at(5 + k * 3, 28 + k * 9.5), r1 = f.at(31 + k * 3, 28 + k * 9.5);
                    g.setColor(RGBA(60, 62, 70, 150));
                    g.drawLine(r0.x, r0.y, r1.x, r1.y);
                }
                break;
            case 1:  // AK: long, strongly curved steel magazine
                mag(f.at(6, 20), f.at(38, 20), f.at(52, 66), f.at(24, 66), RGBA(64, 48, 36));
                mag(f.at(24, 66), f.at(52, 66), f.at(74, 100), f.at(44, 100), RGBA(58, 44, 33));
                for (int k = 0; k < 5; k++) {
                    Vec2 r0 = f.at(9 + k * 7, 28 + k * 14), r1 = f.at(37 + k * 7, 28 + k * 14);
                    g.setColor(RGBA(90, 70, 52, 150));
                    g.drawLine(r0.x, r0.y, r1.x, r1.y);
                }
                break;
            case 2:  // straight stick (SMG)
                mag(f.at(10, 20), f.at(36, 20), f.at(38, 104), f.at(12, 104), RGBA(26, 27, 31));
                for (int k = 0; k < 7; k++) {
                    tick(g, f, 10 + k * 0.3, 28 + k * 11, 28 + k * 11 + 0.1, 1, RGBA(0, 0, 0, 0));
                    Vec2 r0 = f.at(11, 30 + k * 11), r1 = f.at(37, 30 + k * 11);
                    g.setColor(RGBA(62, 64, 72, 140));
                    g.drawLine(r0.x, r0.y, r1.x, r1.y);
                }
                break;
            case 3:  // box magazine (LMG)
                mag(f.at(-4, 20), f.at(60, 20), f.at(60, 78), f.at(-4, 78), RGBA(40, 44, 36));
                mag(f.at(-4, 70), f.at(60, 70), f.at(60, 78), f.at(-4, 78), RGBA(26, 28, 24));
                for (int k = 0; k < 4; k++) {
                    tick(g, f, 6 + k * 14, 24, 68, 2, RGBA(70, 78, 62, 160));
                }
                break;
            case 4:  // short internal box (sniper)
                mag(f.at(4, 20), f.at(34, 20), f.at(34, 48), f.at(4, 48), RGBA(24, 26, 29));
                break;
            default:  // tube under the barrel (shotgun)
                block(g, f, 66, 20, L.guardEnd + 6, 28, RGBA(30, 32, 36), 0.3);
                block(g, f, L.guardEnd + 6, 19, L.guardEnd + 14, 29, RGBA(16, 17, 19), 0.0);
                break;
        }
        if (L.mag != 5 && L.mag != 4) {
            Vec2 w0 = f.at(30, 24), w1 = f.at(30 + (L.mag == 1 ? 26 : 12), 24 + 52 * fill);
            g.setColor(RGBA(200, 170, 80, 140));
            g.setStroke(3);
            g.drawLine(w0.x, w0.y, w1.x, w1.y);
            g.setStroke(1);
        }
    }

    // ---- upper receiver ----
    block(g, f, -58, -26, L.recEnd, -2, mid, 0.28);
    if (L.mag == 5) {
        // Shotgun: ejection / loading port with the action bar.
        block(g, f, -6, -22, 44, -8, RGBA(6, 7, 9), 0.0);
        block(g, f, 6, -17, 30, -12, RGBA(150, 40, 36), 0.3);  // red shell in the port
    } else {
        Vec2 a = f.at(-8, -22), b = f.at(34, -22), c = f.at(34, -8), d = f.at(-8, -8);
        const double xs[4] = {a.x, b.x, c.x, d.x};
        const double ys[4] = {a.y, b.y, c.y, d.y};
        g.setColor(RGBA(8, 9, 11));
        g.fillPolygon(xs, ys, 4);
        block(g, f, -2, -20, 30, -14, RGBA(70, 62, 40), 0.3);
    }
    if (L.bolt) {
        // Bolt handle with a ball knob, standing out from the action.
        along(g, f, 32, 46, -18, 4, RGBA(34, 36, 40));
        Vec2 knob = f.at(48, -18);
        g.setColor(RGBA(60, 62, 68));
        g.fillOval(knob.x - 6, knob.y - 6, 12, 12);
    } else if (L.mag != 5) {
        block(g, f, -64, -32, -44, -24, RGBA(20, 21, 24));  // charging handle
        tick(g, f, -50, -38, -32, 3, RGBA(60, 62, 68));
    }

    // ---- top rail / carry handle ----
    if (L.optic == 0 || L.optic == 2 || L.optic == 3) {
        double railEnd = L.optic == 2 ? 120 : L.guardEnd + 4;
        block(g, f, -58, -32, railEnd, -26, RGBA(26, 27, 31), 0.4);
        for (int k = -54; k < railEnd; k += 8) {
            tick(g, f, k, -32, -26, 2, RGBA(80, 82, 90, 170));
        }
    }
    if (L.optic == 3) {
        // LMG: hinged feed-tray cover and a carry handle.
        block(g, f, -30, -40, 60, -32, RGBA(36, 40, 34), 0.3);
        along(g, f, -4, 52, -52, 5, RGBA(22, 23, 25));
        tick(g, f, -4, -52, -32, 5, RGBA(22, 23, 25));
        tick(g, f, 52, -52, -32, 5, RGBA(22, 23, 25));
    }

    // ---- handguard / forend ----
    {
        const double gs = L.guardStart;
        const double ge = L.guardEnd;
        switch (wd.style) {
            case loadout::GunStyle::Ak:
                block(g, f, gs, -22, ge, 20, woodC, 0.24);
                block(g, f, gs, -26, ge - 14, -16, RGBA(70, 72, 78), 0.3);  // heat shield
                for (int k = 0; k < 5; k++) {
                    tick(g, f, gs + 14 + k * 18, -4, 14, 1.5, woodD);
                }
                break;
            case loadout::GunStyle::Smg:
                block(g, f, gs, -18, ge, 16, RGBA(28, 30, 34), 0.24);
                for (int k = 0; k < 6; k++) {
                    block(g, f, gs + 8 + k * 13, -8, gs + 16 + k * 13, -2, RGBA(6, 7, 8), 0.0);
                    block(g, f, gs + 8 + k * 13, 4, gs + 16 + k * 13, 10, RGBA(6, 7, 8), 0.0);
                }
                break;
            case loadout::GunStyle::Shotgun:
                block(g, f, ge - 72 - pumpOff, -14, ge - pumpOff, 22, woodC, 0.24);
                for (int k = 0; k < 6; k++) {
                    tick(g, f, ge - 66 - pumpOff + k * 10, -10, 18, 1.5, woodD);
                }
                block(g, f, gs, -8, ge - 72, 6, RGBA(22, 23, 26), 0.3);  // barrel behind the forend
                break;
            case loadout::GunStyle::Sniper:
                block(g, f, gs, -14, ge, 14, RGBA(34, 40, 36), 0.24);
                for (int k = 0; k < 6; k++) {
                    block(g, f, gs + 10 + k * 16, 0, gs + 20 + k * 16, 5, RGBA(6, 7, 8), 0.0);
                }
                break;
            case loadout::GunStyle::Lmg:
                block(g, f, gs, -26, ge, 24, RGBA(34, 36, 34), 0.2);
                for (int k = 0; k < 8; k++) {
                    block(g, f, gs + 10 + k * 14, -16, gs + 20 + k * 14, -9, RGBA(6, 7, 8), 0.0);
                    block(g, f, gs + 10 + k * 14, 4, gs + 20 + k * 14, 11, RGBA(6, 7, 8), 0.0);
                }
                block(g, f, gs, -26, gs + 8, 24, RGBA(52, 54, 52), 0.2);
                break;
            default:
                block(g, f, gs, -24, ge, 20, RGBA(30, 32, 36), 0.2);
                for (int k = 0; k < 6; k++) {
                    double s0 = gs + 16 + k * 16;
                    block(g, f, s0, 2, s0 + 11, 7, RGBA(6, 7, 8), 0.0);
                    block(g, f, s0, 12, s0 + 11, 17, RGBA(6, 7, 8), 0.0);
                }
                block(g, f, gs, -24, gs + 8, 22, RGBA(52, 54, 60), 0.2);
                tick(g, f, 96, 20, 30, 3, RGBA(18, 19, 22));
                break;
        }
    }

    // ---- barrel, gas block, front sight ----
    block(g, f, L.guardEnd, -7, L.barrelEnd - slide, 7, black);
    if (L.mag != 5) {
        block(g, f, L.guardEnd, -26, L.guardEnd + 10, -4, RGBA(20, 21, 24), 0.3);  // gas block
    }
    if (L.optic == 0 || L.optic == 1 || L.optic == 3) {
        double fs = L.guardEnd + 4;
        Vec2 a = f.at(fs, -26), b = f.at(fs, wd.style == loadout::GunStyle::Ak ? -48 : -42);
        g.setColor(RGBA(12, 13, 16));
        g.setStroke(3);
        g.drawLine(a.x, a.y, b.x, b.y);
        g.setColor(RGBA(200, 255, 200));
        Vec2 tip = f.at(fs, wd.style == loadout::GunStyle::Ak ? -49 : -43);
        g.fillOval(tip.x - 2, tip.y - 2, 4, 4);
        g.setStroke(1);
    }
    if (L.optic == 1 && !L.pump) {
        // Rear aperture sight.
        block(g, f, -12, -40, 0, -26, RGBA(16, 17, 20), 0.0);
        Vec2 hole = f.at(-6, -36);
        g.setColor(RGBA(0, 0, 0));
        g.fillOval(hole.x - 2, hole.y - 2, 4, 4);
    }

    // ---- optics ----
    if (L.optic == 0) {
        block(g, f, -12, -38, 36, -32, RGBA(14, 15, 18), 0.0);
        block(g, f, -16, -64, 40, -38, RGBA(20, 22, 26), 0.3);
        Vec2 lens0 = f.at(38, -60), lens1 = f.at(38, -42);
        g.setColor(RGBA(80, 150, 200, 190));
        g.setStroke(5, Cap::Round);
        g.drawLine(lens0.x, lens0.y, lens1.x, lens1.y);
        g.setColor(RGBA(255, 70, 60, 230));
        Vec2 dot = f.at(38, -51);
        g.fillOval(dot.x - 2.5, dot.y - 2.5, 5, 5);
        g.setColor(RGBA(255, 255, 255, 90));
        Vec2 gl = f.at(10, -60);
        g.setStroke(2);
        g.drawLine(gl.x, gl.y, f.at(32, -60).x, f.at(32, -60).y);
        g.setStroke(1);
    } else if (L.optic == 2) {
        // Long scope on two rings: tube, flared front bell, turrets, lens.
        block(g, f, -4, -42, 6, -32, RGBA(16, 17, 20), 0.0);
        block(g, f, 76, -42, 86, -32, RGBA(16, 17, 20), 0.0);
        block(g, f, -26, -60, 122, -44, RGBA(22, 24, 28), 0.3);
        block(g, f, 122, -66, 144, -40, RGBA(18, 19, 22), 0.3);
        block(g, f, 36, -66, 48, -60, RGBA(30, 32, 36), 0.0);   // elevation turret
        block(g, f, 36, -42, 48, -36, RGBA(30, 32, 36), 0.0);
        Vec2 l0 = f.at(145, -64), l1 = f.at(145, -42);
        g.setColor(RGBA(90, 170, 230, 200));
        g.setStroke(5, Cap::Round);
        g.drawLine(l0.x, l0.y, l1.x, l1.y);
        g.setColor(RGBA(255, 255, 255, 110));
        g.setStroke(2);
        g.drawLine(l0.x, l0.y + 4, l1.x, l1.y - 8);
        g.setStroke(1);
    }

    // ---- suppressor can / muzzle device ----
    if (canOff < 0.999) {
        double s0 = canS0 - slide;
        block(g, f, s0, -15, s0 + canLen, 15, RGBA(32, 33, 38), 0.25);
        block(g, f, s0 + canLen - 5, -13, s0 + canLen, 13, RGBA(12, 13, 15), 0.0);
        double twist = fit * 60;
        for (double k = 0; k < canLen - 10; k += 11) {
            double s = s0 + 6 + std::fmod(k + twist, canLen - 12);
            tick(g, f, s, -14, 14, 1.5, RGBA(62, 64, 72, 190));
        }
        Vec2 hole = f.at(s0 + canLen, 0);
        g.setColor(pal::Black);
        g.fillOval(hole.x - 5, hole.y - 5, 10, 10);
    } else {
        double m0 = L.barrelEnd - slide;
        double m1 = L.muzzleEnd - slide;
        switch (L.muzzle) {
            case 1:  // AK slant brake
                block(g, f, m0, -9, m1 - 6, 9, RGBA(22, 23, 26), 0.25);
                block(g, f, m1 - 12, -12, m1, 12, RGBA(14, 15, 17), 0.2);
                break;
            case 2:  // bare barrel muzzle
                block(g, f, m0, -6, m1, 6, RGBA(16, 17, 20), 0.2);
                break;
            case 3:  // SMG: perforated shroud
                block(g, f, m0, -12, m1, 12, RGBA(26, 28, 32), 0.25);
                for (int k = 0; k < 4; k++) {
                    block(g, f, m0 + 5 + k * 8, -6, m0 + 9 + k * 8, 6, RGBA(4, 5, 6), 0.0);
                }
                break;
            case 4:  // LMG: heavy barrel, flash hider
                block(g, f, m0, -12, m1 - 22, 12, RGBA(24, 25, 28), 0.25);
                block(g, f, m1 - 22, -10, m1, 10, RGBA(14, 15, 18), 0.2);
                for (int k = 0; k < 3; k++) {
                    tick(g, f, m1 - 18 + k * 6, -10, 10, 2, RGBA(0, 0, 0, 200));
                }
                break;
            case 5:  // sniper: big brake with ports
                block(g, f, m0, -11, m1, 11, RGBA(18, 19, 22), 0.25);
                for (int k = 0; k < 3; k++) {
                    block(g, f, m0 + 8 + k * 7, -11, m0 + 11 + k * 7, -4, RGBA(0, 0, 0), 0.0);
                }
                break;
            default:  // birdcage flash hider
                block(g, f, m0, -9, m1, 9, RGBA(16, 17, 20), 0.25);
                for (int k = 0; k < 3; k++) {
                    tick(g, f, m0 + 6 + k * 7, -9, 9, 2, RGBA(0, 0, 0, 200));
                }
                break;
        }
        Vec2 hole = f.at(m1, 0);
        g.setColor(pal::Black);
        g.fillOval(hole.x - 4, hole.y - 4, 8, 8);
    }

    // ---- hands (on top of the gun) ----
    if (!throwing) {
        Vec2 palm = f.at(-30, 46);
        g.setColor(glove);
        g.fillRoundRect(palm.x - 20, palm.y - 20, 40, 44, 14, 14);
        for (int k = 0; k < 4; k++) {
            finger(g, f.at(-22, 34 + k * 11), f.at(-2, 38 + k * 11), 11, glove);
        }
        finger(g, f.at(-36, 36), f.at(-34, 6), 12, glove);
        g.setColor(RGBA(70, 72, 80, 150));
        Vec2 knuckle0 = f.at(-24, 32), knuckle1 = f.at(-24, 72);
        g.setStroke(2);
        g.drawLine(knuckle0.x, knuckle0.y, knuckle1.x, knuckle1.y);
        g.setStroke(1);
    }
    {
        double hs = handS;
        Vec2 palm = f.at(hs, 28);
        g.setColor(glove);
        g.fillRoundRect(palm.x - 26, palm.y - 18, 52, 36, 14, 14);
        for (int k = 0; k < 4; k++) {
            finger(g, f.at(hs - 18 + k * 13, 22), f.at(hs - 20 + k * 13, -4), 11, glove);
        }
        finger(g, f.at(hs - 24, 14), f.at(hs - 2, -10), 12, glove);
    }

    // ---- muzzle flash ----
    const double muzzleS = suppressedNow() && fit == 0 ? canS0 + canLen : L.muzzleEnd;
    Vec2 tip = f.at(muzzleS - slide, 0);
    if (muzzle > 0 && suppressedNow()) {
        g.setColor(RGBA(255, 190, 90, 90));
        g.fillOval(ii(tip.x) - 6, ii(tip.y) - 6, 12, 12);
    } else if (muzzle > 0) {
        double big = wd.style == loadout::GunStyle::Shotgun ? 1.6 : wd.style == loadout::GunStyle::Sniper ? 1.4 : 1.0;
        g.setColor(RGBA(255, 170, 40, 150));
        g.fillOval(ii(tip.x) - 18 * big, ii(tip.y) - 18 * big, 36 * big, 36 * big);
        g.setColor(RGBA(255, 240, 190));
        g.fillOval(ii(tip.x) - 7 * big, ii(tip.y) - 7 * big, 14 * big, 14 * big);
        for (int k = 0; k < 4; k++) {
            double a = k * kPi / 2 + kPi / 4;
            g.setColor(RGBA(255, 210, 90, 170));
            g.setStroke(3, Cap::Round);
            g.drawLine(tip.x, tip.y, tip.x + std::cos(a) * 24 * big, tip.y + std::sin(a) * 24 * big);
        }
        g.setStroke(1);
    }
    g.setTransform(old);
    drawShell(g);
    drawGunVignette(g);
}

void Game::drawSecondaryGun(Canvas& g) const {
    double amp = 1 - ads01 * 0.85;
    double sx = (bobX * 0.7 + swayX) * amp;
    double sy = (bobY * 0.7 + swayY) * amp;
    double rx = WIDTH - 200 + sx;
    double ry = HEIGHT - 150 + sy + recoil * 1.2 + (reloadDip() * 0.75 + throwDip()) * 100 + player.crouchAmount * 25;
    if (ads01 > 0) {
        rx += (WIDTH / 2.0 - rx) * ads01 * 0.55;
        ry += (HEIGHT / 2.0 + 60 - ry) * ads01 * 0.55;
    }
    double dx = WIDTH / 2.0 - rx;
    double dy = HEIGHT / 2.0 - ry;
    double len = std::max(1.0, std::hypot(dx, dy));
    dx /= len;
    dy /= len;
    // +n points to the BOTTOM of the gun on screen (grip / trigger guard).
    const GunFrame f{rx, ry, dx, dy, dy, -dx};
    gSleeve = cosmetics::uniform(profile_.uniform).uniformDark;
    const loadout::GunStyle st = wdef().style;
    const bool revolver = st == loadout::GunStyle::Revolver;
    const bool machine = st == loadout::GunStyle::MachinePistol;

    const Affine old = g.getTransform();
    g.setStroke(1);
    g.translate(rx, ry);
    g.scale(1.3, 1.3);
    g.translate(-rx, -ry);
    const double sk = slideKick * 12;
    const RGBA glove(30, 31, 34);

    // Forearms (under the gun): firing arm and the support arm.
    const bool throwing = throwT > 0;
    Vec2 gripBase = f.at(0, 62);
    if (!throwing) {
        sleeve(g, gripBase.x + 14, gripBase.y + 44, 0.3, 0.95, 280, 22, 36);
    }
    Vec2 supp = f.at(40, 78);
    sleeve(g, supp.x - 6, supp.y + 30, -0.35, 0.94, 260, 20, 32);

    // Frame: dust cover, rail and the grip angled back.
    block(g, f, -6, 12, 128, 26, RGBA(26, 27, 32), 0.3);
    for (int k = 0; k < 3; k++) {
        tick(g, f, 70 + k * 14, 14, 25, 3, RGBA(8, 9, 11));  // rail slots
    }
    {
        Vec2 a = f.at(-10, 14), b = f.at(34, 14), c = f.at(18, 110), d = f.at(-30, 110);
        const double xs[4] = {a.x, b.x, c.x, d.x};
        const double ys[4] = {a.y, b.y, c.y, d.y};
        g.setColor(revolver ? RGBA(112, 70, 38) : RGBA(24, 25, 29));
        g.fillPolygon(xs, ys, 4);
        if (machine) {
            // Extended magazine below the grip.
            Vec2 e0 = f.at(-28, 108), e1 = f.at(10, 108), e2 = f.at(6, 160), e3 = f.at(-34, 160);
            const double ex[4] = {e0.x, e1.x, e2.x, e3.x};
            const double ey[4] = {e0.y, e1.y, e2.y, e3.y};
            g.setColor(RGBA(28, 29, 33));
            g.fillPolygon(ex, ey, 4);
            for (int k = 0; k < 4; k++) {
                Vec2 r0 = f.at(-30, 118 + k * 11), r1 = f.at(8, 118 + k * 11);
                g.setColor(RGBA(70, 72, 80, 140));
                g.drawLine(r0.x, r0.y, r1.x, r1.y);
            }
        }
        // Stippled panel on the grip.
        for (int row = 0; row < 7; row++) {
            for (int col = 0; col < 3; col++) {
                Vec2 dot = f.at(-6 + col * 11 - row * 3.2, 28 + row * 11);
                g.setColor(RGBA(62, 64, 72, 170));
                g.fillRect(dot.x, dot.y, 3, 3);
            }
        }
        block(g, f, -28, 104, 14, 112, RGBA(40, 41, 46), 0.2);  // magazine base plate
    }
    // Trigger guard + trigger.
    along(g, f, 40, 98, 26, 3, RGBA(12, 13, 16));
    tick(g, f, 98, 14, 26, 3, RGBA(12, 13, 16));
    tick(g, f, 52, 14, 32, 3, RGBA(12, 13, 16));
    along(g, f, 52, 90, 32, 3, RGBA(12, 13, 16));
    tick(g, f, 70, 14, 28, 4, RGBA(100, 102, 110));

    if (revolver) {
        // Long barrel with an underlug, swing-out cylinder, hammer, rear sight.
        block(g, f, 14, -12, 196, 2, RGBA(60, 62, 70), 0.3);
        block(g, f, 40, 2, 188, 12, RGBA(48, 50, 58), 0.2);
        block(g, f, 186, -16, 198, -4, RGBA(14, 15, 18), 0.0);   // front sight
        block(g, f, 12, -26, 70, 16, RGBA(66, 68, 76), 0.3);      // cylinder
        for (int k = 0; k < 5; k++) {
            tick(g, f, 16 + k * 10.5, -24, 14, 3, RGBA(30, 32, 38));  // flutes
        }
        block(g, f, -22, -22, 16, 8, RGBA(58, 60, 68), 0.3);      // frame behind the cylinder
        block(g, f, -26 + slideKick * 8, -34, -10 + slideKick * 8, -22, RGBA(40, 42, 48), 0.2);  // hammer
        block(g, f, -26, -26, -12, -20, RGBA(14, 15, 18), 0.0);   // rear sight
        along(g, f, 14, 196, -12, 2, RGBA(150, 154, 164, 200));
    } else {
    // Barrel tip and slide (kicks back on recoil).
    block(g, f, 150, -10, 192, 4, RGBA(14, 15, 18), 0.2);
    block(g, f, -34 - sk, -24, 170 - sk, 12, RGBA(40, 41, 47), 0.3);
    // Slide detail: serrations front and back, ejection port, slide lock.
    for (int k = 0; k < 6; k++) {
        tick(g, f, -26 - sk + k * 5, -22, 10, 1.5, RGBA(10, 11, 13, 190));
        tick(g, f, 122 - sk + k * 5, -22, 10, 1.5, RGBA(10, 11, 13, 190));
    }
    block(g, f, 40 - sk, -20, 90 - sk, -4, RGBA(6, 7, 9), 0.0);
    block(g, f, 46 - sk, -18, 70 - sk, -12, RGBA(150, 120, 60), 0.0);  // chambered round gleam
    along(g, f, -34 - sk, 170 - sk, -24, 2, RGBA(120, 124, 134, 200));
    if (machine) {
        for (int k = 0; k < 3; k++) {
            block(g, f, 140 - sk + k * 9, -24, 145 - sk + k * 9, -14, RGBA(0, 0, 0), 0.0);  // compensator ports
        }
        block(g, f, 150 - sk, -22, 172 - sk, 12, RGBA(24, 25, 29), 0.2);
    }
    // Sights: rear notch and front post with a dot.
    block(g, f, -30 - sk, -32, -14 - sk, -24, RGBA(14, 15, 18), 0.0);
    tick(g, f, -22 - sk, -31, -25, 2, RGBA(0, 0, 0));
    block(g, f, 152 - sk, -31, 164 - sk, -24, RGBA(14, 15, 18), 0.0);
    {
        Vec2 d = f.at(158 - sk, -29);
        g.setColor(RGBA(190, 255, 180));
        g.fillOval(d.x - 1.5, d.y - 1.5, 3, 3);
        Vec2 r0 = f.at(-22 - sk, -30), r1 = f.at(-22 - sk, -26);
        g.setColor(RGBA(190, 255, 180, 170));
        g.drawLine(r0.x, r0.y, r1.x, r1.y);
    }

    }

    // Hands: firing hand wraps the grip, support hand cups it from below.
    {
        if (!throwing) {
            Vec2 palm = f.at(-12, 52);
            g.setColor(glove);
            g.fillRoundRect(palm.x - 22, palm.y - 24, 44, 52, 14, 14);
            for (int k = 0; k < 3; k++) {
                finger(g, f.at(-6, 40 + k * 12), f.at(30, 44 + k * 12), 12, glove);
            }
            finger(g, f.at(-26, 34), f.at(40, 18), 12, glove);  // thumb along the frame
        }
        Vec2 s = f.at(30, 82);
        g.setColor(RGBA(34, 35, 38));
        g.fillRoundRect(s.x - 28, s.y - 16, 56, 34, 14, 14);
        for (int k = 0; k < 3; k++) {
            finger(g, f.at(8 + k * 12, 94), f.at(14 + k * 12, 64), 11, RGBA(34, 35, 38));
        }
    }

    // Muzzle.
    Vec2 tip = f.at(revolver ? 198 : 192, -3);
    g.setColor(pal::Black);
    g.fillOval(ii(tip.x) - 3, ii(tip.y) - 3, 6, 6);
    if (muzzle > 0) {
        g.setColor(RGBA(255, 190, 80, 150));
        g.fillOval(ii(tip.x) - 13, ii(tip.y) - 13, 26, 26);
        g.setColor(pal::TracerCore);
        g.fillOval(ii(tip.x) - 5, ii(tip.y) - 5, 10, 10);
    }
    g.setTransform(old);

    if (shellT < 0.8) {
        double fs = 1.0 - shellT / 0.8;
        g.setColor(RGBA(220, 170, 60, static_cast<int>(255 * fs)));
        g.fillOval(ii(shellX), ii(shellY), 7, 7);
    }
    drawGunVignette(g);
}

void Game::drawShell(Canvas& g) const {
    if (shellT > 0.8) {
        return;
    }
    double f = 1.0 - shellT / 0.8;
    int a = std::min(255, static_cast<int>(255 * f));
    const int sz = 8;
    g.setColor(RGBA(220, 170, 60, a));
    g.fillOval(ii(shellX) - sz / 2, ii(shellY) - sz / 2, sz, sz);
    g.setColor(RGBA(255, 230, 150, a));
    g.fillOval(ii(shellX) - sz / 4, ii(shellY) - sz / 4, sz / 2, sz / 2);
}

// Soft shadow under the gun grounds it on screen.
void Game::drawGunVignette(Canvas& g) const {
    g.setColor(RGBA(0, 0, 0, 50));
    g.fillOval(WIDTH - 560, HEIGHT - 60, 420, 40);
}
