#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "core/Hints.h"
#include "game/Game.h"
#include "gfx/Canvas.h"
#include "game/TiltScope.h"
#include "ui/Menus.h"

// The stage objective, the cleared / mission-complete banner, the marks on the last soldiers and the extraction
// marker, drawn. The stages themselves are run in GameStages.cpp.

using namespace cfg;

namespace {
constexpr int kObjectiveY = 78;   // the classic HUD: under the compass (10..44) and the alert meter (50..72)
} // namespace

void Game::drawObjective(Canvas& g) const {
    if (stages.empty()) {
        return;
    }
    const std::string text = objectiveText();
    g.setFont(13, true);
    const int w = g.stringWidth(text) + 30;
    g.setColor(RGBA(6, 8, 10, 170));
    // One line under the compass and the alert meter (they end at y 72), clear of both (#127).
    g.fillRoundRect(WIDTH / 2.0 - w / 2.0, kObjectiveY, w, 26, 13, 13);
    g.setColor(missionDone ? RGBA(120, 230, 140) : RGBA(255, 214, 90));
    g.drawString(text, WIDTH / 2.0 - g.stringWidth(text) / 2.0, kObjectiveY + 18);
}

// Classic renderer: a briefcase or a crate on the floor, with its prompt when in reach.
void Game::drawObjectiveProps(Canvas& g) const {
    if (curLevel != 0) {
        return;
    }
    const int near = objectiveInReach();
    for (size_t i = 0; i < objectives_.size(); i++) {
        const Objective& o = objectives_[i];
        int sx;
        double depth;
        if (o.done || o.carried || !worldToScreen(o.x, o.y, sx, depth) || occluded(sx, depth)) {
            continue;
        }
        const double r = std::max(4.0, std::min(46.0, 3000.0 * zoomK() / std::max(40.0, depth)));
        const int floorY = projectHeight(std::max(1.0, depth), 0).y;
        TiltScope tilt(g, *this, sx, floorY);
        if (!tilt.ok) {
            continue;
        }
        g.setColor(RGBA(0, 0, 0, 80));
        g.fillOval(sx - r * 1.1, floorY - r * 0.25, r * 2.2, std::max(2.0, r * 0.45));
        if (o.kind == static_cast<int>(objective::Kind::Data)) {
            // A section's laptop (#97): a dark base with its screen up, lit green.
            const double w = r * 1.3, h = r * 0.9;
            g.setColor(RGBA(36, 38, 42));
            g.fillRect(sx - w / 2, floorY - h * 0.2, w, h * 0.2);
            g.fillRect(sx - w / 2, floorY - h, w, h * 0.8);
            g.setColor(RGBA(90, 220, 130));
            g.fillRect(sx - w / 2 + w * 0.1, floorY - h * 0.9, w * 0.8, h * 0.6);
        } else if (o.primary) {
            // A section's radio relay (#97): a grey cabinet with a mast.
            const double w = r * 1.2, h = r * 1.8;
            g.setColor(RGBA(96, 100, 104));
            g.fillRect(sx - w / 2, floorY - h, w, h);
            g.fillRect(sx - std::max(1.0, r * 0.06), floorY - h * 2.2, std::max(2.0, r * 0.12), h * 1.2);
            g.setColor(RGBA(255, 60, 40));
            g.fillRect(sx - w / 2 + w * 0.15, floorY - h * 0.85, w * 0.2, std::max(1.0, h * 0.06));
        } else {
            const bool intel = o.kind == static_cast<int>(objective::Kind::Intel);
            const double w = intel ? r * 1.2 : r * 1.8, h = intel ? r * 0.7 : r * 1.1;
            g.setColor(intel ? RGBA(42, 44, 48) : RGBA(74, 90, 52));
            g.fillRect(sx - w / 2, floorY - h, w, h);
            g.setColor(RGBA(200, 160, 64));
            g.fillRect(sx - w / 2, floorY - h * 0.55, w, std::max(1.0, h * 0.14));
        }
        if (static_cast<int>(i) == near) {
            g.setFont(15, true);
            const std::string hint = objectiveHint(o, keyName(settings_.keys[settings::ACT_INTERACT]));
            const int hw = g.stringWidth(hint);
            const int y = std::max(70, std::min(HEIGHT - 190, static_cast<int>(floorY - r * 2.4 - 34)));
            g.setColor(RGBA(0, 0, 0, 150));
            g.fillRoundRect(sx - hw / 2 - 14, y, hw + 28, 28, 14, 14);
            g.setColor(RGBA(255, 214, 90));
            g.drawString(hint, sx - hw / 2, y + 19);
        }
    }
}

