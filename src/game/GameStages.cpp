#include <algorithm>
#include <cmath>

#include "game/Game.h"
#include "game/TiltScope.h"
#include "gfx/Canvas.h"

using namespace cfg;

// ============================================================
// STAGES
// ============================================================
//
// The large maps are cut into three sections by walls with sealed gates. Each
// section has its own garrison. Clear it and the gate to the next one opens
// (and pays out); clear the last and go to the extraction point to finish.

int Game::stageAt(double x, double y) const {
    for (size_t i = 0; i < stages.size(); i++) {
        if (stages[i].area.contains(x, y)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// Soldiers still alive in a stage, wherever they are: on this floor, on another, or on the stairs.
int Game::stageEnemiesLeft(int stage) const {
    int n = 0;
    auto count = [&](const std::vector<Enemy>& list) {
        for (const Enemy& e : list) {
            n += !e.dead && e.stage == stage;
        }
    };
    count(enemies);
    for (const LevelData& l : levels) {
        count(l.enemies);
    }
    for (const Transit& t : transits) {
        n += !t.enemy.dead && t.enemy.stage == stage;
    }
    n += heliPending(stage);   // still aboard the reinforcement helicopter, or on its ropes
    return n;
}

int Game::currentStage() const {
    for (size_t i = 0; i < stages.size(); i++) {
        if (!stageDone[i]) {
            return static_cast<int>(i);
        }
    }
    return static_cast<int>(stages.size());
}

// Called once the ground floor is loaded: shut the gates, and find the extraction point.
void Game::setupStages(const MapLayout& layout) {
    stages = layout.stages;
    stageDone.assign(stages.size(), 0);
    stageStart.assign(stages.size(), 0);
    missionDone = false;
    bannerT = 0;
    banner.clear();
    for (const Stage& s : stages) {
        if (s.gate >= 0 && s.gate < static_cast<int>(doors.size())) {
            doors[static_cast<size_t>(s.gate)].locked = true;
            doors[static_cast<size_t>(s.gate)].sealed = true;
            doors[static_cast<size_t>(s.gate)].manual = true;
        }
    }
    extraction = layout.extraction;
    int cx, cy;
    if (!stages.empty() && nav.nearestWalkable(extraction.x, extraction.y, 12, cx, cy)) {
        extraction = nav.center(cx, cy);
    }
}

// A garrison in every section.
void Game::spawnStageEnemies() {
    enemies.clear();
    grenades.clear();
    itemDrops.clear();
    for (size_t i = 0; i < stages.size(); i++) {
        IRect a = stages[i].area;
        if (compound.width > 0) {
            // The first section reaches out over the field to the start; its garrison stays inside the wall.
            const int x0 = std::max(a.x, compound.x), y0 = std::max(a.y, compound.y);
            const int x1 = std::min(a.x + a.width, compound.x + compound.width), y1 = std::min(a.y + a.height, compound.y + compound.height);
            if (x1 > x0 && y1 > y0) {
                a = {x0, y0, x1 - x0, y1 - y0};
            }
        }
        const int count = std::max(4, std::min(7, static_cast<int>(static_cast<double>(a.width) * a.height / 1300000.0)));
        spawnEnemies(count, &a, static_cast<int>(i), true);
        stageStart[i] = count;
    }
}

void Game::completeStage(int stage) {
    stageDone[static_cast<size_t>(stage)] = 1;
    const Stage& s = stages[static_cast<size_t>(stage)];
    const int reward = 150 * (stage + 1);
    profile_.money += reward;
    requestProfileSave();
    if (s.gate >= 0) {
        // The gate may be on the ground floor while we are upstairs somewhere.
        Door& d = curLevel == 0 ? doors[static_cast<size_t>(s.gate)] : levels[0].doors[static_cast<size_t>(s.gate)];
        d.sealed = false;   // unsealed and unlocked, but it stays shut until the player opens it
        d.locked = false;
    }
    const bool last = currentStage() >= static_cast<int>(stages.size());
    banner = last ? "ALL CLEAR  -  FOLLOW THE CYAN MARKER TO THE EXTRACTION   +$" + std::to_string(reward)
                  : "STAGE CLEARED  -  OPEN THE GATE TO CONTINUE   +$" + std::to_string(reward);
    bannerRadio = last ? "RADIO: AREA CLEAR. EXTRACTION IS ON YOUR GPS." : "RADIO: SECTION CLEAR. THE GATE IS OPEN.";
    bannerT = 5.0;
    if (audio.valid(sfx.stageClear)) {
        playLocal(sfx.stageClear, 0.55);
    } else {
        audio.playTone(660, 120, 0.2);
        audio.playTone(880, 160, 0.2, 130);
        audio.playTone(1320, 220, 0.2, 280);
    }
}

void Game::updateStages(double dt) {
    if (stages.empty()) {
        return;
    }
    bannerT = std::max(0.0, bannerT - dt);
    for (size_t i = 0; i < stages.size(); i++) {
        if (!stageDone[i] && stageStart[i] > 0 && stageEnemiesLeft(static_cast<int>(i)) == 0) {
            completeStage(static_cast<int>(i));
        }
    }
    if (!missionDone && currentStage() >= static_cast<int>(stages.size()) && curLevel == 0
        && std::hypot(player.x - extraction.x, player.y - extraction.y) < 150 && player.health > 0) {
        missionDone = true;
        const int reward = 500;
        profile_.money += reward;
        requestProfileSave();
        banner = "MISSION COMPLETE   +$" + std::to_string(reward);
        bannerRadio = "RADIO: YOU'RE OUT. MISSION COMPLETE.";
        bannerT = 9.0;
        if (audio.valid(sfx.stageClear)) {
            playLocal(sfx.stageClear, 0.7, 1.12);   // the stage jingle, a little higher for the whole mission
        } else {
            audio.playTone(523, 160, 0.22);
            audio.playTone(659, 160, 0.22, 170);
            audio.playTone(784, 160, 0.22, 340);
            audio.playTone(1046, 320, 0.22, 510);
        }
    }
}

// Under the weather chip: where you are in the operation and what to do next, plus a banner on big moments.
std::string Game::objectiveText() const {
    if (stages.empty()) {
        return {};
    }
    const int cur = currentStage();
    std::string text;
    if (missionDone) {
        text = "MISSION COMPLETE";
    } else if (cur >= static_cast<int>(stages.size())) {
        const int d = static_cast<int>(std::hypot(player.x - extraction.x, player.y - extraction.y) / 43.0);
        text = curLevel == 0 ? "REACH THE EXTRACTION   " + std::to_string(d) + " m" : "GO BACK TO THE GROUND FLOOR, THEN TO THE EXTRACTION";
    } else {
        text = "STAGE " + std::to_string(cur + 1) + "/" + std::to_string(stages.size()) + "   " + stages[static_cast<size_t>(cur)].title
                + "   (" + std::to_string(stageEnemiesLeft(cur)) + " LEFT)";
    }
    return text;
}

void Game::drawObjective(Canvas& g) const {
    if (stages.empty()) {
        return;
    }
    const std::string text = objectiveText();
    g.setFont(13, true);
    const int w = g.stringWidth(text) + 30;
    g.setColor(RGBA(6, 8, 10, 170));
    g.fillRoundRect(WIDTH / 2.0 - w / 2.0, 96, w, 26, 13, 13);
    g.setColor(missionDone ? RGBA(120, 230, 140) : RGBA(255, 214, 90));
    g.drawString(text, WIDTH / 2.0 - g.stringWidth(text) / 2.0, 114);
}

void Game::drawBanner(Canvas& g) const {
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

// When three or fewer soldiers are left in the current section they are picked out with a pulsing
// marker and their distance, visible through walls; one off screen gets an arrow at the screen edge.
// The last soldiers of a section, wherever they are: this floor, another floor (or on the stairs between two), with
// which way they are from here.
std::vector<Game::LastMark> Game::lastEnemyMarks(int cur) const {
    std::vector<LastMark> marks;
    for (const Enemy& enemy : enemies) {
        if (!enemy.dead && enemy.stage == cur) {
            marks.push_back({enemy.x, enemy.y, 0});
        }
    }
    auto dzOf = [&](int li) {
        const int k = li >= 0 && li < static_cast<int>(levels.size()) ? levels[static_cast<size_t>(li)].kind : 0;
        return li == curLevel ? 0 : k > levelKind ? 1 : k < levelKind ? -1 : 0;
    };
    for (size_t li = 0; li < levels.size(); li++) {
        if (static_cast<int>(li) == curLevel) {
            continue;
        }
        for (const Enemy& enemy : levels[li].enemies) {
            if (!enemy.dead && enemy.stage == cur) {
                marks.push_back({enemy.x, enemy.y, dzOf(static_cast<int>(li))});
            }
        }
    }
    for (const Transit& t : transits) {
        if (!t.enemy.dead && t.enemy.stage == cur) {
            marks.push_back({t.arrive.x, t.arrive.y, dzOf(t.toLevel)});
        }
    }
    return marks;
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
