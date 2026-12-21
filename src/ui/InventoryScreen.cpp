#include "ui/InventoryScreen.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/Config.h"
#include "game/Game.h"
#include "core/Settings.h"
#include "gfx/Canvas.h"
#include "ui/MenuInput.h"
#include "ui/Menus.h"
#ifdef DEADZONE_METAL_CANVAS
using namespace menuInput;
#endif

namespace {

using cfg::HEIGHT;
using cfg::WIDTH;
using inv::Bag;
using inv::Kind;
using inv::Ref;
using Rect = InventoryScreen::Rect;

// Two columns (primary, secondary) of magazines and ammo boxes; under them the bag's utilities on the left and the
// belt and medkits on the right; the drop zone and the control legend at the foot. Every section is as tall as the
// rows it needs, and the panel is as tall as its sections, centred on the paused view.
constexpr double kPanelX = 130, kPanelW = WIDTH - 260;
constexpr double kColX[2] = {kPanelX + 30, kPanelX + kPanelW / 2 + 15};
constexpr double kColW = kPanelW / 2 - 45;
constexpr double kMagW = 46, kMagH = 72, kMagGap = 6;
constexpr int kMagPerRow = static_cast<int>((kColW + kMagGap) / (kMagW + kMagGap));
constexpr int kMagRows = 3;
constexpr double kBoxW = 64, kBoxH = 60, kBoxGap = 8;
constexpr int kBoxPerRow = static_cast<int>((kColW + kBoxGap) / (kBoxW + kBoxGap));
constexpr int kBoxRows = 2;
constexpr double kUtilTile = 50, kUtilGap = 6;
constexpr int kUtilPerRow = static_cast<int>((kColW + kUtilGap) / (kUtilTile + kUtilGap));
constexpr int kUtilRows = 2;
constexpr double kBeltTile = 64, kBeltGap = 10;
constexpr double kMedX = kColX[1] + bal::UTIL_EQUIP_SLOTS * (kBeltTile + kBeltGap) + 16;
constexpr double kMedTile = 50, kMedGap = 6;
constexpr int kMedPerRow = static_cast<int>((kColX[1] + kColW - kMedX + kMedGap) / (kMedTile + kMedGap));
constexpr int kMedRows = 2;
constexpr double kEmptyH = 18;      // a section with nothing in it: one short "NONE" line
constexpr double kSectionGap = 30;  // from the end of one section's tiles to the next section's tiles (its label sits between)
constexpr double kDropW = 220, kDropH = 60, kFootH = 78;

struct Layout {
    double y = 0, h = 0;               // the panel
    double magY[2] = {0, 0}, boxY[2] = {0, 0};
    double lowY = 0;                   // the utilities, belt and medkits
    double utilH = 0;
    double footY = 0;                  // drop zone, notice and legend
};

double sectionH(int n, int perRow, double tileH, double gap, int maxRows) {
    if (n <= 0) return kEmptyH;
    const int rows = std::min(maxRows, (n + perRow - 1) / perRow);
    return rows * tileH + (rows - 1) * gap;
}

Layout layoutFor(const Bag& b) {
    Layout L;
    double colEnd = 0;
    for (int s = 0; s < 2; s++) {
        L.magY[s] = 116;
        L.boxY[s] = L.magY[s] + sectionH(static_cast<int>(b.s[s].mags.size()), kMagPerRow, kMagH, kMagGap, kMagRows) + kSectionGap;
        colEnd = std::max(colEnd, L.boxY[s] + sectionH(b.s[s].boxes, kBoxPerRow, kBoxH, kBoxGap, kBoxRows));
    }
    L.lowY = colEnd + kSectionGap;
    L.utilH = sectionH(inv::utilInBag(b), kUtilPerRow, kUtilTile, kUtilGap, kUtilRows);
    const double medH = sectionH(b.medkits, kMedPerRow, kMedTile, kMedGap, kMedRows);
    L.footY = L.lowY + std::max({L.utilH, kBeltTile, medH}) + 22;
    L.h = L.footY + kFootH;
    L.y = std::max(16.0, (HEIGHT - L.h) / 2);
    for (int s = 0; s < 2; s++) {
        L.magY[s] += L.y;
        L.boxY[s] += L.y;
    }
    L.lowY += L.y;
    L.footY += L.y;
    return L;
}

Rect dropRect(const Layout& L) {
    return {kPanelX + kPanelW - 30 - kDropW, L.footY, kDropW, kDropH};
}

int shownMags(const inv::Stock& st) { return std::min(static_cast<int>(st.mags.size()), kMagPerRow * kMagRows); }
int shownBoxes(const inv::Stock& st) { return std::min(st.boxes, kBoxPerRow * kBoxRows); }
int shownUtils(const Bag& b) { return std::min(inv::utilInBag(b), kUtilPerRow * kUtilRows); }
int shownMedkits(const Bag& b) { return std::min(b.medkits, kMedPerRow * kMedRows); }

bool rectOf(const Layout& L, const Bag& b, const Ref& r, Rect& out) {
    auto grid = [&](double x0, double y0, double w, double h, double gap, int perRow) {
        out = {x0 + (r.idx % perRow) * (w + gap), y0 + (r.idx / perRow) * (h + gap), w, h};
        return true;
    };
    if (r.idx < 0) return false;
    switch (r.kind) {
    case Kind::Util:
        return r.idx < shownUtils(b) && grid(kColX[0], L.lowY, kUtilTile, kUtilTile, kUtilGap, kUtilPerRow);
    case Kind::Equip:
        return r.idx < bal::UTIL_EQUIP_SLOTS && grid(kColX[1], L.lowY, kBeltTile, kBeltTile, kBeltGap, bal::UTIL_EQUIP_SLOTS);
    case Kind::Medkit:
        return r.idx < shownMedkits(b) && grid(kMedX, L.lowY, kMedTile, kMedTile, kMedGap, kMedPerRow);
    case Kind::Mag:
        return r.slot >= 0 && r.slot < 2 && r.idx < shownMags(b.s[r.slot])
            && grid(kColX[r.slot], L.magY[r.slot], kMagW, kMagH, kMagGap, kMagPerRow);
    case Kind::Box:
        return r.slot >= 0 && r.slot < 2 && r.idx < shownBoxes(b.s[r.slot])
            && grid(kColX[r.slot], L.boxY[r.slot], kBoxW, kBoxH, kBoxGap, kBoxPerRow);
    }
    return false;
}

// The item under the mouse, if any.
bool pick(const Bag& b, double mx, double my, Ref& out) {
    const Layout L = layoutFor(b);
    auto hit = [&](const Ref& r) {
        Rect t;
        if (rectOf(L, b, r, t) && t.has(mx, my)) {
            out = r;
            return true;
        }
        return false;
    };
    for (int s = 0; s < 2; s++) {
        for (int i = 0; i < shownMags(b.s[s]); i++) {
            if (hit(Ref{Kind::Mag, s, i})) return true;
        }
        for (int i = 0; i < shownBoxes(b.s[s]); i++) {
            if (hit(Ref{Kind::Box, s, i})) return true;
        }
    }
    for (int i = 0; i < shownMedkits(b); i++) {
        if (hit(Ref{Kind::Medkit, 0, i})) return true;
    }
    for (int i = 0; i < shownUtils(b); i++) {
        if (hit(Ref{Kind::Util, 0, i})) return true;
    }
    for (int i = 0; i < bal::UTIL_EQUIP_SLOTS; i++) {
        if (b.equipped[i] >= 0 && hit(Ref{Kind::Equip, 0, i})) return true;
    }
    return false;
}

// The belt slot under the mouse (empty or not), or -1.
int beltSlotAt(const Bag& b, double mx, double my) {
    const Layout L = layoutFor(b);
    for (int i = 0; i < bal::UTIL_EQUIP_SLOTS; i++) {
        Rect t;
        if (rectOf(L, b, Ref{Kind::Equip, 0, i}, t) && t.has(mx, my)) {
            return i;
        }
    }
    return -1;
}

// The bag's utility area (where an equipped one is dragged to take it off the belt).
bool overUtilBag(const Bag& b, double mx, double my) {
    const Layout L = layoutFor(b);
    return Rect{kColX[0] - 6, L.lowY - 30, kColW + 12, std::max(L.utilH, kUtilTile) + 36}.has(mx, my);
}

bool outsidePanel(const Bag& b, double mx, double my) {
    return !InventoryScreen::panelRect(b).has(mx, my);
}

std::string kgText(double kg) {
    char buf[24];
    std::snprintf(buf, sizeof buf, "%.1f KG", kg);
    return buf;
}

std::string describe(const Bag& b, const Ref& r) {
    if (r.kind == Kind::Util) return loadout::utilDef(inv::utilTypeAt(b, r.idx)).name;
    if (r.kind == Kind::Equip) return loadout::utilDef(b.equipped[r.idx]).name;
    if (r.kind == Kind::Medkit) return "MEDKIT";
    const inv::Stock& st = b.s[r.slot];
    if (r.kind == Kind::Mag) return "MAGAZINE " + std::to_string(st.mags[r.idx]) + "/" + std::to_string(st.magSize);
    return "AMMO BOX " + std::to_string(st.boxContent(r.idx)) + " ROUNDS";
}

// Drops `r` and returns the message to show.
std::string dropAndDescribe(Bag& bag, const Ref& r) {
    const double saved = inv::dropSavesKg(bag, r);
    const std::string what = describe(bag, r);
    inv::dropItem(bag, r);
    char buf[48];
    std::snprintf(buf, sizeof buf, "  -%.2f KG", saved);
    return "DROPPED " + what + buf;
}

// ---- item icons ----

RGBA fade(RGBA c, double k) {
    return c.withAlpha(static_cast<int>(c.a * std::clamp(k, 0.0, 1.0)));
}

// A magazine seen from the side: a rifle magazine curves forward. The column of cartridges on its side shows how full it
// is, and a full or part-full one has a round showing at the feed lips.
void drawMagIcon(Canvas& g, double cx, double top, double h, int rounds, int magSize, double k) {
    const double w = 18, curve = magSize >= 20 ? 7 : 0;
    constexpr int n = 6;
    double xs[2 * n], ys[2 * n];
    for (int i = 0; i < n; i++) {
        const double t = static_cast<double>(i) / (n - 1), off = curve * t * t;
        xs[i] = cx + w / 2 + off;
        ys[i] = top + t * h;
        xs[2 * n - 1 - i] = cx - w / 2 + off;
        ys[2 * n - 1 - i] = top + t * h;
    }
    g.setColor(fade(RGBA(52, 56, 60), k));
    g.fillPolygon(xs, ys, 2 * n);
    g.setColor(fade(RGBA(255, 255, 255, 70), k));
    g.setStroke(1);
    for (int i = 0; i + 1 < n; i++) g.drawLine(xs[2 * n - 1 - i], ys[2 * n - 1 - i], xs[2 * n - 2 - i], ys[2 * n - 2 - i]);
    g.setColor(fade(RGBA(34, 36, 40), k));
    g.fillRoundRect(cx - w / 2 - 2 + curve, top + h - 3, w + 4, 6, 3, 3);   // base plate
    const int marks = InventoryScreen::magRoundMarks(rounds, magSize);
    const double step = (h - 10) / InventoryScreen::kMagMarks;
    for (int i = 0; i < InventoryScreen::kMagMarks; i++) {
        const double y = top + h - 6 - (i + 1) * step, t = (y - top) / h, off = curve * t * t;
        g.setColor(i < marks ? fade(RGBA(214, 170, 72), k) : fade(RGBA(24, 26, 28), k));
        g.fillRoundRect(cx - 5 + off, y + 0.5, 10, std::max(1.5, step - 1.2), 2, 2);
    }
    if (rounds > 0) {
        g.setColor(fade(RGBA(214, 170, 72), k));   // the top round in the lips: brass case, copper bullet
        g.fillRect(cx - 4, top - 5, 8, 5);
        g.setColor(fade(RGBA(184, 106, 60), k));
        g.fillOval(cx + 2, top - 5, 7, 5);
    }
}

// An olive steel ammo can with its handle, lid and the calibre stencilled on the side.
void drawAmmoCan(Canvas& g, double x, double y, double w, double h, const char* calibre, double k) {
    g.setColor(fade(RGBA(200, 200, 190, 170), k));
    g.setStroke(2);
    g.drawRoundRect(x + w / 2 - 9, y - 5, 18, 8, 4, 4);   // handle
    g.setColor(fade(RGBA(86, 94, 58), k));
    g.fillRoundRect(x, y, w, h, 4, 4);
    g.setColor(fade(RGBA(66, 72, 44), k));
    g.fillRect(x, y, w, h * 0.24);                         // lid
    g.setColor(fade(RGBA(140, 146, 110), k));
    g.fillRect(x + w - 7, y + 2, 4, h * 0.24 + 3);         // latch
    g.setFont(9, true);
    g.setColor(fade(RGBA(236, 214, 120), k));
    g.drawString(calibre, x + (w - g.stringWidth(calibre)) / 2, y + h * 0.24 + (h * 0.76) / 2 + 4);
    g.setStroke(1);
}

// A first-aid pouch: tan cordura, a darker flap and a red cross on a white patch.
void drawMedkitIcon(Canvas& g, double x, double y, double w, double h, double k) {
    g.setColor(fade(RGBA(120, 110, 76), k));
    g.fillRoundRect(x, y, w, h, 7, 7);
    g.setColor(fade(RGBA(92, 84, 58), k));
    g.fillRoundRect(x, y, w, h * 0.36, 7, 7);
    const double p = std::min(w, h) * 0.46, px = x + (w - p) / 2, py = y + h * 0.48 - p / 2 + 3;
    g.setColor(fade(RGBA(236, 236, 230), k));
    g.fillRoundRect(px, py, p, p, 3, 3);
    g.setColor(fade(RGBA(200, 40, 40), k));
    g.fillRect(px + p * 0.38, py + p * 0.15, p * 0.24, p * 0.7);
    g.fillRect(px + p * 0.15, py + p * 0.38, p * 0.7, p * 0.24);
}

// A utility as its 3D model (the loadout screen's grenades). A dimmed one (being dragged) is veiled.
void drawUtilIcon(Canvas& g, const Rect& t, int type, bool dim) {
    drawGrenadeSprite(g, t.x + t.w / 2, t.y + t.h / 2 + 2, t.h * 0.36, 0.35, 0, type);
    if (dim) {
        g.setColor(RGBA(12, 15, 18, 170));
        g.fillRoundRect(t.x, t.y, t.w, t.h, 8, 8);
    }
}

// A key cap with its label; returns its width.
double keycap(Canvas& g, double x, double y, const std::string& key) {
    g.setFont(11, true);
    const double w = g.stringWidth(key) + 12;
    g.setColor(RGBA(255, 255, 255, 30));
    g.fillRoundRect(x, y - 14, w, 19, 5, 5);
    g.setColor(RGBA(255, 255, 255, 120));
    g.setStroke(1);
    g.drawRoundRect(x, y - 14, w, 19, 5, 5);
    g.setColor(pal::White);
    g.drawString(key, x + 6, y);
    return w;
}

} // namespace