// The first-run tip (#94): a dark box high in the middle, "TIP" in amber, wrapped onto two lines when long.
void Game::drawHint(Canvas& g) const {
    if (hintNow_ < 0 || hintT_ <= 0 || player.health <= 0) {
        return;
    }
    const std::string text = hints::text(static_cast<hints::Hint>(hintNow_),
                                         [&](int action) { return keyName(settings_.keys[action]); });
    const double a = std::min({1.0, hintT_ / 0.6, (bal::HINT_TIME - hintT_) / 0.3 + 0.2});
    g.setFont(14, true);
    std::vector<std::string> lines{text};
    if (g.stringWidth(text) > WIDTH - 120) {
        size_t cut = text.rfind(' ', text.size() / 2);
        if (cut == std::string::npos) cut = text.find(' ');
        if (cut != std::string::npos) lines = {text.substr(0, cut), text.substr(cut + 1)};
    }
    int w = 0;
    for (const std::string& l : lines) w = std::max(w, g.stringWidth(l));
    const int h = 14 + 20 * static_cast<int>(lines.size());
    const int y = 186;   // under the insertion card (120..176) and the classic objective line
    g.setColor(RGBA(6, 8, 10, static_cast<int>(200 * a)));
    g.fillRoundRect(WIDTH / 2.0 - w / 2.0 - 18, y, w + 36, h, 10, 10);
    for (size_t i = 0; i < lines.size(); i++) {
        const std::string& l = lines[i];
        const int x = static_cast<int>(WIDTH / 2.0 - g.stringWidth(l) / 2.0);
        const int ly = y + 24 + 20 * static_cast<int>(i);
        if (i == 0 && l.rfind("TIP:", 0) == 0) {
            g.setColor(RGBA(255, 196, 70, static_cast<int>(255 * a)));
            g.drawString("TIP:", x, ly);
            g.setColor(RGBA(240, 240, 235, static_cast<int>(255 * a)));
            g.drawString(l.substr(4), x + g.stringWidth("TIP:"), ly);
        } else {
            g.setColor(RGBA(240, 240, 235, static_cast<int>(255 * a)));
            g.drawString(l, x, ly);
        }
    }
}

void Game::drawBanner(Canvas& g) const {
    if (levelPlayed_ && aliveTime < 4.0 && player.health > 0 && !missionDone) {
        const double alpha = std::clamp((4.0 - aliveTime) / 0.6, 0.0, 1.0);
        const std::string location = mapName + "  /  " + env::timeName(envResolved.time) + "  /  " + env::weatherName(envResolved.weather);
        const std::string objective = insertionObjective();
        g.setFont(18, true);
        const int titleWidth = g.stringWidth(location);
        g.setFont(14, true);
        const int objectiveWidth = g.stringWidth(objective);
        const int width = std::max(titleWidth, objectiveWidth) + 40;
        g.setColor(RGBA(8, 12, 15, int(205 * alpha)));
        g.fillRoundRect((WIDTH - width) / 2, 120, width, 56, 8, 8);
        g.setColor(RGBA(245, 211, 133, int(255 * alpha)));
        g.setFont(18, true);
        g.drawString(location, (WIDTH - titleWidth) / 2, 143);
        g.setFont(14, true);
        g.setColor(RGBA(240, 240, 235, int(255 * alpha)));
        g.drawString(objective, (WIDTH - objectiveWidth) / 2, 164);
    }
    if (bannerT <= 0) {
        return;
    }
    if (!settings_.classicHud()) {
        // What you would hear on the radio, as a plain subtitle low on the screen.
        const std::string& t = bannerRadio.empty() ? banner : bannerRadio;
        const double a = std::min(1.0, bannerT / 0.8);
        g.setFont(15, true);
        g.setColor(RGBA(0, 0, 0, static_cast<int>(150 * a)));
        g.drawString(t, WIDTH / 2.0 - g.stringWidth(t) / 2.0 + 1, HEIGHT - 129);
        g.setColor(RGBA(235, 235, 225, static_cast<int>(230 * a)));
        g.drawString(t, WIDTH / 2.0 - g.stringWidth(t) / 2.0, HEIGHT - 130);
        return;
    }
    {
        const double a = std::min(1.0, bannerT / 0.8);
        g.setFont(24, true);
        const int bw = g.stringWidth(banner) + 60;
        g.setColor(RGBA(6, 8, 10, static_cast<int>(190 * a)));
        g.fillRoundRect(WIDTH / 2.0 - bw / 2.0, 180, bw, 50, 14, 14);
        g.setColor(RGBA(120, 230, 140, static_cast<int>(255 * a)));
        g.drawString(banner, WIDTH / 2.0 - g.stringWidth(banner) / 2.0, 214);
    }
}

