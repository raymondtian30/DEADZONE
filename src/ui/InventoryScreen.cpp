#include "ui/InventoryScreen.h"

#include <algorithm>
#include <cstdio>

#include "core/Config.h"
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

constexpr double kPanelX = 130, kPanelY = 60, kPanelW = WIDTH - 260, kPanelH = HEIGHT - 120;
constexpr double kColX[2] = {kPanelX + 30, kPanelX + kPanelW / 2 + 15};
constexpr double kColW = kPanelW / 2 - 45;
constexpr double kTileW = 56, kTileH = 76, kGap = 8;
constexpr int kPerRow = static_cast<int>((kColW + kGap) / (kTileW + kGap));
constexpr double kMagY = kPanelY + 140;      // first row of magazines
constexpr double kBoxY = kPanelY + 350;      // first row of ammo boxes
constexpr double kMedY = kPanelY + 500;
// Utilities: the bag's items as small tiles in the left column; the belt's three slots and the medkits on the right.
constexpr double kUtilTile = 42, kUtilGap = 4, kUtilY = kMedY;
constexpr int kUtilPerRow = static_cast<int>((kColW + kUtilGap) / (kUtilTile + kUtilGap));
constexpr int kUtilRows = 3;
constexpr double kBeltY = kPanelY + 448, kBeltTile = 64, kBeltGap = 12;
constexpr double kMedRightY = kPanelY + 540;
const char* const kUtilShortName[loadout::UTIL_COUNT] = {"FRAG", "FLASH", "DECOY", "SMOKE", "BREACH"};
constexpr double kDropX = kPanelX + kPanelW - 250, kDropY = kPanelY + kPanelH - 100, kDropW = 220, kDropH = 76;

struct Rect {
    double x, y, w, h;
    bool has(double mx, double my) const { return mx >= x && mx < x + w && my >= y && my < y + h; }
};

Rect tileRect(const Ref& r) {
    if (r.kind == Kind::Util) {
        return {kColX[0] + (r.idx % kUtilPerRow) * (kUtilTile + kUtilGap), kUtilY + (r.idx / kUtilPerRow) * (kUtilTile + kUtilGap),
                kUtilTile, kUtilTile};
    }
    if (r.kind == Kind::Equip) {
        return {kColX[1] + r.idx * (kBeltTile + kBeltGap), kBeltY, kBeltTile, kBeltTile};
    }
    const int row = r.idx / kPerRow, col = r.idx % kPerRow;
    double x, y;
    if (r.kind == Kind::Medkit) {
        x = kColX[1] + col * (kTileW + kGap);
        y = kMedRightY + row * (kTileH + kGap);
    } else {
        x = kColX[r.slot] + col * (kTileW + kGap);
        y = (r.kind == Kind::Mag ? kMagY : kBoxY) + row * (kTileH + kGap);
    }
    return {x, y, kTileW, kTileH};
}

// The item under the mouse, if any.
bool pick(const Bag& b, double mx, double my, Ref& out) {
    for (int s = 0; s < 2; s++) {
        for (int i = 0; i < static_cast<int>(b.s[s].mags.size()); i++) {
            const Ref r{Kind::Mag, s, i};
            if (tileRect(r).has(mx, my)) {
                out = r;
                return true;
            }
        }
        for (int i = 0; i < b.s[s].boxes; i++) {
            const Ref r{Kind::Box, s, i};
            if (tileRect(r).has(mx, my)) {
                out = r;
                return true;
            }
        }
    }
    for (int i = 0; i < b.medkits; i++) {
        const Ref r{Kind::Medkit, 0, i};
        if (tileRect(r).has(mx, my)) {
            out = r;
            return true;
        }
    }
    for (int i = 0; i < std::min(inv::utilInBag(b), kUtilPerRow * kUtilRows); i++) {
        const Ref r{Kind::Util, 0, i};
        if (tileRect(r).has(mx, my)) {
            out = r;
            return true;
        }
    }
    for (int i = 0; i < bal::UTIL_EQUIP_SLOTS; i++) {
        const Ref r{Kind::Equip, 0, i};
        if (b.equipped[i] >= 0 && tileRect(r).has(mx, my)) {
            out = r;
            return true;
        }
    }
    return false;
}