Rect InventoryScreen::panelRect(const Bag& bag) {
    const Layout L = layoutFor(bag);
    return {kPanelX, L.y, kPanelW, L.h};
}

bool InventoryScreen::itemRect(const Bag& bag, const Ref& r, Rect& out) {
    return rectOf(layoutFor(bag), bag, r, out);
}

int InventoryScreen::magRoundMarks(int rounds, int magSize) {
    if (rounds <= 0 || magSize <= 0) return 0;
    if (rounds >= magSize) return kMagMarks;
    const int m = static_cast<int>(std::lround(static_cast<double>(rounds) * kMagMarks / magSize));
    return std::clamp(m, 1, kMagMarks - 1);   // a round left always shows; a part-empty one never looks full
}

std::vector<std::string> InventoryScreen::tooltip(const Bag& bag, const Ref& r) {
    std::vector<std::string> lines;
    if (!inv::valid(bag, r)) return lines;
    auto gunLine = [&](int slot) {
        const int gun = bag.s[slot].gun;
        return std::string("FOR THE ") + loadout::def(gun).name + "  (" + inv::calibreName(inv::calibreOf(gun)) + ")";
    };
    switch (r.kind) {
    case Kind::Mag: {
        const inv::Stock& st = bag.s[r.slot];
        lines = {"MAGAZINE", std::to_string(st.mags[r.idx]) + " / " + std::to_string(st.magSize) + " ROUNDS", gunLine(r.slot)};
        break;
    }
    case Kind::Box:
        lines = {"AMMO BOX", std::to_string(bag.s[r.slot].boxContent(r.idx)) + " ROUNDS", gunLine(r.slot),
                 "DRAG ONTO A MAGAZINE TO LOAD IT"};
        break;
    case Kind::Medkit:
        lines = {"MEDKIT", "HEALS " + std::to_string(static_cast<int>(bal::MEDKIT_HEAL))};
        break;
    case Kind::Util:
        lines = {loadout::utilDef(inv::utilTypeAt(bag, r.idx)).name, "IN THE BAG  (SHIFT-CLICK: ONTO THE BELT)"};
        break;
    case Kind::Equip:
        lines = {loadout::utilDef(bag.equipped[r.idx]).name, "ON THE BELT, SLOT " + std::to_string(r.idx + 1)};
        break;
    }
    const double kg = inv::dropSavesKg(bag, r);
    if (kg > 0.005) {
        char buf[32];
        std::snprintf(buf, sizeof buf, "WEIGHT %.2f KG", kg);
        lines.emplace_back(buf);
    }
    return lines;
}