void Game::drawLastEnemies(Canvas& g) const {
    if (stages.empty() || missionDone || player.health <= 0) {
        return;
    }
    const int cur = currentStage();
    if (cur >= static_cast<int>(stages.size())) {
        return;
    }
    const int left = stageEnemiesLeft(cur);
    if (left <= 0 || left > 3) {
        return;
    }
    const Vec2 e = eye();
    const double pulse = 0.6 + 0.4 * std::sin(timeNow * 6.0);
    const std::vector<LastMark> marks = lastEnemyMarks(cur);
    for (const LastMark& enemy : marks) {
        const double dist = std::hypot(enemy.x - e.x, enemy.y - e.y);
        const double rel = normAng(std::atan2(enemy.y - e.y, enemy.x - e.x) - player.angle);
        const double half = viewFov() / 2;
        const RGBA red(255, 70, 60, static_cast<int>(120 + 135 * pulse));
        char txt[24];
        std::snprintf(txt, sizeof txt, "%d m%s", static_cast<int>(dist / 43.0), enemy.dz > 0 ? " UP" : enemy.dz < 0 ? " DOWN" : "");
        g.setFont(12, true);
        double mx = screenXOfAngle(rel), mtop = 0;
        bool onScreen = std::fabs(rel) < half;
        if (onScreen) {
            const double wallH = std::max(24.0, std::min(HEIGHT * 2.0, projScale() / std::max(1.0, dist * std::cos(rel))));
            mtop = cameraHorizon() + wallH * eyeFrac() - wallH * 0.52 * 1.15 - 22;
            onScreen = tiltXY(mx, mtop) && mx > -20 && mx < WIDTH + 20;
            lensXY(mx, mtop);   // looking steeply it may be out of the view: edge arrow
        }
        if (onScreen) {
            double x = mx;
            const double wallH = std::max(24.0, std::min(HEIGHT * 2.0, projScale() / std::max(1.0, dist * std::cos(rel))));
            (void)wallH;
            const double top = std::max(70.0, std::min(HEIGHT - 60.0, mtop));
            g.setColor(red);
            const double xs[3] = {x - 11, x + 11, x};
            const double ys[3] = {top - 4, top - 4, top + 14};
            g.fillPolygon(xs, ys, 3);
            g.setColor(RGBA(255, 255, 255, 220));
            g.drawString(txt, x - g.stringWidth(txt) / 2.0, top - 10);
        } else {
            const double side = rel > 0 ? 1 : -1;
            const double x = WIDTH / 2.0 + side * (WIDTH / 2.0 - 30);
            const double y = HEIGHT / 2.0;
            g.setColor(red);
            const double xs[3] = {x - side * 14, x + side * 8, x + side * 8};
            const double ys[3] = {y, y - 14, y + 14};
            g.fillPolygon(xs, ys, 3);
            g.setColor(RGBA(255, 255, 255, 220));
            g.drawString(txt, x - g.stringWidth(txt) / 2.0 - side * 4, y + 30);
        }
    }
}