// The belt slot under the mouse (empty or not), or -1.
int beltSlotAt(double mx, double my) {
    for (int i = 0; i < bal::UTIL_EQUIP_SLOTS; i++) {
        if (tileRect(Ref{Kind::Equip, 0, i}).has(mx, my)) {
            return i;
        }
    }
    return -1;
}

// The bag's utility area (where an equipped one is dragged to take it off the belt).
bool overUtilBag(double mx, double my) {
    return Rect{kColX[0] - 6, kUtilY - 30, kColW + 12, kUtilTile * kUtilRows + kUtilGap * 2 + 36}.has(mx, my);
}

bool outsidePanel(double mx, double my) {
    return !Rect{kPanelX, kPanelY, kPanelW, kPanelH}.has(mx, my);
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

} // namespace

InventoryScreen::Result InventoryScreen::update(Bag& bag, bool closeKey) {
    if (closeKey || IsKeyPressed(KEY_ESCAPE)) {
        reset();
        return Result::Close;
    }
    const Vector2 m = GetMousePosition();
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
        } else if (drag_.kind == Kind::Util && beltSlotAt(m.x, m.y) >= 0) {
            const std::string what = describe(bag, drag_);
            inv::equipUtil(bag, drag_, beltSlotAt(m.x, m.y));
            notice_ = "ON YOUR BELT: " + what;
            res = Result::Changed;
        } else if (drag_.kind == Kind::Equip && beltSlotAt(m.x, m.y) >= 0) {
            if (inv::swapEquip(bag, drag_.idx, beltSlotAt(m.x, m.y))) {
                notice_ = "MOVED ON THE BELT";
                res = Result::Changed;
            }
        } else if (drag_.kind == Kind::Equip && overUtilBag(m.x, m.y)) {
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
        } else if (Rect{kDropX, kDropY, kDropW, kDropH}.has(m.x, m.y) || outsidePanel(m.x, m.y)) {
            notice_ = dropAndDescribe(bag, drag_);
            res = Result::Changed;
        }
    } else if (dragging_ && !IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
        dragging_ = false;
    }
    return res;
}

