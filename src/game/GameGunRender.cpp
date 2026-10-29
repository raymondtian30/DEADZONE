#include <algorithm>
#include <cmath>

#include "game/Game.h"
#include "gfx/Canvas.h"

using namespace cfg;

namespace {

// Java's (int) cast: viewmodel geometry snaps to whole pixels.
inline double ii(double v) { return static_cast<double>(static_cast<int>(v)); }

// Quad along the bore axis (dx, dy) with half-widths w0 at s0 and w1 at s1
// measured along the normal (nx, ny).
void gunQuad(Canvas& g, double px, double py, double dx, double dy, double nx, double ny,
             double s0, double w0, double s1, double w1, RGBA c) {
    const double xs[4] = {ii(px + dx * s0 + nx * w0), ii(px + dx * s0 - nx * w0),
                          ii(px + dx * s1 - nx * w1), ii(px + dx * s1 + nx * w1)};
    const double ys[4] = {ii(py + dy * s0 + ny * w0), ii(py + dy * s0 - ny * w0),
                          ii(py + dy * s1 - ny * w1), ii(py + dy * s1 + ny * w1)};
    g.setColor(c);
    g.fillPolygon(xs, ys, 4);
}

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
        g.setColor(RGBA(34, 40, 36));
        g.fillPolygon(xs, ys, 4);
    }
    {
        const double xs[4] = {ii(x + ox * w0), ii(x - ox * w0),
                              ii(x + vx * 40 - ox * (w0 + 3)), ii(x + vx * 40 + ox * (w0 + 3))};
        const double ys[4] = {ii(y + oy * w0), ii(y - oy * w0),
                              ii(y + vy * 40 - oy * (w0 + 3)), ii(y + vy * 40 + oy * (w0 + 3))};
        g.setColor(RGBA(52, 60, 54));
        g.fillPolygon(xs, ys, 4);
    }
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
// PLAYER GUN
// ============================================================