// The under-door mirror: a progress bar while it slides under, and an amber diamond with the distance over each
// soldier it has marked (seen through the door and its walls), in both HUD modes. Off-screen marks get a side arrow.
void Game::drawMirror(Canvas& g) const {
    if (player.health <= 0 || (mirrorTags.empty() && mirrorProgress <= 0)) {
        return;
    }
    g.setFont(13, true);
    if (mirrorProgress > 0 && mirrorProgress < 1.0) {
        const int w = 120, x = WIDTH / 2 - w / 2, y = HEIGHT - 150;
        g.setColor(RGBA(0, 0, 0, 150));
        g.fillRect(x - 2, y - 2, w + 4, 10);
        g.setColor(RGBA(255, 190, 70, 230));
        g.fillRect(x, y, static_cast<int>(w * mirrorProgress), 6);
        g.setColor(RGBA(255, 255, 255, 220));
        g.drawString("MIRROR", WIDTH / 2.0 - g.stringWidth("MIRROR") / 2.0, y - 6);
    }
    const Vec2 e = eye();
    const double half = viewFov() / 2;
    for (const MirrorTag& tag : mirrorTags) {
        const double dist = std::hypot(tag.x - e.x, tag.y - e.y);
        const double rel = normAng(std::atan2(tag.y - e.y, tag.x - e.x) - player.angle);
        const int alpha = static_cast<int>(255 * std::min(1.0, tag.t / 1.0));   // fades over the last second
        char txt[24];
        std::snprintf(txt, sizeof txt, "%d m", static_cast<int>(dist / 43.0));
        double mx = screenXOfAngle(rel), my = HEIGHT / 2.0;
        bool onScreen = std::fabs(rel) < half;
        if (onScreen) {
            const double wallH = std::max(24.0, std::min(HEIGHT * 2.0, projScale() / std::max(1.0, dist * std::cos(rel))));
            my = cameraHorizon() + wallH * eyeFrac() - wallH * 0.3;
            onScreen = tiltXY(mx, my) && mx > -20 && mx < WIDTH + 20;
            lensXY(mx, my);
        }
        g.setColor(RGBA(255, 190, 70, alpha));
        if (onScreen) {
            const double top = std::max(70.0, std::min(HEIGHT - 60.0, my));
            const double xs[4] = {mx, mx + 9, mx, mx - 9};
            const double ys[4] = {top - 9, top, top + 9, top};
            g.fillPolygon(xs, ys, 4);
            g.setColor(RGBA(255, 255, 255, alpha));
            g.drawString(txt, mx - g.stringWidth(txt) / 2.0, top - 14);
        } else {
            const double side = rel > 0 ? 1 : -1;
            const double x = WIDTH / 2.0 + side * (WIDTH / 2.0 - 30), y = HEIGHT / 2.0;
            const double xs[3] = {x - side * 14, x + side * 8, x + side * 8};
            const double ys[3] = {y, y - 14, y + 14};
            g.fillPolygon(xs, ys, 3);
            g.setColor(RGBA(255, 255, 255, alpha));
            g.drawString(txt, x - g.stringWidth(txt) / 2.0 - side * 4, y + 30);
        }
    }
}

// Once every section is clear: a cyan beam standing at the extraction point (seen through walls), its distance,
// and an arrow at the screen edge when it is off to the side or behind you.
void Game::drawExtractionMarker(Canvas& g) const {
    if (stages.empty() || missionDone || player.health <= 0 || curLevel != 0
        || currentStage() < static_cast<int>(stages.size())) {
        return;
    }
    const Vec2 e = eye();
    const double dist = std::hypot(extraction.x - e.x, extraction.y - e.y);
    const double rel = normAng(std::atan2(extraction.y - e.y, extraction.x - e.x) - player.angle);
    const double half = viewFov() / 2;
    const double pulse = 0.6 + 0.4 * std::sin(timeNow * 4.0);
    const RGBA cyan(70, 220, 255, static_cast<int>(150 + 105 * pulse));
    char txt[32];
    std::snprintf(txt, sizeof txt, "EXTRACTION  %d m", static_cast<int>(dist / 43.0));
    g.setFont(13, true);
    if (std::fabs(rel) < half) {
        double x = screenXOfAngle(rel);
        const double wallH = std::max(24.0, std::min(HEIGHT * 2.0, projScale() / std::max(1.0, dist * std::cos(rel))));
        double base = cameraHorizon() + wallH * eyeFrac();
        double top = base - wallH * 2.5;
        double topX = x;
        if (!tiltXY(x, base) || !tiltXY(topX, top)) {
            return;
        }
        double baseX = x;
        lensXY(baseX, base);
        lensXY(topX, top);
        x = baseX;
        x = (x + topX) / 2;   // the beam is drawn upright, between where its foot and its top land
        top = std::max(130.0, std::min(base, top));
        const double bw = std::max(3.0, std::min(40.0, wallH * 0.22));
        g.setColor(RGBA(70, 220, 255, static_cast<int>(60 + 50 * pulse)));
        g.fillRect(x - bw / 2, top, bw, std::max(1.0, base - top));
        g.setColor(cyan);
        const double xs[4] = {x, x + 12, x, x - 12};
        const double ys[4] = {top - 26, top - 14, top - 2, top - 14};
        g.fillPolygon(xs, ys, 4);
        g.setColor(RGBA(255, 255, 255, 230));
        g.drawString(txt, x - g.stringWidth(txt) / 2.0, top - 34);
    } else {
        const double side = rel > 0 ? 1 : -1;
        const double x = WIDTH / 2.0 + side * (WIDTH / 2.0 - 30);
        const double y = HEIGHT / 2.0 - 60;
        g.setColor(cyan);
        const double xs[3] = {x - side * 14, x + side * 8, x + side * 8};
        const double ys[3] = {y, y - 14, y + 14};
        g.fillPolygon(xs, ys, 3);
        g.setColor(RGBA(255, 255, 255, 230));
        g.drawString(txt, x - g.stringWidth(txt) / 2.0 - side * 4 - side * 30, y + 30);
    }
}