InventoryScreen::Result InventoryScreen::update(Bag& bag, bool closeKey) {
    if (closeKey || IsKeyPressed(KEY_ESCAPE)) {
        reset();
        return Result::Close;
    }
    const Vector2 m = menuInput::pointerPosition();
    Result res = Result::None;
    const bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    Ref clicked;
    if (!dragging_ && shift && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && pick(bag, m.x, m.y, clicked)
        && clicked.kind == Kind::Util) {
        // Shift-click a utility in the bag: straight onto the first empty belt slot.
        const std::string what = describe(bag, clicked);
        if (inv::quickEquipUtil(bag, clicked) >= 0) {
            notice_ = "ON YOUR BELT: " + what;
            res = Result::Changed;
        } else {
            notice_ = "BELT FULL  -  DRAG IT ONTO A SLOT TO SWAP";
        }
    } else if (!dragging_ && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && pick(bag, m.x, m.y, drag_)) {
        dragging_ = true;
    } else if (!dragging_ && IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
        Ref r;
        if (pick(bag, m.x, m.y, r)) {
            notice_ = dropAndDescribe(bag, r);
            res = Result::Changed;
        }
    } else if (dragging_ && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        dragging_ = false;
        Ref target;
        if (!inv::valid(bag, drag_)) {
            // stale reference: nothing to do
        } else if (drag_.kind == Kind::Util && beltSlotAt(bag, m.x, m.y) >= 0) {
            const std::string what = describe(bag, drag_);
            inv::equipUtil(bag, drag_, beltSlotAt(bag, m.x, m.y));
            notice_ = "ON YOUR BELT: " + what;
            res = Result::Changed;
        } else if (drag_.kind == Kind::Equip && beltSlotAt(bag, m.x, m.y) >= 0) {
            if (inv::swapEquip(bag, drag_.idx, beltSlotAt(bag, m.x, m.y))) {
                notice_ = "MOVED ON THE BELT";
                res = Result::Changed;
            }
        } else if (drag_.kind == Kind::Equip && overUtilBag(bag, m.x, m.y)) {
            const std::string what = describe(bag, drag_);
            inv::unequipUtil(bag, drag_.idx);
            notice_ = "BACK IN THE BAG: " + what;
            res = Result::Changed;
        } else if (drag_.kind == Kind::Box && pick(bag, m.x, m.y, target) && target.kind == Kind::Mag) {
            const bool sameCalibre = inv::calibreOf(bag.s[drag_.slot].gun) == inv::calibreOf(bag.s[target.slot].gun);
            const int n = inv::loadMag(bag, drag_, target);
            if (n > 0) {
                notice_ = "LOADED " + std::to_string(n) + " ROUNDS";
                res = Result::Changed;
            } else {
                notice_ = sameCalibre ? "MAGAZINE FULL" : "WRONG CALIBRE";
            }
        } else if (dropRect(layoutFor(bag)).has(m.x, m.y) || outsidePanel(bag, m.x, m.y)) {
            notice_ = dropAndDescribe(bag, drag_);
            res = Result::Changed;
        }
    } else if (dragging_ && !IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
        dragging_ = false;
    }
    return res;
}

