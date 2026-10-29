#include "ui/Menus.h"

#include <algorithm>
#include <cmath>

#include "core/Config.h"
#include "core/Random.h"
#include "gfx/Canvas.h"
#include "raylib.h"
#include "world/MapGenerator.h"

using namespace cfg;

namespace {

constexpr int kCardW = 204;
constexpr int kCardH = 300;
constexpr int kCardGap = 14;
constexpr int kCardY = 196;
constexpr int kButtonY = 524;
constexpr int kButtonW = 220;
constexpr int kButtonH = 48;

int cardX(int i, int count) {
    int total = count * kCardW + (count - 1) * kCardGap;
    return WIDTH / 2 - total / 2 + i * (kCardW + kCardGap);
}

void panel(Canvas& g, double x, double y, double w, double h, double r, int alpha = 160) {
    g.setColor(RGBA(6, 8, 10, alpha));
    g.fillRoundRect(x, y, w, h, r, r);
    g.setColor(RGBA(255, 255, 255, 14));
    g.fillRoundRect(x + 2, y + 2, w - 4, h * 0.4, r - 2, r - 2);
    g.setColor(RGBA(255, 255, 255, 52));
    g.setStroke(1);
    g.drawRoundRect(x, y, w, h, r, r);
}

void centered(Canvas& g, const std::string& s, double cx, double y) {
    g.drawString(s, cx - g.stringWidth(s) / 2.0, y);
}

RGBA zoneTint(ZoneType z) {
    switch (z) {
        case ZoneType::Interior: return RGBA(84, 86, 100);
        case ZoneType::Warehouse: return RGBA(98, 84, 56);
        case ZoneType::Street: return RGBA(46, 48, 54);
        case ZoneType::Courtyard: return RGBA(52, 80, 52);
        case ZoneType::Yard: return RGBA(80, 70, 52);
    }
    return RGBA(0, 0, 0);
}

void button(Canvas& g, double x, double y, const std::string& label, bool primary, bool hot) {
    RGBA fill = primary ? RGBA(255, 196, 60, hot ? 255 : 225) : RGBA(255, 255, 255, hot ? 60 : 30);
    g.setColor(fill);
    g.fillRoundRect(x, y, kButtonW, kButtonH, 24, 24);
    if (!primary) {
        g.setColor(RGBA(255, 255, 255, 90));
        g.drawRoundRect(x, y, kButtonW, kButtonH, 24, 24);
    }
    g.setFont(18, true);
    g.setColor(primary ? RGBA(20, 18, 12) : pal::White);
    centered(g, label, x + kButtonW / 2.0, y + 31);
}

} // namespace

// ============================================================
// MAIN MENU
// ============================================================

MainMenu::MainMenu() {
    cards_.push_back({"RANDOM", {"A different layout", "every deployment.", "Expect anything."}, {}});
    const char* const blurbs[MapGenerator::kLayoutCount][3] = {
        {"Walled base: parade", "ground, barracks, motor", "pools, long ring road."},
        {"Racked hall with long", "aisles, office annex and", "a container yard."},
        {"Corridor grid, offices,", "cubicle floors and an", "open-air atrium."},
        {"Brick streets, alleys,", "plazas, car parks and", "crossings."},
    };
    for (int i = 0; i < MapGenerator::kLayoutCount; i++) {
        Rng rng(1000 + i * 77);
        MapLayout layout = MapGenerator::generate(rng, i);
        cards_.push_back({layout.name, {blurbs[i][0], blurbs[i][1], blurbs[i][2]}, std::move(layout)});
    }
}

int MainMenu::cardAt(double mx, double my) const {
    for (int i = 0; i < static_cast<int>(cards_.size()); i++) {
        int x = cardX(i, static_cast<int>(cards_.size()));
        if (mx >= x && mx < x + kCardW && my >= kCardY && my < kCardY + kCardH) {
            return i;
        }
    }
    return -1;
}

bool MainMenu::overButton(double mx, double my, int which) const {
    double x = which == 0 ? WIDTH / 2.0 - kButtonW - 10 : WIDTH / 2.0 + 10;
    return mx >= x && mx < x + kButtonW && my >= kButtonY && my < kButtonY + kButtonH;
}

MenuAction MainMenu::update() {
    const int n = static_cast<int>(cards_.size());
    Vector2 m = GetMousePosition();
    hover_ = cardAt(m.x, m.y);
    hoverButton_ = overButton(m.x, m.y, 0) ? 0 : overButton(m.x, m.y, 1) ? 1 : -1;

    if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A)) {
        selected_ = (selected_ + n - 1) % n;
        return MenuAction::SelectionChanged;
    }
    if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D)) {
        selected_ = (selected_ + 1) % n;
        return MenuAction::SelectionChanged;
    }
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE)) {
        return MenuAction::Play;
    }
    if (IsKeyPressed(KEY_ESCAPE)) {
        return MenuAction::Quit;
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (hoverButton_ == 0) {
            return MenuAction::Play;
        }
        if (hoverButton_ == 1) {
            return MenuAction::Quit;
        }
        if (hover_ >= 0 && hover_ != selected_) {
            selected_ = hover_;
            return MenuAction::SelectionChanged;
        }
        if (hover_ >= 0) {
            return MenuAction::Play;  // click the selected card again to go
        }
    }
    return MenuAction::None;
}

