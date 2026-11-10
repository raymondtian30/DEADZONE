// Navigation without a minimap or compass strip (realistic UI system 5): a compass on the left wrist (K) that
// you raise to read, its card swinging and settling, luminous marks at night; and a handheld GPS (M, with the
// REALISTIC HUD) held up in front of you, the gun lowered, its screen showing the map around you, north up,
// your position, the gates and the extraction point, and the objective on its top line. It knows nothing of
// where the enemy is.
#include <algorithm>
#include <cmath>

#include "core/Cosmetics.h"
#include "game/Game.h"
#include "gfx/Canvas.h"

using namespace cfg;

namespace {

RGBA lit(RGBA c, double k, int a = 255) {
    return RGBA(static_cast<int>(c.r * k), static_cast<int>(c.g * k), static_cast<int>(c.b * k), a);
}

// The GPS map's ground colours: pale, like a printed topographic map on a transflective screen.
RGBA gpsZone(ZoneType z) {
    switch (z) {
        case ZoneType::Interior: return RGBA(184, 182, 176);
        case ZoneType::Warehouse: return RGBA(192, 180, 156);
        case ZoneType::Street: return RGBA(170, 172, 170);
        case ZoneType::Courtyard: return RGBA(176, 196, 160);
        case ZoneType::Yard: return RGBA(198, 188, 160);
        case ZoneType::Basement: return RGBA(176, 176, 178);
        case ZoneType::Field: return RGBA(184, 204, 162);
    }
    return RGBA(206, 214, 196);
}

double ease(double x) {
    x = std::max(0.0, std::min(1.0, x));
    return x * x * (3 - 2 * x);
}

} // namespace

void Game::toggleCompass() {
    if (player.health <= 0) {
        return;
    }
    compassUp = !compassUp;
}

void Game::updateNavigation(double dt) {
    const bool alive = player.health > 0;
    if (!alive) {
        ammoCheckT = -1;   // (updateGame stops before the check's own update once you are down)
    }
    const bool gpsWanted = showBigMap && !settings_.classicHud() && alive;
    // Using the gun puts both away.
    if (input.fireHeld || input.spaceHeld || input.aimHeld || aimLatched || player.reloading || throwT > 0
        || player.meleeT > 0 || !alive) {
        compassUp = false;
        if (!settings_.classicHud()) {
            showBigMap = false;
        }
    }
    auto approach = [dt](double v, bool up, double rate) { return std::max(0.0, std::min(1.0, v + (up ? dt : -dt) * rate)); };
    compassRaise = approach(compassRaise, compassUp && alive, 3.5);
    gpsRaise = approach(gpsRaise, gpsWanted, 3.0);

    // The card is a damped spring toward magnetic north under you (the view's heading): it overshoots a fast turn
    // and settles in about a second.
    const double heading = normAng(player.angle + kPi / 2);   // 0 facing north (up the map), +90 degrees east
    const double err = normAng(heading - needle);
    needleVel += (err * 38.0 - needleVel * 7.5) * dt;
    needle = normAng(needle + needleVel * dt);
}