void InventoryScreen::draw(Canvas& g, const Bag& bag, const settings::Settings& keys) const {
    const Vector2 m = GetMousePosition();
    g.setColor(RGBA(0, 0, 0, 170));
    g.fillRect(0, 0, WIDTH, HEIGHT);
    g.setColor(RGBA(8, 10, 12, 235));
    g.fillRoundRect(kPanelX, kPanelY, kPanelW, kPanelH, 18, 18);
    g.setColor(RGBA(255, 255, 255, 60));
    g.setStroke(1);
    g.drawRoundRect(kPanelX, kPanelY, kPanelW, kPanelH, 18, 18);

    g.setFont(30, true);
    g.setColor(pal::White);
    g.drawString("BACKPACK", kPanelX + 30, kPanelY + 46);

    const double kg = inv::weightKg(bag);
    const double speed = pack::speedFactor(kg);
    g.setFont(18, true);
    g.setColor(speed < 0.995 ? RGBA(255, 190, 80) : RGBA(190, 255, 200));
    const std::string wt = "CARRYING " + kgText(kg) + "   SPEED " + std::to_string(static_cast<int>(speed * 100.0 + 0.5)) + "%";
    g.drawString(wt, kPanelX + kPanelW - 30 - g.stringWidth(wt), kPanelY + 44);
    g.setFont(13, false);
    g.setColor(RGBA(255, 255, 255, 140));
    g.drawString("DRAG AN AMMO BOX ONTO A MAGAZINE TO LOAD IT.  DRAG OR SHIFT-CLICK A UTILITY TO THE BELT.  DRAG OFF THE PACK OR RIGHT-CLICK TO DROP.",
                 kPanelX + 30, kPanelY + 72);

    // Highlights while dragging an ammo box.
    auto loadOk = [&](const Ref& mag) { return dragging_ && drag_.kind == Kind::Box && inv::loadable(bag, drag_, mag) > 0; };
    Ref hover;
    const bool hasHover = pick(bag, m.x, m.y, hover);

    for (int s = 0; s < 2; s++) {
        const inv::Stock& st = bag.s[s];
        const loadout::WeaponDef& wd = loadout::def(st.gun);
        g.setFont(18, true);
        g.setColor(pal::Yellow);
        g.drawString(std::string(s == 0 ? "PRIMARY: " : "SECONDARY: ") + wd.name + "  (" +
                         inv::calibreName(inv::calibreOf(st.gun)) + ")",
                     kColX[s], kPanelY + 112);
        g.setFont(13, false);
        g.setColor(RGBA(255, 255, 255, 150));
        g.drawString("SPARE MAGAZINES  " + std::to_string(st.mags.size()) + "   ROUNDS " + std::to_string(st.reserve()),
                     kColX[s], kMagY - 8);
        g.drawString("AMMO BOXES  " + std::to_string(st.boxes) + "   LOOSE ROUNDS " + std::to_string(st.loose), kColX[s],
                     kBoxY - 8);

        for (int i = 0; i < static_cast<int>(st.mags.size()); i++) {
            const Ref r{Kind::Mag, s, i};
            const Rect t = tileRect(r);
            const bool beingDragged = dragging_ && drag_.kind == Kind::Mag && drag_.slot == s && drag_.idx == i;
            g.setColor(RGBA(255, 255, 255, beingDragged ? 12 : 30));
            g.fillRoundRect(t.x, t.y, t.w, t.h, 8, 8);
            const double frac = static_cast<double>(st.mags[i]) / st.magSize;
            g.setColor(RGBA(255, 225, 70, beingDragged ? 70 : 200));
            g.fillRect(t.x + 8, t.y + 8 + (t.h - 34) * (1 - frac), t.w - 16, (t.h - 34) * frac);
            g.setColor(RGBA(255, 255, 255, 90));
            g.setStroke(1);
            g.drawRect(t.x + 8, t.y + 8, t.w - 16, t.h - 34);
            g.setFont(13, true);
            g.setColor(pal::White);
            const std::string n = std::to_string(st.mags[i]);
            g.drawString(n, t.x + (t.w - g.stringWidth(n)) / 2, t.y + t.h - 10);
            if (dragging_ && drag_.kind == Kind::Box) {
                g.setColor(loadOk(r) ? RGBA(90, 255, 130, 230) : RGBA(255, 90, 90, 120));
                g.setStroke(2);
                g.drawRoundRect(t.x, t.y, t.w, t.h, 8, 8);
            } else if (hasHover && hover.kind == Kind::Mag && hover.slot == s && hover.idx == i) {
                g.setColor(RGBA(255, 255, 255, 140));
                g.setStroke(1);
                g.drawRoundRect(t.x, t.y, t.w, t.h, 8, 8);
            }
        }
        for (int i = 0; i < st.boxes; i++) {
            const Ref r{Kind::Box, s, i};
            const Rect t = tileRect(r);
            const bool beingDragged = dragging_ && drag_.kind == Kind::Box && drag_.slot == s && drag_.idx == i;
            g.setColor(RGBA(150, 120, 70, beingDragged ? 40 : 150));
            g.fillRoundRect(t.x, t.y, t.w, t.h, 6, 6);
            g.setColor(RGBA(255, 255, 255, 110));
            g.setStroke(1);
            g.drawRoundRect(t.x, t.y, t.w, t.h, 6, 6);
            g.setFont(11, true);
            g.setColor(pal::White);
            g.drawString("AMMO", t.x + (t.w - g.stringWidth("AMMO")) / 2, t.y + 24);
            g.setFont(15, true);
            const std::string n = std::to_string(st.boxContent(i));
            g.drawString(n, t.x + (t.w - g.stringWidth(n)) / 2, t.y + 52);
            if (hasHover && hover.kind == Kind::Box && hover.slot == s && hover.idx == i && !dragging_) {
                g.setColor(RGBA(255, 255, 255, 140));
                g.drawRoundRect(t.x, t.y, t.w, t.h, 6, 6);
            }
        }
    }

    g.setFont(13, false);
    g.setColor(RGBA(255, 255, 255, 150));
    g.drawString("MEDKITS  " + std::to_string(bag.medkits), kColX[1], kMedRightY - 8);
    for (int i = 0; i < bag.medkits; i++) {
        const Ref r{Kind::Medkit, 0, i};
        const Rect t = tileRect(r);
        const bool beingDragged = dragging_ && drag_.kind == Kind::Medkit && drag_.idx == i;
        g.setColor(RGBA(60, 140, 80, beingDragged ? 40 : 170));
        g.fillRoundRect(t.x, t.y, t.w, t.h, 8, 8);
        g.setColor(pal::White);
        g.fillRect(t.x + t.w / 2 - 4, t.y + 18, 8, 28);
        g.fillRect(t.x + t.w / 2 - 14, t.y + 28, 28, 8);
    }

    // Utilities in the bag: a small tile each, one slot apiece.
    g.setFont(13, false);
    g.setColor(RGBA(255, 255, 255, 150));
    g.drawString("UTILITIES IN THE BAG  " + std::to_string(inv::utilInBag(bag)), kColX[0], kUtilY - 8);
    const RGBA utilCol[loadout::UTIL_COUNT] = {RGBA(86, 104, 66), RGBA(190, 190, 196), RGBA(70, 96, 130), RGBA(128, 132, 138), RGBA(150, 110, 56)};
    for (int i = 0; i < std::min(inv::utilInBag(bag), kUtilPerRow * kUtilRows); i++) {
        const Ref r{Kind::Util, 0, i};
        const Rect t = tileRect(r);
        const int type = inv::utilTypeAt(bag, i);
        const bool beingDragged = dragging_ && drag_.kind == Kind::Util && drag_.idx == i;
        g.setColor(utilCol[type].withAlpha(beingDragged ? 60 : 220));
        g.fillRoundRect(t.x, t.y, t.w, t.h, 8, 8);
        g.setFont(10, true);
        g.setColor(type == 1 ? RGBA(20, 20, 24) : pal::White);
        g.drawString(kUtilShortName[type], t.x + (t.w - g.stringWidth(kUtilShortName[type])) / 2, t.y + t.h / 2 + 4);
        if (hasHover && hover.kind == Kind::Util && hover.idx == i && !dragging_) {
            g.setColor(RGBA(255, 255, 255, 160));
            g.setStroke(1);
            g.drawRoundRect(t.x, t.y, t.w, t.h, 8, 8);
        }
    }
    if (inv::utilInBag(bag) > kUtilPerRow * kUtilRows) {
        g.setFont(12, true);
        g.setColor(RGBA(255, 255, 255, 150));
        g.drawString("+" + std::to_string(inv::utilInBag(bag) - kUtilPerRow * kUtilRows) + " MORE", kColX[0] + 330, kUtilY - 8);
    }
    // The belt: three single-item slots (the utility key cycles through them in the mission).
    g.setFont(13, false);
    g.setColor(RGBA(255, 255, 255, 150));
    g.drawString("BELT  (KEY " + keyName(keys.keys[settings::ACT_UTIL1]) + " CYCLES, DRAG A UTILITY HERE)", kColX[1], kBeltY - 8);
    for (int i = 0; i < bal::UTIL_EQUIP_SLOTS; i++) {
        const Ref r{Kind::Equip, 0, i};
        const Rect t = tileRect(r);
        const bool over = dragging_ && (drag_.kind == Kind::Util || drag_.kind == Kind::Equip) && beltSlotAt(m.x, m.y) == i;
        g.setColor(RGBA(255, 255, 255, over ? 60 : 22));
        g.fillRoundRect(t.x, t.y, t.w, t.h, 10, 10);
        g.setColor(over ? RGBA(90, 255, 130, 230) : RGBA(255, 255, 255, 90));
        g.setStroke(over ? 2 : 1);
        g.drawRoundRect(t.x, t.y, t.w, t.h, 10, 10);
        g.setFont(11, true);
        g.setColor(RGBA(255, 255, 255, 140));
        g.drawString(std::to_string(i + 1), t.x + 6, t.y + 14);
        if (bag.equipped[i] >= 0) {
            const int type = bag.equipped[i];
            const bool beingDragged = dragging_ && drag_.kind == Kind::Equip && drag_.idx == i;
            g.setColor(utilCol[type].withAlpha(beingDragged ? 60 : 230));
            g.fillRoundRect(t.x + 10, t.y + 18, t.w - 20, t.h - 28, 8, 8);
            g.setFont(11, true);
            g.setColor(type == 1 ? RGBA(20, 20, 24) : pal::White);
            g.drawString(kUtilShortName[type], t.x + (t.w - g.stringWidth(kUtilShortName[type])) / 2, t.y + t.h / 2 + 8);
        } else {
            g.setFont(11, false);
            g.setColor(RGBA(255, 255, 255, 80));
            g.drawString("EMPTY", t.x + (t.w - g.stringWidth("EMPTY")) / 2, t.y + t.h / 2 + 8);
        }
    }

    // Drop zone.
    const bool overDrop = dragging_ && (Rect{kDropX, kDropY, kDropW, kDropH}.has(m.x, m.y) || outsidePanel(m.x, m.y));
    g.setColor(overDrop ? RGBA(255, 90, 70, 110) : RGBA(255, 255, 255, 18));
    g.fillRoundRect(kDropX, kDropY, kDropW, kDropH, 12, 12);
    g.setColor(RGBA(255, 255, 255, overDrop ? 220 : 90));
    g.setStroke(1);
    g.drawRoundRect(kDropX, kDropY, kDropW, kDropH, 12, 12);
    g.setFont(16, true);
    g.drawString("DROP", kDropX + (kDropW - g.stringWidth("DROP")) / 2, kDropY + 32);
    g.setFont(12, false);
    std::string sub = "RELEASE AN ITEM HERE";
    if (dragging_ && inv::valid(bag, drag_)) {
        char buf[48];
        std::snprintf(buf, sizeof buf, "SAVES %.2f KG", inv::dropSavesKg(bag, drag_));
        sub = buf;
    }
    g.drawString(sub, kDropX + (kDropW - g.stringWidth(sub)) / 2, kDropY + 54);

    g.setFont(15, true);
    g.setColor(RGBA(255, 225, 70));
    g.drawString(notice_, kPanelX + 30, kPanelY + kPanelH - 36);
    g.setFont(12, false);
    g.setColor(RGBA(255, 255, 255, 110));
    g.drawString(keyName(keys.keys[settings::ACT_INVENTORY]) + " OR ESC TO CLOSE.  THE MISSION IS PAUSED WHILE THE PACK IS OPEN.",
                 kPanelX + 30, kPanelY + kPanelH - 14);

    // The dragged item follows the cursor.
    if (dragging_ && inv::valid(bag, drag_)) {
        g.setColor(RGBA(255, 255, 255, 190));
        g.fillRoundRect(m.x - 24, m.y - 30, 48, 60, 8, 8);
        g.setFont(11, true);
        g.setColor(RGBA(10, 10, 10));
        const std::string d = drag_.kind == Kind::Medkit ? "MED" : drag_.kind == Kind::Box ? "BOX"
                : drag_.kind == Kind::Util ? kUtilShortName[inv::utilTypeAt(bag, drag_.idx)]
                : drag_.kind == Kind::Equip ? kUtilShortName[bag.equipped[drag_.idx]] : "MAG";
        g.drawString(d, m.x - g.stringWidth(d) / 2.0, m.y + 4);
    }
}