void MainMenu::drawCard(Canvas& g, int i, double x, double y, double time) const {
    const Card& c = cards_[i];
    const bool sel = i == selected_;
    const bool hot = i == hover_;
    double lift = sel ? 8 : hot ? 4 : 0;
    y -= lift;

    if (sel) {
        double glow = 0.5 + 0.5 * std::sin(time * 3);
        g.setColor(RGBA(255, 196, 60, static_cast<int>(40 + 50 * glow)));
        g.fillRoundRect(x - 6, y - 6, kCardW + 12, kCardH + 12, 20, 20);
    }
    panel(g, x, y, kCardW, kCardH, 16, sel ? 200 : 165);
    if (sel) {
        g.setColor(RGBA(255, 196, 60));
        g.setStroke(2);
        g.drawRoundRect(x, y, kCardW, kCardH, 16, 16);
        g.setStroke(1);
    }

    g.setFont(18, true);
    g.setColor(sel ? RGBA(255, 214, 90) : pal::White);
    centered(g, c.name, x + kCardW / 2.0, y + 32);

    // Layout preview.
    const double px = x + 12;
    const double py = y + 46;
    const double pw = kCardW - 24;
    const double ph = pw * MAP_H / MAP_W;
    g.setColor(RGBA(10, 12, 14, 220));
    g.fillRoundRect(px - 2, py - 2, pw + 4, ph + 4, 8, 8);
    if (c.preview.walls.empty()) {
        g.setFont(64, true);
        g.setColor(RGBA(255, 255, 255, 120 + static_cast<int>(60 * std::sin(time * 2))));
        centered(g, "?", px + pw / 2, py + ph / 2 + 24);
    } else {
        const double sx = pw / MAP_W;
        const double sy = ph / MAP_H;
        g.setColor(zoneTint(c.preview.baseZone));
        g.fillRect(px, py, pw, ph);
        for (const Zone& z : c.preview.zones) {
            g.setColor(zoneTint(z.type));
            g.fillRect(px + z.r.x * sx, py + z.r.y * sy, z.r.width * sx, z.r.height * sy);
        }
        for (size_t k = 0; k < c.preview.walls.size(); k++) {
            const IRect& w = c.preview.walls[k];
            bool low = c.preview.wallHeight[k] < 0.99f;
            g.setColor(low ? RGBA(170, 150, 110) : RGBA(196, 196, 190));
            g.fillRect(px + w.x * sx, py + w.y * sy, std::max(1.0, w.width * sx), std::max(1.0, w.height * sy));
        }
        g.setColor(pal::DoorLight);
        for (const Door& d : c.preview.doors) {
            IRect r = d.rect();
            g.fillRect(px + r.x * sx, py + r.y * sy, std::max(1.5, r.width * sx), std::max(1.5, r.height * sy));
        }
        g.setColor(pal::Green);
        g.fillOval(px + c.preview.spawn.x * sx - 3, py + c.preview.spawn.y * sy - 3, 6, 6);
    }

    g.setFont(13, false);
    g.setColor(RGBA(255, 255, 255, 190));
    for (size_t k = 0; k < c.blurb.size(); k++) {
        centered(g, c.blurb[k], x + kCardW / 2.0, py + ph + 30 + k * 19);
    }
}