// The left forearm comes up from the bottom left with a lensatic-style wrist compass strapped on.
void Game::drawWristCompass(Canvas& g) const {
    const double r01 = ease(compassRaise);
    if (r01 < 0.01 || thirdPerson) {
        return;
    }
    const cosmetics::UniformDef& u = cosmetics::uniform(profile_.uniform);
    const double k = std::max(0.18, std::min(1.0, 0.45 + 0.55 * lightAt(zoneAt(player.x, player.y)) * litFactor(player.x, player.y)));
    const bool dark = k < 0.45 || (nvgOn && profile_.nvg > 0);
    const double cx = 330, cy = HEIGHT - 170 + (1 - r01) * 360;
    // Sleeve and glove.
    g.setColor(lit(u.uniformDark, k));
    {
        const double xs[4] = {cx - 150, cx + 40, cx + 120, cx - 60};
        const double ys[4] = {HEIGHT + 60.0, cy + 30, cy + 110, HEIGHT + 120.0};
        g.fillPolygon(xs, ys, 4);
    }
    g.setColor(lit(RGBA(52, 54, 60), k));
    g.fillOval(cx + 40, cy - 70, 120, 90);   // the back of the gloved hand beyond the wrist
    // Strap.
    g.setColor(lit(RGBA(24, 24, 26), k));
    {
        const double xs[4] = {cx - 70, cx + 60, cx + 90, cx - 40};
        const double ys[4] = {cy - 10, cy - 60, cy + 10, cy + 60};
        g.fillPolygon(xs, ys, 4);
    }
    // Housing and bezel.
    const double R = 62;
    g.setColor(lit(RGBA(30, 32, 30), k));
    g.fillOval(cx - R - 8, cy - R - 8, (R + 8) * 2, (R + 8) * 2);
    g.setColor(lit(RGBA(70, 72, 66), k));
    g.setStroke(4);
    g.drawOval(cx - R - 6, cy - R - 6, (R + 6) * 2, (R + 6) * 2);
    g.setStroke(1);
    g.setColor(lit(RGBA(214, 210, 196), k));   // the card's face
    g.fillOval(cx - R, cy - R, R * 2, R * 2);
    // The card turns under the fixed lubber line: north on the card points to north in the world.
    const double rot = -needle;   // screen angle of the card's north, from straight up
    const RGBA ink = lit(RGBA(30, 30, 32), k);
    const RGBA glow(150, 255, 170, dark ? 220 : 0);   // luminous paint on the cardinal marks
    for (int deg = 0; deg < 360; deg += 10) {
        const double a = rot + deg * kPi / 180 - kPi / 2;
        const bool major = deg % 90 == 0, mid = deg % 30 == 0;
        const double r0 = R * (major ? 0.70 : mid ? 0.78 : 0.86), r1 = R * 0.96;
        g.setColor(ink);
        g.setStroke(major ? 3 : mid ? 2 : 1);
        g.drawLine(cx + std::cos(a) * r0, cy + std::sin(a) * r0, cx + std::cos(a) * r1, cy + std::sin(a) * r1);
    }
    g.setStroke(1);
    static const char* const kCard[4] = {"N", "E", "S", "W"};
    g.setFont(15, true);
    for (int i = 0; i < 4; i++) {
        const double a = rot + i * kPi / 2 - kPi / 2;
        const double lx = cx + std::cos(a) * R * 0.5, ly = cy + std::sin(a) * R * 0.5;
        g.setColor(i == 0 ? lit(RGBA(190, 30, 26), k) : ink);
        if (dark) {
            g.setColor(glow);
        }
        g.drawString(kCard[i], lx - g.stringWidth(kCard[i]) / 2.0, ly + 6);
    }
    // North arrow on the card.
    {
        const double a = rot - kPi / 2;
        const double tx = cx + std::cos(a) * R * 0.34, ty = cy + std::sin(a) * R * 0.34;
        const double bx = -std::sin(a) * 6, by = std::cos(a) * 6;
        const double xs[3] = {tx, cx + bx, cx - bx};
        const double ys[3] = {ty, cy + by, cy - by};
        g.setColor(dark ? glow : lit(RGBA(190, 30, 26), k));
        g.fillPolygon(xs, ys, 3);
    }
    // The fixed lubber line (where you are facing) and the glass's glint.
    g.setColor(dark ? RGBA(150, 255, 170, 230) : lit(RGBA(200, 40, 30), k));
    g.fillRect(cx - 1.5, cy - R - 10, 3, 18);
    g.setColor(RGBA(255, 255, 255, static_cast<int>(40 * k)));
    g.fillOval(cx - R * 0.7, cy - R * 0.8, R * 0.8, R * 0.45);
}

