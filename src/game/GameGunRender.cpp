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
void sleeve(Canvas& g, double x, double y, double vx, double vy, double len, double w0, double w1) {
    double l = std::max(1e-6, std::hypot(vx, vy));
    vx /= l;
    vy /= l;
    double ox = -vy;
    double oy = vx;
    {
        const double xs[4] = {ii(x + ox * w0), ii(x - ox * w0), ii(x + vx * len - ox * w1), ii(x + vx * len + ox * w1)};
        const double ys[4] = {ii(y + oy * w0), ii(y - oy * w0), ii(y + vy * len - oy * w1), ii(y + vy * len + oy * w1)};
        g.setColor(RGBA(40, 46, 38));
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

void drawGrenadeSprite(Canvas& g, double cx, double cy, double r, double roll, double blink) {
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
    const double t = 1.0 - throwT / 0.5;
    double e = t * t * (3 - 2 * t);
    double x = (WIDTH - 250) + (WIDTH / 2.0 + 110 - (WIDTH - 250)) * e;
    double y = (HEIGHT - 60) + (HEIGHT / 2.0 + 90 - (HEIGHT - 60)) * e;
    double r = 46 - 22 * e;
    double fade = t > 0.8 ? (1 - t) / 0.2 : 1.0;
    g.setColor(RGBA(0, 0, 0, 0));
    sleeve(g, x + r * 0.7, y + r * 0.8, 0.55, 0.84, 340, r * 0.55, r * 0.95);
    drawGrenadeSprite(g, x, y, r, t * 6, 0);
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

void Game::drawGun(Canvas& g) const {
    if (player.weapon == 1) {
        drawSecondaryGun(g);
        return;
    }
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
    // spawn point; the model is authored 226 long.
    double gunK = (300 - ads01 * 90) / 226.0;
    g.translate(px, py);
    g.scale(gunK, gunK);
    g.translate(-px, -py);
    const double slide = slideKick * 10;

    const RGBA black(18, 19, 22);
    const RGBA body(34, 35, 40);
    const RGBA mid(48, 50, 56);
    const RGBA glove(30, 31, 34);

    // ---- forearms first (under the gun) ----
    // While a grenade is thrown the firing hand is the one throwing, so its
    // arm and hand are not drawn on the gun.
    const bool throwing = throwT > 0;
    Vec2 gripPos = f.at(-28, 52);
    if (!throwing) {
        sleeve(g, gripPos.x + 2, gripPos.y + 22, 0.36, 0.93, 300, 22, 36);
    }
    // Suppressor position along the bore: 0 = seated, 1 = off the barrel.
    double canOff = player.suppressor ? 0.0 : 1.0;
    if (fit > 0) {
        auto ease = [](double t) {
            t = std::max(0.0, std::min(1.0, t));
            return t * t * (3 - 2 * t);
        };
        canOff = player.suppressorFitting ? 1.0 - ease((fit - 0.12) / 0.4) : ease((fit - 0.45) / 0.4);
    }
    const double canS0 = 202 + canOff * 140;
    const double canLen = 76;
    double handBlend = std::min(1.0, env * 1.7);
    double handS = 112 + (canS0 + canLen * 0.5 - 112) * handBlend;
    Vec2 wrist = f.at(handS, 46 - 8 * handBlend);
    sleeve(g, wrist.x, wrist.y + 6, 0.2, 0.98, 300, 21, 34);

    // ---- stock ----
    {
        // Buffer tube, then the adjustable stock with a cheek rise and pad.
        block(g, f, -70, -6, -38, 16, RGBA(24, 26, 29));
        Vec2 a = f.at(-132, -26), b = f.at(-70, -28), c = f.at(-58, 12), d = f.at(-128, 34);
        const double xs[4] = {a.x, b.x, c.x, d.x};
        const double ys[4] = {a.y, b.y, c.y, d.y};
        g.setColor(RGBA(26, 28, 32));
        g.fillPolygon(xs, ys, 4);
        along(g, f, -128, -72, -26, 2.5, RGBA(70, 74, 82, 200));
        for (int k = 0; k < 4; k++) {
            tick(g, f, -118 + k * 10, -20, 24 - k * 3, 1.5, RGBA(10, 11, 13, 160));
        }
        block(g, f, -138, -26, -128, 34, RGBA(12, 13, 15));  // rubber butt pad
        block(g, f, -112, -36, -78, -26, RGBA(40, 42, 48));  // cheek riser
    }

    // ---- lower receiver, trigger guard, pistol grip ----
    block(g, f, -58, -2, 42, 22, body);
    {
        Vec2 a = f.at(-46, 18), b = f.at(-18, 18), c = f.at(-10, 82), d = f.at(-40, 82);
        const double xs[4] = {a.x, b.x, c.x, d.x};
        const double ys[4] = {a.y, b.y, c.y, d.y};
        g.setColor(RGBA(24, 25, 29));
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

    // ---- magazine (curved, ribbed; the lighter strip shows what is left) ----
    {
        Vec2 a = f.at(2, 20), b = f.at(34, 20), c = f.at(48, 78), d = f.at(22, 78);
        const double xs[4] = {a.x, b.x, c.x, d.x};
        const double ys[4] = {a.y, b.y, c.y, d.y};
        g.setColor(RGBA(24, 25, 29));
        g.fillPolygon(xs, ys, 4);
        Vec2 e = f.at(22, 78), h = f.at(48, 78), i = f.at(54, 96), j = f.at(26, 94);
        const double xs2[4] = {e.x, h.x, i.x, j.x};
        const double ys2[4] = {e.y, h.y, i.y, j.y};
        g.setColor(RGBA(30, 31, 36));
        g.fillPolygon(xs2, ys2, 4);
        for (int k = 0; k < 6; k++) {
            Vec2 r0 = f.at(5 + k * 3, 28 + k * 9.5), r1 = f.at(31 + k * 3, 28 + k * 9.5);
            g.setColor(RGBA(60, 62, 70, 150));
            g.drawLine(r0.x, r0.y, r1.x, r1.y);
        }
        double fill = static_cast<double>(player.mag) / std::max(1, player.magSize);
        Vec2 w0 = f.at(30, 24), w1 = f.at(30 + 14, 24 + 54 * fill);
        g.setColor(RGBA(200, 170, 80, 140));
        g.setStroke(3);
        g.drawLine(w0.x, w0.y, w1.x, w1.y);
        g.setStroke(1);
        Vec2 well0 = f.at(0, 20), well1 = f.at(36, 20);
        g.setColor(RGBA(10, 11, 13));
        g.setStroke(3);
        g.drawLine(well0.x, well0.y, well1.x, well1.y);
        g.setStroke(1);
    }

    // ---- upper receiver, ejection port, charging handle ----
    block(g, f, -58, -26, 92, -2, mid, 0.28);
    {
        Vec2 a = f.at(-8, -22), b = f.at(34, -22), c = f.at(34, -8), d = f.at(-8, -8);
        const double xs[4] = {a.x, b.x, c.x, d.x};
        const double ys[4] = {a.y, b.y, c.y, d.y};
        g.setColor(RGBA(8, 9, 11));
        g.fillPolygon(xs, ys, 4);
        block(g, f, -2, -20, 30, -14, RGBA(70, 62, 40), 0.3);  // brass-coloured dust cover edge
    }
    block(g, f, -64, -32, -44, -24, RGBA(20, 21, 24));  // charging handle
    tick(g, f, -50, -38, -32, 3, RGBA(60, 62, 68));
    tick(g, f, 60, -26, -2, 1.5, RGBA(8, 9, 11, 180));  // handguard seam

    // ---- top rail ----
    block(g, f, -58, -32, 176, -26, RGBA(26, 27, 31), 0.4);
    for (int k = -54; k < 172; k += 8) {
        tick(g, f, k, -32, -26, 2, RGBA(80, 82, 90, 170));
    }

    // ---- handguard (M-LOK slots, rail, hand stop) ----
    block(g, f, 62, -24, 172, 20, RGBA(30, 32, 36), 0.2);
    for (int k = 0; k < 6; k++) {
        double s0 = 78 + k * 16;
        block(g, f, s0, 2, s0 + 11, 7, RGBA(6, 7, 8), 0.0);
        block(g, f, s0, 12, s0 + 11, 17, RGBA(6, 7, 8), 0.0);
    }
    block(g, f, 62, -24, 70, 22, RGBA(52, 54, 60), 0.2);
    tick(g, f, 96, 20, 30, 3, RGBA(18, 19, 22));  // angled hand stop

    // ---- gas block, front sight, barrel ----
    block(g, f, 172, -7, 204 - slide, 7, black);
    block(g, f, 172, -26, 182, -4, RGBA(20, 21, 24), 0.3);  // gas block
    {
        Vec2 a = f.at(176, -26), b = f.at(176, -42);
        g.setColor(RGBA(12, 13, 16));
        g.setStroke(3);
        g.drawLine(a.x, a.y, b.x, b.y);
        g.setColor(RGBA(200, 255, 200));
        Vec2 tip = f.at(176, -43);
        g.fillOval(tip.x - 2, tip.y - 2, 4, 4);
        g.setStroke(1);
    }

    // ---- red-dot optic ----
    {
        block(g, f, -12, -38, 36, -32, RGBA(14, 15, 18), 0.0);  // mount
        block(g, f, -16, -64, 40, -38, RGBA(20, 22, 26), 0.3);  // housing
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
    }

    // ---- suppressor can ----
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
        // Flash hider: slotted birdcage.
        block(g, f, 204 - slide, -9, 228 - slide, 9, RGBA(16, 17, 20), 0.25);
        for (int k = 0; k < 3; k++) {
            tick(g, f, 210 - slide + k * 7, -9, 9, 2, RGBA(0, 0, 0, 200));
        }
        Vec2 hole = f.at(228 - slide, 0);
        g.setColor(pal::Black);
        g.fillOval(hole.x - 4, hole.y - 4, 8, 8);
    }

    // ---- hands (on top of the gun) ----
    if (!throwing) {
        // Right hand: palm on the grip, fingers curled round its front, thumb up the side.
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
        // Support hand: wraps the handguard from below; thumb on the side.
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
    const double muzzleS = player.suppressor && fit == 0 ? canS0 + canLen : 228;
    Vec2 tip = f.at(muzzleS - slide, 0);
    if (muzzle > 0 && suppressedNow()) {
        g.setColor(RGBA(255, 190, 90, 90));
        g.fillOval(ii(tip.x) - 6, ii(tip.y) - 6, 12, 12);
    } else if (muzzle > 0) {
        g.setColor(RGBA(255, 170, 40, 150));
        g.fillOval(ii(tip.x) - 18, ii(tip.y) - 18, 36, 36);
        g.setColor(RGBA(255, 240, 190));
        g.fillOval(ii(tip.x) - 7, ii(tip.y) - 7, 14, 14);
        for (int k = 0; k < 4; k++) {
            double a = k * kPi / 2 + kPi / 4;
            g.setColor(RGBA(255, 210, 90, 170));
            g.setStroke(3, Cap::Round);
            g.drawLine(tip.x, tip.y, tip.x + std::cos(a) * 24, tip.y + std::sin(a) * 24);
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
        g.setColor(RGBA(24, 25, 29));
        g.fillPolygon(xs, ys, 4);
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
    Vec2 tip = f.at(192, -3);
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