void MainMenu::draw(Canvas& g, double time) const {
    // Darken the live backdrop toward the bottom for legibility.
    g.fillVerticalGradient(0, 0, WIDTH, HEIGHT, RGBA(0, 0, 0, 90), RGBA(0, 0, 0, 200));

    g.setFont(60, true);
    g.setColor(RGBA(0, 0, 0, 120));
    centered(g, "FPS GAME", WIDTH / 2.0 + 3, 113);
    g.setColor(pal::White);
    centered(g, "FPS GAME", WIDTH / 2.0, 110);
    g.setFont(16, true);
    g.setColor(RGBA(255, 196, 60));
    centered(g, "STEALTH   /   SOUND   /   TACTICS", WIDTH / 2.0, 142);
    g.setFont(14, false);
    g.setColor(RGBA(255, 255, 255, 150));
    centered(g, "CHOOSE A MAP", WIDTH / 2.0, 178);

    for (int i = 0; i < static_cast<int>(cards_.size()); i++) {
        drawCard(g, i, cardX(i, static_cast<int>(cards_.size())), kCardY, time);
    }

    button(g, WIDTH / 2.0 - kButtonW - 10, kButtonY, "DEPLOY", true, hoverButton_ == 0);
    button(g, WIDTH / 2.0 + 10, kButtonY, "QUIT", false, hoverButton_ == 1);

    // Briefing / controls.
    const double bx = 60;
    const double by = 600;
    const double bw = WIDTH - 120;
    panel(g, bx, by, bw, 150, 14);
    g.setFont(14, true);
    g.setColor(RGBA(255, 196, 60));
    g.drawString("BRIEFING", bx + 20, by + 28);
    g.setFont(13, false);
    g.setColor(RGBA(255, 255, 255, 200));
    const char* const brief[4] = {
        "Every step, reload and shot makes noise (watch the dB meter).",
        "Walls and doors muffle it; enemies investigate what they hear.",
        "Seen = engaged: they radio squad mates, flank and set ambushes.",
        "Crouch behind waist-high cover. Pick locks instead of kicking.",
    };
    for (int k = 0; k < 4; k++) {
        g.drawString(brief[k], bx + 20, by + 54 + k * 22);
    }
    const char* const keys[8][2] = {
        {"WASD / MOUSE", "Move / look"}, {"SHIFT / C", "Sprint / crouch"}, {"LMB / RMB", "Fire / aim"},
        {"T", "Rifle suppressor"},       {"G", "Frag grenade"},           {"X (hold)", "Open / pick lock"},
        {"F", "Kick door"},              {"ESC", "Pause"},
    };
    for (int k = 0; k < 8; k++) {
        double kx = bx + bw * 0.55 + (k / 4) * bw * 0.22;
        double ky = by + 28 + (k % 4) * 26;
        g.setFont(13, true);
        g.setColor(pal::White);
        g.drawString(keys[k][0], kx, ky);
        g.setFont(13, false);
        g.setColor(RGBA(255, 255, 255, 160));
        g.drawString(keys[k][1], kx + 106, ky);
    }

    g.setFont(12, false);
    g.setColor(RGBA(255, 255, 255, 110));
    centered(g, "<- ->  choose map      ENTER  deploy      ESC  quit", WIDTH / 2.0, HEIGHT - 14);
}

// ============================================================
// PAUSE MENU
// ============================================================

namespace {

const char* const kPauseItems[4] = {"RESUME", "RESTART MAP", "MAIN MENU", "QUIT"};
constexpr int kPauseW = 300;
constexpr int kPauseItemY = 300;
constexpr int kPauseStep = 56;

} // namespace

int PauseMenu::itemAt(double mx, double my) const {
    double x = WIDTH / 2.0 - kButtonW / 2.0;
    for (int i = 0; i < 4; i++) {
        double y = kPauseItemY + i * kPauseStep;
        if (mx >= x && mx < x + kButtonW && my >= y && my < y + kButtonH) {
            return i;
        }
    }
    return -1;
}

MenuAction PauseMenu::update() {
    static const MenuAction kActions[4] = {MenuAction::Resume, MenuAction::Restart, MenuAction::MainMenu,
                                           MenuAction::Quit};
    Vector2 m = GetMousePosition();
    int at = itemAt(m.x, m.y);
    if (at >= 0) {
        hover_ = at;
    }
    if (IsKeyPressed(KEY_ESCAPE)) {
        hover_ = 0;
        return MenuAction::Resume;
    }
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) {
        hover_ = (hover_ + 3) % 4;
    }
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) {
        hover_ = (hover_ + 1) % 4;
    }
    if (IsKeyPressed(KEY_ENTER) || (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && at >= 0)) {
        int chosen = hover_;
        hover_ = 0;
        return kActions[chosen];
    }
    return MenuAction::None;
}

void PauseMenu::draw(Canvas& g, const std::string& mapName) const {
    g.setColor(RGBA(0, 0, 0, 150));
    g.fillRect(0, 0, WIDTH, HEIGHT);
    const double h = 4 * kPauseStep + 150;
    panel(g, WIDTH / 2.0 - kPauseW / 2.0, kPauseItemY - 110, kPauseW, h, 18, 200);
    g.setFont(32, true);
    g.setColor(pal::White);
    centered(g, "PAUSED", WIDTH / 2.0, kPauseItemY - 54);
    g.setFont(13, false);
    g.setColor(RGBA(255, 255, 255, 140));
    centered(g, "MAP: " + mapName, WIDTH / 2.0, kPauseItemY - 28);
    for (int i = 0; i < 4; i++) {
        button(g, WIDTH / 2.0 - kButtonW / 2.0, kPauseItemY + i * kPauseStep, kPauseItems[i], i == hover_,
               i == hover_);
    }
}