// A rugged handheld GPS held up in front of you: north-up map around your position, the objective on top.
void Game::drawGps(Canvas& g) const {
    const double r01 = ease(gpsRaise);
    if (r01 < 0.01 || thirdPerson) {
        return;
    }
    const double k = std::max(0.25, std::min(1.0, 0.45 + 0.55 * lightAt(zoneAt(player.x, player.y)) * litFactor(player.x, player.y)));
    const int bw = 420, bh = 520;
    const double bx = WIDTH / 2.0 - bw / 2.0 - 60, by = HEIGHT - bh * 0.78 * r01 - 50;
    // Hands round it.
    g.setColor(lit(RGBA(52, 54, 60), k));
    g.fillOval(bx - 60, by + bh * 0.45, 130, 170);
    g.fillOval(bx + bw - 70, by + bh * 0.45, 130, 170);
    // Body: rubber bumpers, a little lighter face.
    g.setColor(lit(RGBA(34, 36, 32), k));
    g.fillRoundRect(bx, by, bw, bh, 46, 46);
    g.setColor(lit(RGBA(58, 62, 54), k));
    g.fillRoundRect(bx + 12, by + 12, bw - 24, bh - 24, 36, 36);
    g.setColor(lit(RGBA(24, 25, 23), k));
    for (int i = 0; i < 3; i++) {
        g.fillOval(bx + bw / 2.0 - 70 + i * 55, by + bh - 90, 30, 30);   // buttons
    }
    // The screen (backlit: not darkened by the scene, only dimmed a little at night to spare your eyes).
    const int sx = static_cast<int>(bx + 40), sy = static_cast<int>(by + 46), sw = bw - 80, sh = 330;
    const double back = (nvgOn && profile_.nvg > 0) ? 0.5 : 0.85;
    g.setColor(lit(RGBA(206, 214, 196), back));
    g.fillRect(sx, sy, sw, sh);
    g.setClip(sx, sy, sw, sh);
    const double scale = 0.17;   // screen pixels per world unit: about 45 m across
    const double ox = sx + sw / 2.0 - player.x * scale, oy = sy + sh / 2.0 + 14 - player.y * scale;
    auto X = [&](double wx) { return ox + wx * scale; };
    auto Y = [&](double wy) { return oy + wy * scale; };
    for (const Zone& z : zones) {
        g.setColor(lit(gpsZone(z.type), back));
        g.fillRect(X(z.r.x), Y(z.r.y), z.r.width * scale, z.r.height * scale);
    }
    g.setColor(lit(RGBA(60, 64, 58), back));
    for (const IRect& w : walls) {
        g.fillRect(X(w.x), Y(w.y), std::max(1.5, w.width * scale), std::max(1.5, w.height * scale));
    }
    g.setColor(lit(RGBA(150, 110, 60), back));
    for (const Door& d : doors) {
        const IRect r = d.rect();
        g.fillRect(X(r.x), Y(r.y), std::max(2.0, r.width * scale), std::max(2.0, r.height * scale));
    }
    if (!stages.empty() && curLevel == 0) {
        for (const Stage& s : stages) {
            if (s.gate >= 0 && doors[static_cast<size_t>(s.gate)].sealed) {
                const IRect r = doors[static_cast<size_t>(s.gate)].rect();
                g.setColor(lit(RGBA(190, 40, 30), back));
                g.fillRect(X(r.x) - 2, Y(r.y) - 2, std::max(6.0, r.width * scale + 4), std::max(6.0, r.height * scale + 4));
            }
        }
        if (currentStage() >= static_cast<int>(stages.size())) {
            // The extraction waypoint; off the screen, an arrow at the edge toward it.
            double ex = X(extraction.x), ey = Y(extraction.y);
            const double mx = sx + sw / 2.0, my = sy + sh / 2.0 + 14;
            const double dx = ex - mx, dy = ey - my;
            const double lim = std::max(std::fabs(dx) / (sw / 2.0 - 12), std::fabs(dy) / (sh / 2.0 - 30));
            if (lim > 1) {
                ex = mx + dx / lim;
                ey = my + dy / lim;
            }
            g.setColor(lit(RGBA(30, 90, 170), back));
            g.fillOval(ex - 7, ey - 7, 14, 14);
        }
    }
    for (const Stair& st : stairs) {
        g.setColor(lit(st.up ? RGBA(160, 120, 30) : RGBA(40, 90, 150), back));
        g.fillRect(X(st.rect.x), Y(st.rect.y), std::max(4.0, st.rect.width * scale), std::max(4.0, st.rect.height * scale));
    }
    // You: an arrow the way you face.
    {
        const double px = sx + sw / 2.0, py = sy + sh / 2.0 + 14;
        const double c = std::cos(player.angle), s = std::sin(player.angle);
        const double xs[3] = {px + c * 13, px - c * 8 - s * 7, px - c * 8 + s * 7};
        const double ys[3] = {py + s * 13, py - s * 8 + c * 7, py - s * 8 - c * 7};
        g.setColor(lit(RGBA(20, 20, 20), back));
        g.fillPolygon(xs, ys, 3);
    }
    g.clearClip();
    // Status line and objective, in the device's own font.
    g.setColor(lit(RGBA(26, 30, 26), back));
    g.fillRect(sx, sy, sw, 26);
    g.setFont(12, true);
    g.setColor(lit(RGBA(206, 214, 196), back));
    std::string obj = objectiveText();
    if (obj.empty()) {
        obj = mapName;
    }
    // Too long: shorten the middle (the title), keep the end (the count or the distance).
    std::string tail;
    const size_t cut = obj.rfind("   ");
    if (cut != std::string::npos && cut > 0) {
        tail = obj.substr(cut);
        obj = obj.substr(0, cut);
    }
    bool shortened = false;
    while (obj.size() > 4 && g.stringWidth(obj + (shortened ? "..." : "") + tail) > sw - 16) {
        obj.pop_back();
        shortened = true;
    }
    obj += (shortened ? "..." : "") + tail;
    g.drawString(obj, sx + 8, sy + 18);
    g.setColor(lit(RGBA(40, 44, 40), back));
    g.setFont(11, true);
    g.drawString("N", sx + sw - 18, sy + 44);
    g.fillRect(sx + 10, sy + sh - 14, 43, 3);   // scale bar: about 6 m
    g.drawString("6 m", sx + 58, sy + sh - 9);
}