Vec2 Game::gunRearPivot() const {
    double amp = 1 - ads01 * 0.85;
    double sx = (bobX + swayX) * amp;
    double sy = (bobY + swayY) * amp;
    double rx = WIDTH - 200 + sx;
    double ry = HEIGHT - 75 + sy + recoil * 1.4 + reloadDip() * 120 + player.crouchAmount * 35;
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
    const double px = rear.x, py = rear.y, nx = dy, ny = -dx;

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
    g.translate(wob * nx, std::fabs(wob) * 0.5);
    // Scale about the rear pivot so the drawn muzzle reaches the tracer
    // spawn point; the model is authored 226 long.
    double gunK = (300 - ads01 * 90) / 226.0;
    g.translate(px, py);
    g.scale(gunK, gunK);
    g.translate(-px, -py);
    double slide = slideKick * 10;

    // Point on the gun: s along the bore, n across it.
    auto at = [&](double s, double n) { return Vec2{ii(px + dx * s + nx * n), ii(py + dy * s + ny * n)}; };

    // Stock + buffer tube.
    gunQuad(g, px, py, dx, dy, nx, ny, -118, 34, -52, 30, RGBA(20, 23, 26));
    gunQuad(g, px, py, dx, dy, nx, ny, -110, 24, -58, 21, RGBA(52, 57, 62));
    gunQuad(g, px, py, dx, dy, nx, ny, -128, 36, -112, 36, RGBA(12, 13, 15));
    // Receiver with top rail.
    gunQuad(g, px, py, dx, dy, nx, ny, -58, 30, 62, 22, RGBA(33, 34, 39));
    g.setColor(RGBA(74, 75, 84));
    {
        Vec2 a = at(-58, -30), b = at(62, -30);
        g.drawLine(a.x, a.y, b.x, b.y);
    }
    g.setColor(RGBA(92, 95, 98));
    for (int s = -48; s < 52; s += 10) {
        Vec2 a = at(s, -30), b = at(s + 5, -30);
        g.drawLine(a.x, a.y, b.x, b.y);
    }
    // Rear sight with a tritium dot, red-dot optic.
    Vec2 rearSight = at(-30, -30);
    g.setColor(RGBA(16, 17, 20));
    g.fillOval(rearSight.x - 5, rearSight.y - 12, 10, 12);
    g.setColor(RGBA(170, 255, 170));
    g.fillOval(rearSight.x - 2, rearSight.y - 8, 4, 4);
    Vec2 optic = at(-2, -34);
    g.setColor(RGBA(12, 14, 16));
    g.fillOval(optic.x - 13, optic.y - 11, 26, 18);
    g.setColor(RGBA(255, 60, 60));
    g.fillOval(optic.x - 2, optic.y - 4, 4, 4);

    // Pistol grip + firing hand.
    double gripBx = px + dx * -40, gripBy = py + dy * -40;
    {
        const double xs[4] = {ii(gripBx + nx * 18), ii(gripBx - nx * 6),
                              ii(gripBx + dx * 26 - nx * 16), ii(gripBx + dx * 26 + nx * 8)};
        const double ys[4] = {ii(gripBy + ny * 18), ii(gripBy - ny * 6),
                              ii(gripBy + dy * 26 - ny * 16), ii(gripBy + dy * 26 + ny * 8)};
        g.setColor(RGBA(26, 27, 31));
        g.fillPolygon(xs, ys, 4);
    }
    sleeve(g, gripBx + 2, gripBy + 20, 0.38, 0.93, 300, 24, 38);
    g.setColor(RGBA(205, 165, 125));
    g.fillOval(ii(gripBx) - 20, ii(gripBy) + 2, 42, 32);

    // Magazine; the lighter window shows the remaining rounds.
    double magBx = px + dx * 8 + nx * 24, magBy = py + dy * 8 + ny * 24;
    double magDx = dx * 0.35 + nx * 0.94, magDy = dy * 0.35 + ny * 0.94;
    gunQuad(g, magBx, magBy, magDx, magDy, -magDy, magDx, 0, 15, 62, 12, RGBA(21, 22, 25));
    int magFill = static_cast<int>(54 * player.mag / static_cast<double>(std::max(1, player.magSize)));
    gunQuad(g, magBx, magBy, magDx, magDy, -magDy, magDx, 62 - magFill, 9, 58, 9, RGBA(52, 56, 61));

    // Handguard with vents + support hand.
    gunQuad(g, px, py, dx, dy, nx, ny, 62, 22, 168, 15, RGBA(26, 27, 31));
    g.setColor(RGBA(70, 71, 78));
    {
        Vec2 a = at(62, -22), b = at(168, -22);
        g.drawLine(a.x, a.y, b.x, b.y);
    }
    g.setColor(RGBA(10, 11, 13));
    for (int s = 76; s < 160; s += 14) {
        g.fillOval(ii(px + dx * s) - 4, ii(py + dy * s) - 2, 8, 10);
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
    const double canS0 = 190 + canOff * 140;
    const double canLen = 76;

    // Barrel, front sight, muzzle device.
    gunQuad(g, px, py, dx, dy, nx, ny, 168, 8, 196 - slide, 7, RGBA(24, 25, 29));
    Vec2 frontSight = at(176, -8);
    g.setColor(RGBA(12, 13, 16));
    g.fillOval(frontSight.x - 5, frontSight.y - 13, 10, 14);
    g.setColor(RGBA(190, 255, 190));
    g.fillOval(frontSight.x - 2, frontSight.y - 11, 4, 8);
    gunQuad(g, px, py, dx, dy, nx, ny, 196 - slide, 11, 226 - slide, 9, RGBA(13, 14, 17));
    g.setColor(pal::Black);
    g.fillOval(ii(px + dx * (196 - slide)) - 5, ii(py + dy * (196 - slide)) - 5, 10, 10);

    // Suppressor can with knurled bands; the bands roll while it twists.
    if (canOff < 0.999) {
        double s0 = canS0 - slide;
        gunQuad(g, px, py, dx, dy, nx, ny, s0, 14, s0 + canLen, 14, RGBA(30, 31, 35));
        gunQuad(g, px, py, dx, dy, nx, ny, s0 + canLen - 4, 14, s0 + canLen, 12, RGBA(14, 15, 17));
        g.setColor(RGBA(58, 60, 66));
        double twist = fit * 60;
        for (double k = 0; k < canLen - 8; k += 12) {
            double s = s0 + 6 + std::fmod(k + twist, canLen - 12);
            Vec2 a = at(s, -14), b = at(s, 14);
            g.drawLine(a.x, a.y, b.x, b.y);
        }
        g.setColor(RGBA(90, 92, 98));
        Vec2 hl0 = at(s0 + 4, -10), hl1 = at(s0 + canLen - 6, -10);
        g.drawLine(hl0.x, hl0.y, hl1.x, hl1.y);
    }

    // Support hand: on the handguard, or on the can while it is worked.
    double handBlend = std::min(1.0, env * 1.7);
    double handS = 104 + (canS0 + canLen * 0.5 - 104) * handBlend;
    Vec2 support = {px + dx * handS + nx * (20 - 6 * handBlend), py + dy * handS + ny * (20 - 6 * handBlend)};
    sleeve(g, support.x, support.y, 0.22, 0.975, 300, 22, 36);
    g.setColor(RGBA(205, 165, 125));
    g.fillOval(ii(support.x) - 22, ii(support.y) - 14, 46, 30);

    const double muzzleS = player.suppressor && fit == 0 ? canS0 + canLen : 226;
    double tipX = px + dx * (muzzleS - slide), tipY = py + dy * (muzzleS - slide);
    if (muzzle > 0 && suppressedNow()) {
        g.setColor(RGBA(255, 190, 90, 90));
        g.fillOval(ii(tipX) - 6, ii(tipY) - 6, 12, 12);
    } else if (muzzle > 0) {
        g.setColor(RGBA(255, 170, 40, 150));
        g.fillOval(ii(tipX) - 15, ii(tipY) - 15, 30, 30);
        g.setColor(RGBA(255, 240, 190));
        g.fillOval(ii(tipX) - 6, ii(tipY) - 6, 12, 12);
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
    double ry = HEIGHT - 120 + sy + recoil * 1.2 + reloadDip() * 90 + player.crouchAmount * 25;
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
    const double nx = dy, ny = -dx;

    const Affine old = g.getTransform();
    g.setStroke(1);
    g.translate(rx, ry);
    g.scale(1.25, 1.25);
    g.translate(-rx, -ry);
    double sk = slideKick * 10;

    auto at = [&](double s, double n) { return Vec2{ii(rx + dx * s + nx * n), ii(ry + dy * s + ny * n)}; };

    // Forearm + hand wrapped round the grip (drawn first, under the gun).
    double gdx = -0.22 * dx + 0.975 * nx, gdy = -0.22 * dy + 0.975 * ny;
    double gl = std::hypot(gdx, gdy);
    gdx /= gl;
    gdy /= gl;
    double gnx = gdy, gny = -gdx;
    double gripX = rx + dx * 8 + nx * 22, gripY = ry + dy * 8 + ny * 22;
    sleeve(g, gripX + gdx * 70, gripY + gdy * 70, 0.3, 0.95, 260, 24, 36);

    // Grip (angled back) and frame under the slide.
    gunQuad(g, gripX, gripY, gdx, gdy, gnx, gny, 0, 17, 92, 14, RGBA(24, 25, 29));
    g.setColor(RGBA(40, 41, 47));
    g.drawLine(ii(gripX + gnx * 16), ii(gripY + gny * 16),
               ii(gripX + gdx * 92 + gnx * 13), ii(gripY + gdy * 92 + gny * 13));
    gunQuad(g, rx + nx * 21, ry + ny * 21, dx, dy, nx, ny, -10, 9, 125, 8, RGBA(26, 27, 32));

    // Trigger guard + trigger.
    g.setColor(RGBA(16, 17, 20));
    {
        Vec2 a = at(70, 28), b = at(105, 28), c = at(118, 20);
        g.drawLine(a.x, a.y, b.x, b.y);
        g.drawLine(b.x, b.y, c.x, c.y);
    }
    g.setColor(RGBA(60, 62, 70));
    {
        Vec2 t = at(88, 22);
        g.fillOval(t.x - 2, t.y - 2, 5, 5);
    }

    // Barrel stub, then slide (kicks back on recoil).
    gunQuad(g, rx, ry, dx, dy, nx, ny, 150, 8, 190, 7, RGBA(14, 15, 18));
    gunQuad(g, rx, ry, dx, dy, nx, ny, -30 - sk, 20, 168 - sk, 15, RGBA(34, 35, 41));
    g.setColor(RGBA(88, 90, 99));
    {
        Vec2 a = at(-30 - sk, -20), b = at(168 - sk, -15);
        g.drawLine(a.x, a.y, b.x, b.y);
    }
    // Rear serrations.
    g.setColor(RGBA(16, 17, 20));
    for (int s = -22; s < 4; s += 6) {
        Vec2 a = at(s - sk, -17), b = at(s - sk, 17);
        g.drawLine(a.x, a.y, b.x, b.y);
    }
    // Ejection port.
    {
        Vec2 p0 = at(50 - sk, -14), p1 = at(50 - sk, -4), p2 = at(86 - sk, -4), p3 = at(86 - sk, -14);
        const double xs[4] = {p0.x, p1.x, p2.x, p3.x};
        const double ys[4] = {p0.y, p1.y, p2.y, p3.y};
        g.setColor(RGBA(12, 13, 16));
        g.fillPolygon(xs, ys, 4);
    }
    // Sights (rear notch + front post with green dot).
    g.setColor(RGBA(12, 13, 16));
    {
        Vec2 r = at(-24 - sk, -22), f = at(160 - sk, -19);
        g.fillOval(r.x - 4, r.y - 4, 8, 8);
        g.fillOval(f.x - 3, f.y - 3, 6, 6);
        g.setColor(RGBA(180, 255, 170));
        g.fillOval(f.x - 1, f.y - 1, 3, 3);
    }

    // Hand over the grip.
    g.setColor(RGBA(205, 165, 125));
    g.fillOval(ii(gripX + gdx * 30 + gnx * -4) - 22, ii(gripY + gdy * 30 + gny * -4) - 16, 44, 34);
    g.setColor(RGBA(178, 140, 104));
    g.fillOval(ii(gripX + gdx * 18 + gnx * -14) - 10, ii(gripY + gdy * 18 + gny * -14) - 8, 20, 14);

    double mx = rx + dx * 190, my = ry + dy * 190;
    g.setColor(pal::Black);
    g.fillOval(ii(mx) - 4, ii(my) - 4, 8, 8);
    if (muzzle > 0) {
        g.setColor(RGBA(255, 190, 80, 150));
        g.fillOval(ii(mx) - 11, ii(my) - 11, 22, 22);
        g.setColor(pal::TracerCore);
        g.fillOval(ii(mx) - 4, ii(my) - 4, 8, 8);
    }
    g.setTransform(old);

    if (shellT < 0.8) {
        double f = 1.0 - shellT / 0.8;
        g.setColor(RGBA(220, 170, 60, static_cast<int>(255 * f)));
        g.fillOval(ii(shellX), ii(shellY), 7, 7);
    }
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
