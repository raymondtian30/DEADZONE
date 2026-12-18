#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "game/Game.h"
#include "gfx/Canvas.h"
#include "gfx/Model3D.h"
#include "core/Cosmetics.h"

// The wrist compass and the GPS, drawn. What they point at is worked out in GameNavigation.cpp.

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

// Held-item 3D (#23): the compass's arm and housing and the GPS's body are real geometry, lit like the gun in hand,
// placed by taking the old 2D layout back into the view at a depth, so the card and the map screen drawn on top
// still land on their faces. Metres, the camera at the origin looking along +z, y up.
struct ViewPlace {
    double f = cfg::focalPx(cfg::FOV);
    m3::V3 at(double sx, double sy, double z) const {
        return {(sx - WIDTH / 2.0) * z / f, (HEIGHT / 2.0 - sy) * z / f, z};
    }
    double size(double px, double z) const { return px * z / f; }
    m3::Camera cam() const { return m3::Camera{f, WIDTH / 2.0, HEIGHT / 2.0, 0.02}; }
};

double ease(double x) {
    x = std::max(0.0, std::min(1.0, x));
    return x * x * (3 - 2 * x);
}

} // namespace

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
    const double R = 62;
    {
        // The forearm in its sleeve from the lower left, the gloved hand beyond the wrist, the strap and the
        // housing with its bezel, its face toward you at the depth the card is drawn for.
        const ViewPlace vp;
        const double Z = 0.42, rm = vp.size(R, Z);
        m3::Model m;
        const m3::V3 elbow = vp.at(cx - 300, cy + 330, Z + 0.16), wrist = vp.at(cx - 10, cy + 20, Z + 0.025);
        m.cylinder(elbow, wrist, rm * 1.45, rm * 1.15, 16, u.uniformDark);                             // sleeve
        const m3::V3 along = wrist - elbow;
        const double alen = std::max(1e-6, std::sqrt(along.x * along.x + along.y * along.y + along.z * along.z));
        const m3::V3 dir{along.x / alen, along.y / alen, along.z / alen};
        const m3::V3 cuff{wrist.x + dir.x * rm * 0.3, wrist.y + dir.y * rm * 0.3, wrist.z + dir.z * rm * 0.3};
        m.cylinder(wrist, cuff, rm * 1.0, rm * 0.95, 14, RGBA(52, 54, 60));                            // glove cuff
        // The back of the gloved hand, on past the wrist along the forearm.
        const m3::V3 hand{wrist.x + dir.x * rm * 1.7, wrist.y + dir.y * rm * 1.7, wrist.z + dir.z * rm * 1.7 + 0.01};
        m.ellipsoid(hand, {rm * 0.85, rm * 0.62, rm * 0.42}, 14, 9, RGBA(52, 54, 60));
        const m3::V3 s0{wrist.x - dir.x * rm * 0.9, wrist.y - dir.y * rm * 0.9, wrist.z - dir.z * rm * 0.9};
        const m3::V3 s1{wrist.x - dir.x * rm * 0.45, wrist.y - dir.y * rm * 0.45, wrist.z - dir.z * rm * 0.45};
        m.cylinder(s0, s1, rm * 1.2, rm * 1.18, 16, RGBA(24, 24, 26));                                  // strap
        const m3::V3 face = vp.at(cx, cy, Z);
        m.cylinder({face.x, face.y, Z + 0.016}, {face.x, face.y, Z + 0.001}, rm * 1.13, rm * 1.13, 28, RGBA(30, 32, 30));   // housing
        m.cylinder({face.x, face.y, Z + 0.004}, {face.x, face.y, Z - 0.002}, rm * 1.12, rm * 1.06, 28, RGBA(70, 72, 66));   // bezel
        drawHeldModel(g, m, m3::Xform{}, vp.cam(), heldLightM3(heldLight()));
    }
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
    (void)k;
    {
        // The rugged body (rubber bumper, a lighter face plate, three buttons) and the gloved hands round it, in
        // 3D (#23). Its face is square to you at the depth the map screen below is drawn for.
        const ViewPlace vp;
        const double Z = 0.36, d = vp.size(1, Z);   // metres per screen pixel at that depth
        const m3::V3 tl = vp.at(bx, by, Z), br = vp.at(bx + bw, by + bh, Z);
        m3::Model m;
        m.bevelBox({tl.x, br.y, Z + 0.004}, {br.x, tl.y, Z + 0.032}, 0.006, RGBA(34, 36, 32));                    // bumper
        m.bevelBox({tl.x + 12 * d, br.y + 12 * d, Z + 0.001}, {br.x - 12 * d, tl.y - 12 * d, Z + 0.006}, 0.003,
                   RGBA(58, 62, 54));                                                                              // face plate
        for (int i = 0; i < 3; i++) {
            const m3::V3 c = vp.at(bx + bw / 2.0 - 55 + i * 55, by + bh - 75, Z);
            m.cylinder({c.x, c.y, Z + 0.002}, {c.x, c.y, Z - 0.002}, 15 * d, 13 * d, 14, RGBA(24, 25, 23));     // buttons
        }
        for (double side : {-1.0, 1.0}) {
            // A gloved hand round each side, its fingers over the bumper's edge (in front of it, not behind).
            const double hx = side < 0 ? bx + 14 : bx + bw - 14;
            m.ellipsoid(vp.at(hx, by + bh * 0.66, Z - 0.006), {48 * d, 82 * d, 0.022}, 14, 9, RGBA(52, 54, 60));
        }
        drawHeldModel(g, m, m3::Xform{}, vp.cam(), heldLightM3(heldLight()));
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
    g.setColor(lit(RGBA(214, 120, 30), back));   // barricaded doors: orange, wider than a plain door
    for (const Door& d : doors) {
        if (d.barricaded && !d.broken && !d.sealed) {
            const IRect r = d.rect();
            g.fillRect(X(r.x) - 1, Y(r.y) - 1, std::max(4.0, r.width * scale + 2), std::max(4.0, r.height * scale + 2));
        }
    }
    if (!stages.empty() && curLevel == 0) {
        for (const Stage& s : stages) {
            if (s.gate >= 0 && doors[static_cast<size_t>(s.gate)].sealed) {
                const IRect r = doors[static_cast<size_t>(s.gate)].rect();
                g.setColor(lit(RGBA(190, 40, 30), back));
                g.fillRect(X(r.x) - 2, Y(r.y) - 2, std::max(6.0, r.width * scale + 4), std::max(6.0, r.height * scale + 4));
            }
        }
        for (const Objective& o : objectives_) {
            if (!o.done && !o.carried) {
                g.setColor(lit(RGBA(200, 150, 20), back));
                g.fillOval(X(o.x) - 5, Y(o.y) - 5, 10, 10);
            }
        }
        // The current section's officer (#97), where the intel puts him: a red ring.
        const int cur = currentStage();
        if (cur < static_cast<int>(stages.size())) {
            for (const Enemy& e : enemies) {
                if (e.hvt && !e.dead && e.stage == cur) {
                    g.setColor(lit(RGBA(200, 40, 30), back));
                    g.drawOval(X(e.x) - 7, Y(e.y) - 7, 14, 14);
                    g.drawOval(X(e.x) - 6, Y(e.y) - 6, 12, 12);
                }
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
    const size_t cut = obj.find("   |   OPTIONAL") != std::string::npos ? obj.find("   |   OPTIONAL") : obj.rfind("   ");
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