void InventoryScreen::draw(Canvas& g, const Bag& bag, const settings::Settings& keys) const {
    const Vector2 m = menuInput::pointerPosition();
    const Layout L = layoutFor(bag);
    const Rect panel = panelRect(bag);
    // The paused view stays readable behind a softer veil; the panel itself is see-through.
    g.setColor(RGBA(0, 0, 0, 110));
    g.fillRect(0, 0, WIDTH, HEIGHT);
    g.setColor(RGBA(12, 15, 18, 212));
    g.fillRoundRect(panel.x, panel.y, panel.w, panel.h, 18, 18);
    g.setColor(RGBA(255, 255, 255, 60));
    g.setStroke(1);
    g.drawRoundRect(panel.x, panel.y, panel.w, panel.h, 18, 18);

    g.setFont(30, true);
    g.setColor(pal::White);
    g.drawString("BACKPACK", kPanelX + 30, L.y + 46);
    const double titleW = g.stringWidth("BACKPACK");
    g.setFont(12, false);
    g.setColor(RGBA(255, 255, 255, 120));
    g.drawString("MISSION PAUSED", kPanelX + 44 + titleW, L.y + 44);

    const double kg = inv::weightKg(bag);
    const double speed = pack::speedFactor(kg);
    g.setFont(18, true);
    g.setColor(speed < 0.995 ? RGBA(255, 190, 80) : RGBA(190, 255, 200));
    const std::string wt = "CARRYING " + kgText(kg) + "   SPEED " + std::to_string(static_cast<int>(speed * 100.0 + 0.5)) + "%";
    g.drawString(wt, kPanelX + kPanelW - 30 - g.stringWidth(wt), L.y + 44);

    // Highlights while dragging an ammo box.
    auto loadOk = [&](const Ref& mag) { return dragging_ && drag_.kind == Kind::Box && inv::loadable(bag, drag_, mag) > 0; };
    Ref hover;
    const bool hasHover = pick(bag, m.x, m.y, hover);
    auto isHover = [&](const Ref& r) {
        return hasHover && !dragging_ && hover.kind == r.kind && hover.slot == r.slot && hover.idx == r.idx;
    };
    auto isDragged = [&](const Ref& r) {
        return dragging_ && drag_.kind == r.kind && ((r.kind != Kind::Mag && r.kind != Kind::Box) || drag_.slot == r.slot)
            && drag_.idx == r.idx;
    };
    auto cell = [&](const Rect& t, bool dragged, bool hot, double arc) {
        g.setColor(RGBA(255, 255, 255, dragged ? 8 : hot ? 38 : 18));
        g.fillRoundRect(t.x, t.y, t.w, t.h, arc, arc);
        if (hot) {
            g.setColor(RGBA(255, 255, 255, 150));
            g.setStroke(1);
            g.drawRoundRect(t.x, t.y, t.w, t.h, arc, arc);
        }
    };
    auto label = [&](const std::string& text, double x, double tilesY) {
        g.setFont(12, true);
        g.setColor(RGBA(255, 255, 255, 150));
        g.drawString(text, x, tilesY - 9);
    };
    auto none = [&](double x, double tilesY) {
        g.setFont(12, false);
        g.setColor(RGBA(255, 255, 255, 70));
        g.drawString("NONE", x, tilesY + 13);
    };
    auto more = [&](int hidden, double rightX, double tilesY) {
        if (hidden <= 0) return;
        g.setFont(12, true);
        g.setColor(RGBA(255, 225, 70, 200));
        const std::string t = "+" + std::to_string(hidden) + " MORE";
        g.drawString(t, rightX - g.stringWidth(t), tilesY - 9);
    };

    for (int s = 0; s < 2; s++) {
        const inv::Stock& st = bag.s[s];
        const loadout::WeaponDef& wd = loadout::def(st.gun);
        const char* cal = inv::calibreName(inv::calibreOf(st.gun));
        g.setFont(17, true);
        g.setColor(pal::Yellow);
        g.drawString(std::string(s == 0 ? "PRIMARY: " : "SECONDARY: ") + wd.name + "  (" + cal + ")", kColX[s], L.y + 84);

        label("SPARE MAGAZINES " + std::to_string(st.mags.size()) + "   ROUNDS " + std::to_string(st.reserve()), kColX[s], L.magY[s]);
        more(static_cast<int>(st.mags.size()) - shownMags(st), kColX[s] + kColW, L.magY[s]);
        if (st.mags.empty()) none(kColX[s], L.magY[s]);
        for (int i = 0; i < shownMags(st); i++) {
            const Ref r{Kind::Mag, s, i};
            Rect t;
            rectOf(L, bag, r, t);
            const bool dragged = isDragged(r);
            cell(t, dragged, isHover(r), 8);
            drawMagIcon(g, t.x + t.w / 2 - 3, t.y + 10, t.h - 32, st.mags[i], st.magSize, dragged ? 0.3 : 1.0);
            g.setFont(12, true);
            g.setColor(RGBA(255, 255, 255, dragged ? 80 : 230));
            const std::string n = std::to_string(st.mags[i]);
            g.drawString(n, t.x + (t.w - g.stringWidth(n)) / 2, t.y + t.h - 6);
            if (dragging_ && drag_.kind == Kind::Box) {
                g.setColor(loadOk(r) ? RGBA(90, 255, 130, 230) : RGBA(255, 90, 90, 120));
                g.setStroke(2);
                g.drawRoundRect(t.x, t.y, t.w, t.h, 8, 8);
                g.setStroke(1);
            }
        }

        label("AMMO BOXES " + std::to_string(st.boxes) + "   LOOSE ROUNDS " + std::to_string(st.loose), kColX[s], L.boxY[s]);
        more(st.boxes - shownBoxes(st), kColX[s] + kColW, L.boxY[s]);
        if (st.boxes <= 0) none(kColX[s], L.boxY[s]);
        for (int i = 0; i < shownBoxes(st); i++) {
            const Ref r{Kind::Box, s, i};
            Rect t;
            rectOf(L, bag, r, t);
            const bool dragged = isDragged(r);
            cell(t, dragged, isHover(r), 6);
            drawAmmoCan(g, t.x + 8, t.y + 12, t.w - 16, t.h - 32, cal, dragged ? 0.3 : 1.0);
            g.setFont(12, true);
            g.setColor(RGBA(255, 255, 255, dragged ? 80 : 230));
            const std::string n = std::to_string(st.boxContent(i));
            g.drawString(n, t.x + (t.w - g.stringWidth(n)) / 2, t.y + t.h - 5);
        }
    }

    // Utilities in the bag: one cell each, the grenade's model in it.
    label("UTILITIES IN THE BAG " + std::to_string(inv::utilInBag(bag)), kColX[0], L.lowY);
    more(inv::utilInBag(bag) - shownUtils(bag), kColX[0] + kColW, L.lowY);
    if (inv::utilInBag(bag) == 0) none(kColX[0], L.lowY);
    for (int i = 0; i < shownUtils(bag); i++) {
        const Ref r{Kind::Util, 0, i};
        Rect t;
        rectOf(L, bag, r, t);
        cell(t, isDragged(r), isHover(r), 8);
        drawUtilIcon(g, t, inv::utilTypeAt(bag, i), isDragged(r));
    }
    // The belt: three single-item slots (the utility key cycles through them in the mission).
    label((padPrompts() ? "BELT  (" : "BELT  (KEY ") + promptName(keys, settings::ACT_UTIL1) + " CYCLES)", kColX[1], L.lowY);
    for (int i = 0; i < bal::UTIL_EQUIP_SLOTS; i++) {
        const Ref r{Kind::Equip, 0, i};
        Rect t;
        rectOf(L, bag, r, t);
        const bool over = dragging_ && (drag_.kind == Kind::Util || drag_.kind == Kind::Equip) && beltSlotAt(bag, m.x, m.y) == i;
        g.setColor(RGBA(255, 255, 255, over ? 60 : isHover(r) ? 38 : 22));
        g.fillRoundRect(t.x, t.y, t.w, t.h, 10, 10);
        g.setColor(over ? RGBA(90, 255, 130, 230) : RGBA(255, 255, 255, isHover(r) ? 150 : 90));
        g.setStroke(over ? 2 : 1);
        g.drawRoundRect(t.x, t.y, t.w, t.h, 10, 10);
        g.setStroke(1);
        if (bag.equipped[i] >= 0) {
            drawUtilIcon(g, t, bag.equipped[i], isDragged(r));
        } else {
            g.setFont(11, false);
            g.setColor(RGBA(255, 255, 255, 80));
            g.drawString("EMPTY", t.x + (t.w - g.stringWidth("EMPTY")) / 2, t.y + t.h / 2 + 4);
        }
        g.setFont(11, true);
        g.setColor(RGBA(255, 255, 255, 140));
        g.drawString(std::to_string(i + 1), t.x + 6, t.y + 14);
    }
    label("MEDKITS " + std::to_string(bag.medkits), kMedX, L.lowY);
    if (bag.medkits <= 0) none(kMedX, L.lowY);
    for (int i = 0; i < shownMedkits(bag); i++) {
        const Ref r{Kind::Medkit, 0, i};
        Rect t;
        rectOf(L, bag, r, t);
        cell(t, isDragged(r), isHover(r), 8);
        drawMedkitIcon(g, t.x + 6, t.y + 8, t.w - 12, t.h - 14, isDragged(r) ? 0.3 : 1.0);
    }

    // Drop zone.
    const Rect drop = dropRect(L);
    const bool overDrop = dragging_ && (drop.has(m.x, m.y) || outsidePanel(bag, m.x, m.y));
    g.setColor(overDrop ? RGBA(255, 90, 70, 110) : RGBA(255, 255, 255, 18));
    g.fillRoundRect(drop.x, drop.y, drop.w, drop.h, 12, 12);
    g.setColor(RGBA(255, 255, 255, overDrop ? 220 : 90));
    g.setStroke(1);
    g.drawRoundRect(drop.x, drop.y, drop.w, drop.h, 12, 12);
    g.setFont(16, true);
    g.drawString("DROP", drop.x + (drop.w - g.stringWidth("DROP")) / 2, drop.y + 27);
    g.setFont(12, false);
    std::string sub = "RELEASE AN ITEM HERE";
    if (dragging_ && inv::valid(bag, drag_)) {
        char buf[48];
        std::snprintf(buf, sizeof buf, "SAVES %.2f KG", inv::dropSavesKg(bag, drag_));
        sub = buf;
    }
    g.drawString(sub, drop.x + (drop.w - g.stringWidth(sub)) / 2, drop.y + 47);

    g.setFont(15, true);
    g.setColor(RGBA(255, 225, 70));
    g.drawString(notice_, kPanelX + 30, L.footY + 16);

    // The control legend: key caps and what they do.
    {
        double x = kPanelX + 30;
        const double y = L.footY + 50;
        auto text = [&](const std::string& t, double gapAfter) {
            g.setFont(12, false);
            g.setColor(RGBA(255, 255, 255, 160));
            g.drawString(t, x, y);
            x += g.stringWidth(t) + gapAfter;
        };
        const bool onPad = padPrompts();
        if (onPad) {   // the pointer of GameUi (#873): A is its left button, X its right
            x += keycap(g, x, y, "HOLD A") + 6;
            text("DRAG BOX ONTO MAG: LOAD", 18);
            x += keycap(g, x, y, "X") + 6;
            text("DROP", 18);
            x += keycap(g, x, y, "B") + 6;
            text("CLOSE", 0);
        } else {
            x += keycap(g, x, y, "DRAG") + 6;
            text("BOX ONTO MAG: LOAD", 18);
            x += keycap(g, x, y, "SHIFT") + 3;
            text("+", 3);
            x += keycap(g, x, y, "CLICK") + 6;
            text("TO BELT", 18);
            x += keycap(g, x, y, "RIGHT-CLICK") + 6;
            text("DROP", 18);
            x += keycap(g, x, y, keyName(keys.keys[settings::ACT_INVENTORY])) + 3;
            text("/", 3);
            x += keycap(g, x, y, "ESC") + 6;
            text("CLOSE", 0);
        }
    }

    // The hovered item's tooltip.
    if (hasHover && !dragging_) {
        const std::vector<std::string> lines = tooltip(bag, hover);
        if (!lines.empty()) {
            double w = 0;
            for (size_t i = 0; i < lines.size(); i++) {
                g.setFont(i == 0 ? 14 : 12, i == 0);
                w = std::max(w, static_cast<double>(g.stringWidth(lines[i])));
            }
            w += 20;
            const double h = 14 + 18.0 * lines.size();
            const double x = std::min(m.x + 18.0, WIDTH - w - 8.0), y = std::min(m.y + 20.0, HEIGHT - h - 8.0);
            g.setColor(RGBA(18, 22, 26, 238));
            g.fillRoundRect(x, y, w, h, 8, 8);
            g.setColor(RGBA(255, 255, 255, 90));
            g.setStroke(1);
            g.drawRoundRect(x, y, w, h, 8, 8);
            for (size_t i = 0; i < lines.size(); i++) {
                g.setFont(i == 0 ? 14 : 12, i == 0);
                g.setColor(i == 0 ? pal::Yellow : RGBA(255, 255, 255, 200));
                g.drawString(lines[i], x + 10, y + 22 + 18.0 * i);
            }
        }
    }

    // The dragged item follows the cursor.
    if (dragging_ && inv::valid(bag, drag_)) {
        switch (drag_.kind) {
        case Kind::Mag: {
            const inv::Stock& st = bag.s[drag_.slot];
            drawMagIcon(g, m.x, m.y - 22, 44, st.mags[drag_.idx], st.magSize, 0.95);
            break;
        }
        case Kind::Box:
            drawAmmoCan(g, m.x - 24, m.y - 14, 48, 30, inv::calibreName(inv::calibreOf(bag.s[drag_.slot].gun)), 0.95);
            break;
        case Kind::Medkit:
            drawMedkitIcon(g, m.x - 19, m.y - 17, 38, 34, 0.95);
            break;
        case Kind::Util:
        case Kind::Equip: {
            const int type = drag_.kind == Kind::Util ? inv::utilTypeAt(bag, drag_.idx) : bag.equipped[drag_.idx];
            drawGrenadeSprite(g, m.x, m.y, 20, 0.35, 0, type);
            break;
        }
        }
    }
}
