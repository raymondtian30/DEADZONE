#include "ui/Menus.h"
#include "core/GameVersion.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/Attachments.h"
#include "core/Config.h"
#include "core/Pack.h"
#include "core/SmithStats.h"
#include "core/TextFit.h"
#include "core/Random.h"
#include "game/Game.h"
#include "gfx/Canvas.h"
#include "ui/MenuInput.h"
#ifdef DEADZONE_METAL_CANVAS
using namespace menuInput;
#endif
#include "world/MapGenerator.h"
#include "core/ListScroll.h"

using namespace cfg;
using namespace loadout;

namespace {

constexpr int kCardW = 204;
constexpr int kCardH = 290;
constexpr int kCardGap = 14;
constexpr int kCardY = 184, kCardRestY = kCardY + 8;
constexpr int kButtonY = 722;
constexpr int kButtonW = 220;
constexpr int kButtonH = 44;
constexpr int kTabY = 92;
constexpr double kTabX0 = WIDTH / 2.0 - 362;   // four tabs, centred

// All maps sit in one horizontal strip that scrolls (wheel, arrow keys, scrollbar).
constexpr double kStripX = 60, kStripW = WIDTH - 120;
constexpr double kBarY = 158, kBarH = 12;

void panel(Canvas& g, double x, double y, double w, double h, double r, int alpha = 160) {
    g.setColor(RGBA(6, 8, 10, alpha));
    g.fillRoundRect(x, y, w, h, r, r);
    g.setColor(RGBA(255, 255, 255, 14));
    g.fillRect(x + r, y + 2, w - 2 * r, 1);
    g.setColor(RGBA(255, 255, 255, 52));
    g.setStroke(1);
    g.drawRoundRect(x, y, w, h, r, r);
}

void centered(Canvas& g, const std::string& s, double cx, double y) {
    g.drawString(s, cx - g.stringWidth(s) / 2.0, y);
}

// A locked item: the box greyed out, and a solid pill with a small padlock and "RANK N" (after `name`, if given) at
// its right edge, or centred when `centre`. The pill is opaque so a price or name under it never shows through.
void lockOverlay(Canvas& g, double x, double y, double w, double h, double r, int rank, bool centre = false,
                 const std::string& name = {}) {
    g.setColor(RGBA(10, 10, 12, 175));
    g.fillRoundRect(x, y, w, h, r, r);
    const std::string t = (name.empty() ? "" : name + "   ") + "RANK " + std::to_string(rank);
    g.setFont(11, true);
    const double tw = g.stringWidth(t);
    const double lx = centre ? x + w / 2.0 - (tw + 16) / 2.0 : x + w - tw - 26, ly = y + h / 2.0;
    const double pillW = std::min(w - 8.0, tw + 30), pillX = centre ? x + w / 2.0 - pillW / 2.0 : x + w - pillW - 6;
    g.setColor(RGBA(22, 23, 27, 245));
    g.fillRoundRect(pillX, ly - 11, pillW, 22, 11, 11);
    g.setColor(RGBA(255, 255, 255, 170));
    g.setStroke(1.5);
    g.drawRoundRect(lx + 1.5, ly - 7, 7, 7, 3.5, 3.5);   // shackle
    g.setStroke(1);
    g.fillRoundRect(lx, ly - 3, 10, 8, 1.5, 1.5);        // body
    g.drawString(t, lx + 15, ly + 4);
}

void rightAligned(Canvas& g, const std::string& s, double rx, double y) {
    g.drawString(s, rx - g.stringWidth(s), y);
}

bool inside(double mx, double my, double x, double y, double w, double h) {
    return mx >= x && mx < x + w && my >= y && my < y + h;
}

RGBA zoneTint(ZoneType z) {
    switch (z) {
        case ZoneType::Interior: return RGBA(84, 86, 100);
        case ZoneType::Warehouse: return RGBA(98, 84, 56);
        case ZoneType::Street: return RGBA(46, 48, 54);
        case ZoneType::Courtyard: return RGBA(52, 80, 52);
        case ZoneType::Yard: return RGBA(80, 70, 52);
        case ZoneType::Basement: return RGBA(60, 62, 66);
        case ZoneType::Field: return RGBA(64, 82, 48);
    }
    return RGBA(0, 0, 0);
}

MenuInput readMenuInput() {
    MenuInput in;
    const Vector2 m = menuInput::pointerPosition();
    in.mx = m.x;
    in.my = m.y;
    in.esc = IsKeyPressed(KEY_ESCAPE);
    in.enter = IsKeyPressed(KEY_ENTER);
    in.left = IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A);
    in.right = IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D);
    in.up = IsKeyPressed(KEY_UP);
    in.down = IsKeyPressed(KEY_DOWN);
    in.click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    return in;
}

const RGBA kGold(255, 196, 60);

// The hover highlight eases in and out (menuHover); held down under the pointer, the button is pressed: darker and a
// little smaller.
void button(Canvas& g, double x, double y, const std::string& label, bool primary, bool hot, double w = kButtonW) {
    const double e = menuHover().at(uiease::HoverSet::key(x, y), hot);
    const bool pressed = hot && IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    double h = kButtonH;
    if (pressed) {
        const double s = bal::UI_PRESS_SCALE;
        x += w * (1 - s) / 2;
        y += h * (1 - s) / 2;
        w *= s;
        h *= s;
    }
    const int a = primary ? static_cast<int>(225 + 30 * e) : static_cast<int>(30 + 30 * e);
    RGBA fill = primary ? RGBA(255, 196, 60, a) : RGBA(255, 255, 255, a);
    if (pressed) {
        fill = primary ? RGBA(215, 160, 40, 255) : RGBA(255, 255, 255, 22);
    }
    g.setColor(fill);
    g.fillRoundRect(x, y, w, h, 22, 22);
    if (!primary) {
        g.setColor(RGBA(255, 255, 255, static_cast<int>(90 + 60 * e)));
        g.drawRoundRect(x, y, w, h, 22, 22);
    }
    g.setFont(18, true);
    g.setColor(primary ? RGBA(20, 18, 12) : pal::White);
    centered(g, label, x + w / 2.0, y + h / 2.0 + 7);
}

std::string money(int v) {
    std::string s = std::to_string(v);
    for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3) {
        s.insert(static_cast<size_t>(i), ",");
    }
    return "$" + s;
}

}  // namespace

StatCompare compareStat(double v, double ref) {
    auto c = [](double x) { return std::max(0.0, std::min(1.0, x)); };
    const double h = c(v);
    const int points = static_cast<int>(std::lround(h * 100));
    if (ref < 0) {
        return {h, 0, 0, points, 0};
    }
    const double e = c(ref);
    const int delta = points - static_cast<int>(std::lround(e * 100));
    return {e, h > e ? h - e : 0, h < e ? e - h : 0, points, delta};
}

namespace {

// A stat bar with its value (0 to 100) at the end. With `ref` (the equipped gun's value, #88) the bar is the equipped
// value and the hovered gun's difference shows on top: green where it is better, red where it is worse, and +N / -N.
void statBar(Canvas& g, double x, double y, double w, const std::string& label, double v, RGBA col, double ref = -1) {
    g.setFont(12, false);
    g.setColor(RGBA(255, 255, 255, 170));
    g.drawString(label, x, y + 11);
    const double bx = x + 96;
    const double bw = w - 96 - 52;   // room for the number (and the difference)
    g.setColor(RGBA(255, 255, 255, 34));
    g.fillRoundRect(bx, y + 2, bw, 10, 5, 5);
    const StatCompare c = compareStat(v, ref);
    g.setColor(col);
    g.fillRoundRect(bx, y + 2, std::max(8.0, bw * c.base), 10, 5, 5);
    if (c.gain > 0) {
        g.setColor(RGBA(110, 230, 120));
        g.fillRect(bx + bw * c.base, y + 2, bw * c.gain, 10);
    } else if (c.loss > 0) {
        g.setColor(RGBA(235, 80, 70));
        g.fillRect(bx + bw * (c.base - c.loss), y + 2, bw * c.loss, 10);
    }
    g.setFont(12, true);
    g.setColor(pal::White);
    g.drawString(std::to_string(c.points), bx + bw + 8, y + 11);
    if (c.delta != 0) {
        g.setColor(c.delta > 0 ? RGBA(110, 230, 120) : RGBA(235, 80, 70));
        g.drawString((c.delta > 0 ? "+" : "") + std::to_string(c.delta), bx + bw + 30, y + 11);
    }
}

// A shop row's state on its right edge `rx`: equipped, owned (click to equip), or its price (red when unaffordable).
void shopState(Canvas& g, bool equipped, bool owned, int price, int cash, double rx, double y) {
    g.setFont(13, true);
    if (equipped) {
        g.setColor(kGold);
        rightAligned(g, "EQUIPPED", rx, y);
    } else if (owned) {
        g.setColor(RGBA(120, 230, 140));
        rightAligned(g, "OWNED - EQUIP", rx, y);
    } else {
        g.setColor(cash >= price ? RGBA(255, 255, 255) : RGBA(255, 110, 90));
        rightAligned(g, "BUY  " + money(price), rx, y);
    }
}

const char* const kUtilShort[UTIL_COUNT] = {"FRAG", "FLASH", "DECOY", "SMOKE", "BREACH"};

} // namespace

// ============================================================
// MAIN MENU
// ============================================================

uiease::HoverSet& menuHover() {
    static uiease::HoverSet set(bal::UI_HOVER_IN, bal::UI_HOVER_OUT);
    return set;
}

MainMenu::MainMenu() {
    cards_.push_back({"RANDOM", "A different layout every deployment. Expect anything.", {}});
    // One string each: drawCard wraps them to the card by measured width (#173). Lists take no serial comma (#1152).
    const char* const blurbs[MapGenerator::kLayoutCount] = {
        "Walled base: parade ground, barracks, motor pools, long ring road.",
        "Racked hall with long aisles, office annex and a container yard.",
        "Corridor grid, offices, cubicle floors and an open-air atrium.",
        "Brick streets, alleys, plazas, car parks and crossings.",
        "Container yard, two warehouses and a dock office on a quay.",
        "Walled grounds, a hedge maze and a manor with a basement.",
        "Tank farm, pipe racks, explosive drums and a control bunker.",
        "A long crossing: checkpoint, village, then a fortified compound.",
        "One building: hallways, offices, stores, a mess, barracks and lockers.",
    };
    for (int i = 0; i < MapGenerator::kLayoutCount; i++) {
        Rng rng(1000 + i * 77);
        MapLayout layout = MapGenerator::generate(rng, i);
        cards_.push_back({layout.name, blurbs[i], std::move(layout)});
    }
}

int MainMenu::cardAt(double mx, double my) const {
    const int i = listscroll::itemAt(mx - kStripX, mapScroll_, static_cast<int>(cards_.size()), kCardW, kCardGap, kStripW);
    if (i < 0) return -1;
    const double top = i == selected_ ? kCardY : kCardRestY - cards_[i].hoverLift;
    // Retain the resting bottom edge during lift, or a stationary cursor
    // there would repeatedly lose and regain hover.
    const double bottom = (i == selected_ ? kCardY : kCardRestY) + kCardH;
    return my >= top && my < bottom ? i : -1;
}

namespace {
// DEPLOY, SETTINGS, QUIT side by side.
double mainButtonX(int which) {
    return WIDTH / 2.0 - kButtonW * 1.5 - 10 + which * (kButtonW + 10);
}
} // namespace

bool MainMenu::overButton(double mx, double my, int which) const {
    return inside(mx, my, mainButtonX(which), kButtonY, kButtonW, kButtonH);
}

void MainMenu::lockedNotice(int kind, int id) {
    const int r = prog::requiredRank(kind, id);
    notice_ = prog::itemName(kind, id) + "  -  UNLOCKS AT RANK " + std::to_string(r) + "  (" + prog::rankName(r) + ")";
    noticeT_ = 2.2;
}

void MainMenu::randomizeLoadout(const Profile& profile) {
    Rng rng(static_cast<uint64_t>(GetTime() * 1000.0) + 7);
    std::vector<int> prim, sec;
    for (int i = 0; i < WEAPON_COUNT; i++) {
        if (profile.unlocked(prog::GUN, i)) {
            (def(i).primary ? prim : sec).push_back(i);   // (the starter guns are always open: neither list is empty)
        }
    }
    kit_.primary = prim[static_cast<size_t>(rng.nextInt(static_cast<int>(prim.size())))];
    kit_.secondary = sec[static_cast<size_t>(rng.nextInt(static_cast<int>(sec.size())))];
    for (int& u : kit_.utils) {
        u = rng.nextInt(4);
    }
    kit_.backpack = rng.nextInt(pack::COUNT);
    kit_.medkits = rng.nextInt(bal::MAX_MEDKITS + 1);
    kit_.mags[0] = 1 + rng.nextInt(6);
    kit_.mags[1] = 1 + rng.nextInt(4);
    kit_.boxes[0] = rng.nextInt(2);
    kit_.boxes[1] = 0;
    profile.sanitizeKit(kit_);   // a locked utility or pack drawn at random is taken out again
}

// ---- layout of the loadout tab ----
namespace {
constexpr double kColL = 50, kColLW = 330;
constexpr double kColC = 400, kColCW = 400;
constexpr double kColR = 820, kColRW = 330;
constexpr double kRowH = 40, kRowStep = 44;
constexpr double kPrimY = 178;
constexpr double kSecY = 480;
constexpr double kUtilY = 178, kUtilH = 68, kUtilStep = 72;   // five cards above the melee row
// Supplies under the stat bars: backpack, medkits, spare magazines, ammo boxes, then a summary line.
constexpr double kPackY = 512, kMedkitY = 536, kMagY = 560, kBoxY = 584, kSupplyInfoY = 631, kMedkitH = 22;
constexpr double kPackChipW = 72, kPackChipStep = 78;
double stepGroupX(int slot) { return kColC + 130 + slot * 130; }
// Hit boxes of a -/+ stepper: part 0 minus, 1 plus.
double stepBtnX(int slot, int part) { return stepGroupX(slot) + 32 + part * 50; }
// Suppressor badge for the chosen gun of a slot, on the same line as its PRIMARY / SECONDARY heading.
// It only reports what the gunsmith fitted: the can is a muzzle part, bought and screwed on there.
constexpr double kSuppW = 130, kSuppH = 20;
double suppChipX() { return kColL + kColLW - kSuppW; }
double suppChipY(int slot) { return slot == 0 ? 152 : kSecY - 28; }
constexpr double kMeleeY = 556, kMeleeH = 34, kMeleeStep = 38, kMeleeW = 161;   // two by two under the utilities
// The "YOUR KIT" summary: under the centre panel only, so it never lies over the gun lists in the left column.
constexpr double kKitX = kColC, kKitY = 666, kKitW = kColCW, kKitH = 54;

// The gun lists scroll when there are more guns than fit: list 0 primaries, 1 secondaries, 2 the gunsmith's guns.
// Each shows rows from its top down to its bottom (pixels); rows outside are not drawn or clicked.
constexpr double kListTop[3] = {kPrimY, kSecY, 188};
constexpr double kListBottom[3] = {kSecY - 36, 700, 684};
constexpr double kListStep[3] = {kRowStep, kRowStep, 54};
double listRowY(int list, int idx, double scroll) { return kListTop[list] + idx * kListStep[list] - scroll; }
bool listRowShown(int list, double y, double h) { return y >= kListTop[list] - 0.5 && y + h <= kListBottom[list] + 0.5; }
double listMaxScroll(int list, int count) {
    return std::max(0.0, count * kListStep[list] - (kListBottom[list] - kListTop[list]) - (kListStep[list] - (list == 2 ? 48 : kRowH)));
}

// Weapon ids of each group, in table order.
std::vector<int> group(bool primary) {
    std::vector<int> ids;
    for (int i = 0; i < WEAPON_COUNT; i++) {
        if (def(i).primary == primary) {
            ids.push_back(i);
        }
    }
    return ids;
}
} // namespace

// Time-of-day and weather pills under the map cards.
namespace {
constexpr double kPillY = 500, kPillH = 30, kPillW = 78, kPillGap = 8;
constexpr double kDifficultyY = 538, kDifficultyX = 155;
constexpr double kTimeX = 112, kWeatherX = 572;
}

MenuAction MainMenu::updateMapTab(double mx, double my) {
    const int n = static_cast<int>(cards_.size());
    const int kScrollKeepSel = static_cast<int>(cards_.size());
    auto clampScroll = [&] {
        mapScroll_ = listscroll::clampOffset(mapScroll_, kScrollKeepSel, kCardW, kCardGap, kStripW);
    };
    auto showSelected = [&] {
        mapScroll_ = listscroll::ensureVisible(mapScroll_, selected_, kScrollKeepSel, kCardW, kCardGap, kStripW);
    };
    // Scrollbar: click the track to jump, drag the thumb.
    const listscroll::Thumb th = listscroll::thumb(mapScroll_, kScrollKeepSel, kCardW, kCardGap, kStripW, kStripW);
    const bool overBar = inside(mx, my, kStripX, kBarY - 6, kStripW, kBarH + 12);
    hoverBar_ = overBar;
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && overBar) {
        const bool onThumb = mx >= kStripX + th.x && mx < kStripX + th.x + th.w;
        barGrab_ = onThumb ? mx - (kStripX + th.x) : th.w / 2;
        draggingBar_ = true;
    }
    if (draggingBar_) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            mapScroll_ = listscroll::offsetFromThumb(mx - kStripX - barGrab_, kScrollKeepSel, kCardW, kCardGap,
                                                     kStripW, kStripW);
            return MenuAction::None;
        }
        draggingBar_ = false;
    }
    const float wheel = GetMouseWheelMove();
    if (wheel != 0.0f) {
        mapScroll_ -= wheel * (kCardW + kCardGap);
        clampScroll();
    }
    hover_ = cardAt(mx, my);
    hoverPill_ = -1;
    for (int i = 0; i <= env::TIME_COUNT; i++) {
        if (inside(mx, my, kTimeX + i * (kPillW + kPillGap), kPillY, kPillW, kPillH)) {
            hoverPill_ = i;
        }
    }
    for (int i = 0; i <= env::WEATHER_COUNT; i++) {
        if (inside(mx, my, kWeatherX + i * (kPillW + kPillGap), kPillY, kPillW, kPillH)) {
            hoverPill_ = 10 + i;
        }
    }
    for (int i = 0; i < difficulty::LEVEL_COUNT; ++i) {
        if (inside(mx, my, kDifficultyX + i * (kPillW + kPillGap), kDifficultyY, kPillW, kPillH)) {
            hoverPill_ = 20 + i;
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                difficultySel_ = i;
                return MenuAction::None;
            }
        }
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && hoverPill_ >= 0) {
        (hoverPill_ < 10 ? timeSel_ : weatherSel_) = hoverPill_ < 10 ? hoverPill_ : hoverPill_ - 10;
        return MenuAction::SelectionChanged;   // rebuild the backdrop with the new sky
    }
    if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A)) {
        selected_ = (selected_ + n - 1) % n;
        showSelected();
        return MenuAction::SelectionChanged;
    }
    if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D)) {
        selected_ = (selected_ + 1) % n;
        showSelected();
        return MenuAction::SelectionChanged;
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && hover_ >= 0) {
        if (hover_ != selected_) {
            selected_ = hover_;
            return MenuAction::SelectionChanged;
        }
        return MenuAction::Play;
    }
    return MenuAction::None;
}

MenuAction MainMenu::updateLoadoutTab(double mx, double my, Profile& profile) {
    const std::vector<int> prim = group(true);
    const std::vector<int> sec = group(false);
    hoverWeapon_ = -1;
    hoverUtil_ = -1;
    hoverMedkit_ = -1;
    hoverPack_ = -1;
    for (int i = 0; i <= bal::MAX_MEDKITS; i++) {
        if (inside(mx, my, kColC + 130 + i * 56, kMedkitY, 50, kMedkitH)) {
            hoverMedkit_ = i;
        }
    }
    for (int i = 0; i < pack::COUNT; i++) {
        if (inside(mx, my, kColC + 130 + i * kPackChipStep, kPackY, kPackChipW, kMedkitH)) {
            hoverPack_ = i;
        }
    }
    for (int slot = 0; slot < 2; slot++) {
        for (int part = 0; part < 2; part++) {
            if (inside(mx, my, stepBtnX(slot, part), kMagY, 22, kMedkitH)) {
                hoverPack_ = 10 + slot * 2 + part;
            }
            if (inside(mx, my, stepBtnX(slot, part), kBoxY, 22, kMedkitH)) {
                hoverPack_ = 20 + slot * 2 + part;
            }
        }
    }
    hoverMelee_ = -1;
    for (int i = 0; i < MELEE_COUNT; i++) {
        if (inside(mx, my, kColR + (i % 2) * (kMeleeW + 8), kMeleeY + (i / 2) * kMeleeStep, kMeleeW, kMeleeH)) {
            hoverMelee_ = i;
        }
    }
    hoverRandom_ = inside(mx, my, kColR, 636, kColRW, 54) ? 1 : 0;
    for (int list : {0, 1}) {
        const std::vector<int>& ids = list == 0 ? prim : sec;
        // The wheel over a list scrolls it a row at a time.
        if (inside(mx, my, kColL, kListTop[list], kColLW, kListBottom[list] - kListTop[list])) {
            scrollGunList(list, testMouse_ ? 0.0 : -GetMouseWheelMove(), static_cast<int>(ids.size()));
        }
        for (size_t i = 0; i < ids.size(); i++) {
            const double y = listRowY(list, static_cast<int>(i), listScroll_[list]);
            if (listRowShown(list, y, kRowH) && inside(mx, my, kColL, y, kColLW, kRowH)) {
                hoverWeapon_ = ids[i];
            }
        }
    }
    for (int i = 0; i < UTIL_COUNT; i++) {
        if (inside(mx, my, kColR, kUtilY + i * kUtilStep, kColRW, kUtilH)) {
            hoverUtil_ = i;
        }
    }

    // The next gun the rank has unlocked, round the list.
    auto stepIn = [&profile](const std::vector<int>& ids, int cur, int dir) {
        auto it = std::find(ids.begin(), ids.end(), cur);
        int idx = it == ids.end() ? 0 : static_cast<int>(it - ids.begin());
        const int n = static_cast<int>(ids.size());
        for (int step = 0; step < n; step++) {
            idx = (idx + dir + n) % n;
            if (profile.unlocked(prog::GUN, ids[static_cast<size_t>(idx)])) {
                break;
            }
        }
        return ids[static_cast<size_t>(idx)];
    };
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) {
        kit_.primary = stepIn(prim, kit_.primary, -1);
    }
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) {
        kit_.primary = stepIn(prim, kit_.primary, 1);
    }
    if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A)) {
        kit_.secondary = stepIn(sec, kit_.secondary, -1);
    }
    if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D)) {
        kit_.secondary = stepIn(sec, kit_.secondary, 1);
    }
    if (IsKeyPressed(KEY_R)) {
        randomizeLoadout(profile);
    }
    if (kit_.primary != shownPrimary_ || kit_.secondary != shownSecondary_) {
        keepKitInView();   // a gun picked by key, at random or from a saved kit is scrolled into view
    }

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (hoverWeapon_ >= 0 && !profile.unlocked(prog::GUN, hoverWeapon_)) {
            lockedNotice(prog::GUN, hoverWeapon_);
        } else if (hoverMelee_ >= 0 && !profile.unlocked(prog::MELEE, hoverMelee_)) {
            lockedNotice(prog::MELEE, hoverMelee_);
        } else if (hoverUtil_ >= 0 && !profile.unlocked(prog::UTIL, hoverUtil_)) {
            lockedNotice(prog::UTIL, hoverUtil_);
        } else if (hoverPack_ >= 0 && hoverPack_ < pack::COUNT && !profile.unlocked(prog::BACKPACK, hoverPack_)) {
            lockedNotice(prog::BACKPACK, hoverPack_);
        } else if (hoverWeapon_ >= 0) {
            (def(hoverWeapon_).primary ? kit_.primary : kit_.secondary) = hoverWeapon_;
        } else if (hoverMedkit_ >= 0) {
            loadout::Loadout t = kit_;
            t.medkits = hoverMedkit_;
            if (pack::fits(t) || hoverMedkit_ < kit_.medkits) {
                kit_ = t;
            }
        } else if (hoverPack_ >= 0 && hoverPack_ < pack::COUNT) {
            kit_.backpack = hoverPack_;   // a smaller pack drops what no longer fits (sanitize below)
        } else if (hoverPack_ >= 10) {
            const bool boxes = hoverPack_ >= 20;
            const int slot = ((hoverPack_ - (boxes ? 20 : 10)) / 2);
            const int dir = (hoverPack_ % 2) ? 1 : -1;
            loadout::Loadout t = kit_;
            int& n = boxes ? t.boxes[slot] : t.mags[slot];
            n = std::max(0, std::min(boxes ? bal::MAX_BOXES : bal::MAX_MAGS, n + dir));
            if (dir < 0 || pack::fits(t)) {
                kit_ = t;
            }
        } else if (hoverMelee_ >= 0) {
            kit_.melee = hoverMelee_;
        } else if (hoverUtil_ >= 0) {
            // One more of that utility (right-click: one fewer). Past the first three, each takes a backpack slot.
            if (pack::utilityAdd(kit_, hoverUtil_) == pack::UtilityAdd::Available) ++kit_.utils[hoverUtil_];
        } else if (hoverRandom_) {
            randomizeLoadout(profile);
        }
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && hoverUtil_ >= 0) {
        kit_.utils[hoverUtil_] = std::max(0, kit_.utils[hoverUtil_] - 1);
    }
    // Nothing locked stays in the kit; a new gun can change what a magazine takes, a smaller pack holds less.
    profile.sanitizeKit(kit_);
    return MenuAction::None;
}

// Characters tab: rows are laid out in drawCharacterTab; these mirror them.
namespace {
constexpr double kCharX = 450;
constexpr double kUniY = 180, kUniW = 108, kUniH = 74, kUniStep = 116;
constexpr double kHelY = 288, kHelH = 34, kHelStep = 38;
constexpr double kNvgY = 552, kNvgH = 34, kNvgStep = 38;
constexpr double kCharW = 700;
// The look page: five rows of free options (skin, face, plate carrier, gloves, pack).
constexpr double kLookRowY[5] = {196, 300, 404, 508, 612};
constexpr double kLookH = 56;
constexpr int kLookCounts[5] = {cosmetics::kSkinCount, cosmetics::kFaceCount, cosmetics::kVestStyleCount,
                                cosmetics::kGloveCount, cosmetics::kPackCount};
double lookW(int row) { return (kCharW - 8.0 * (kLookCounts[row] - 1)) / kLookCounts[row]; }
double lookX(int row, int i) { return kCharX + i * (lookW(row) + 8); }
} // namespace

MenuAction MainMenu::updateCharacterTab(double mx, double my, Profile& profile) {
    const bool overFigure = inside(mx, my, 58, 190, 364, 454);
    if (!overFigure || !IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) charTurning_ = false;
    if (!overFigure || !IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)) charPanning_ = false;
    if (overFigure) {
        const Vector2 d = GetMouseDelta();
        if (charTurning_) charYaw_ += d.x * 0.014;
        if (charPanning_) {
            charPanX_ += d.x;
            charPanY_ += d.y;
        }
        if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) charTurning_ = true;
        if (IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE)) charPanning_ = true;
        // Scale about the cursor so the selected detail stays in view.
        const double zoom = std::clamp(charZoom_ * std::pow(1.15, GetMouseWheelMove()), 1.0, 5.0);
        const double scale = zoom / charZoom_;
        charPanX_ = std::clamp((240 + charPanX_ - mx) * scale + mx - 240, -160 * (zoom - 1), 160 * (zoom - 1));
        charPanY_ = std::clamp((636 + charPanY_ - my) * scale + my - 636, 0.0, 450 * (zoom - 1));
        charZoom_ = zoom;
    }
    if (inside(mx, my, 314, 164, 104, 22) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        charYaw_ = charPanX_ = charPanY_ = 0;
        charZoom_ = 1;
    }
    hoverCharTab_ = -1;
    for (int i = 0; i < 2; i++) {
        if (inside(mx, my, 60 + i * 78, 164, 72, 22)) {
            hoverCharTab_ = i;
        }
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && hoverCharTab_ >= 0) {
        charPage_ = hoverCharTab_;
        return MenuAction::None;
    }
    hoverCosmetic_ = -1;
    if (charPage_ == 1) {
        for (int row = 0; row < 5; row++) {
            for (int i = 0; i < kLookCounts[row]; i++) {
                if (inside(mx, my, lookX(row, i), kLookRowY[row], lookW(row), kLookH)) {
                    hoverCosmetic_ = 300 + row * 20 + i;
                }
            }
        }
        if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || hoverCosmetic_ < 0) {
            return MenuAction::None;
        }
        const int row = (hoverCosmetic_ - 300) / 20, i = (hoverCosmetic_ - 300) % 20;
        const int kinds[5] = {-1, prog::FACE, prog::VEST, prog::GLOVES, prog::PACK_STYLE};   // skin tone is always free
        if (kinds[row] >= 0 && !profile.unlocked(kinds[row], i)) {
            lockedNotice(kinds[row], i);
            return MenuAction::None;
        }
        int* fields[5] = {&profile.skin, &profile.face, &profile.vestStyle, &profile.gloves, &profile.pack};
        *fields[row] = i;
        return MenuAction::ProfileChanged;
    }
    for (int i = 0; i < cosmetics::kUniformCount; i++) {
        if (inside(mx, my, kCharX + i * kUniStep, kUniY, kUniW, kUniH)) {
            hoverCosmetic_ = i;
        }
    }
    for (int i = 0; i < cosmetics::kHelmetCount; i++) {
        if (inside(mx, my, kCharX, kHelY + i * kHelStep, kCharW, kHelH)) {
            hoverCosmetic_ = 100 + i;
        }
    }
    for (int i = 0; i < cosmetics::kNvgCount; i++) {
        if (inside(mx, my, kCharX, kNvgY + i * kNvgStep, kCharW, kNvgH)) {
            hoverCosmetic_ = 200 + i;
        }
    }
    if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || hoverCosmetic_ < 0) {
        return MenuAction::None;
    }
    const int kind = hoverCosmetic_ < 100 ? prog::UNIFORM : hoverCosmetic_ < 200 ? prog::HELMET : prog::NVG;
    const int item = hoverCosmetic_ % 100;
    if (!profile.unlocked(kind, item)) {
        lockedNotice(kind, item);
        return MenuAction::None;
    }
    bool ok = true;
    if (hoverCosmetic_ < 100) {
        profile.uniform = hoverCosmetic_;
    } else if (hoverCosmetic_ < 200) {
        ok = profile.buyOrEquipHelmet(hoverCosmetic_ - 100);
    } else {
        ok = profile.buyOrEquipNvg(hoverCosmetic_ - 200);
    }
    if (!ok) {
        notice_ = "NOT ENOUGH MONEY";
        noticeT_ = 1.6;
        return MenuAction::None;
    }
    return MenuAction::ProfileChanged;
}

// ---- gunsmith ----
//
// Left: every gun. Middle: the gun on the bench with what it is wearing and
// how that changes it. Right: the parts that fit it, by slot; click one to
// buy it and fit it, click a fitted one to take it off.

namespace {

constexpr double kSmithListX = 50, kSmithListW = 250, kSmithRowH = 54;
constexpr double kSmithStageX = 316, kSmithStageW = 834;

const char* const kRailNames[6] = {"TOP RAIL", "RIGHT RAIL", "LEFT RAIL", "UNDER RAIL", "MUZZLE", "MAGAZINE"};
constexpr double kRailRowH = 26, kRailMenuW = 250;
constexpr size_t kRailRows = static_cast<size_t>((HEIGHT - 60 - 10 - 30) / kRailRowH);
// The handguard side each clickable rail is (the top rail carries the optic).
constexpr int kSpotSide[6] = {-1, attach::SIDE_RIGHT, attach::SIDE_LEFT, attach::SIDE_BOTTOM, -1, -1};
constexpr int kSpotCount = 6;

// What can go on each rail: id > 0 a part to put there, id 0 take off what is in `slot`; skin >= 0 paints the part in
// `slot` with that finish (attach::skinDef). A menu number of 10 + slot is the menu of a fitted part (click it).
constexpr int kPartMenu = 10;
struct RailEntry {
    std::string label;
    int id;
    int slot;
    int skin = -1;
};

void addSkins(std::vector<RailEntry>& out, int slot) {
    for (int k = 0; k < attach::kSkinCount; k++) {
        out.push_back({std::string(k == 0 ? "FINISH: " : "") + attach::skinDef(k).name, 0, slot, k});
    }
}

std::vector<RailEntry> railEntries(int weapon, int spot, const attach::Fit& fit) {
    std::vector<RailEntry> out;
    if (spot >= kPartMenu) {
        const int slot = spot - kPartMenu;
        if (fit[slot] != attach::NONE) {
            out.push_back({std::string("REMOVE ") + attach::def(fit[slot]).name, 0, slot});
            addSkins(out, slot);
        }
        return out;
    }
    // What can go on this spot as the gun is fitted now (the rails it needs are there).
    auto parts = [&](attach::Slot slot) {
        for (int id = 1; id < attach::COUNT; id++) {
            if (attach::def(id).slot == slot && fit.canFit(weapon, id) && fit[slot] != id) {
                out.push_back({attach::def(id).name, id, slot});
            }
        }
    };
    const unsigned rails = fit.rails(weapon);
    if (spot == 0) {
        if (!(rails & attach::RAIL_TOP)) {
            parts(attach::MOUNT);   // no top rail: the optic mount is what goes here first
            return out;
        }
        // A gun with a red dot or scope of its own offers its stock sight as well as the open sights.
        out.push_back({attach::fits(weapon, attach::IRON_SIGHTS) ? "STOCK SIGHT" : "NO OPTIC", 0, attach::OPTIC});
        parts(attach::OPTIC);
        parts(attach::MAGNIFIER);
        if (fit[attach::MOUNT] != attach::NONE) {
            out.push_back({std::string("TAKE OFF ") + attach::def(fit[attach::MOUNT]).name, 0, attach::MOUNT});
        }
        return out;
    }
    if (spot == 4 || spot == 5) {
        const attach::Slot slot = spot == 4 ? attach::MUZZLE : attach::MAG;
        if (fit[slot] != attach::NONE) {
            out.push_back({std::string("TAKE OFF ") + attach::def(fit[slot]).name, 0, slot});
            addSkins(out, slot);
        }
        parts(slot);
        return out;
    }
    const int side = kSpotSide[spot];
    if (!attach::Fit::sideOnRails(side, rails)) {
        parts(attach::RAIL);   // no rail here: the handguard rail kit
        return out;
    }
    // (A laser, light or grip already on this rail is clicked on the gun to remove or repaint it.)
    parts(attach::LASER);
    parts(attach::LIGHT);
    if (side == attach::SIDE_BOTTOM) {
        parts(attach::GRIP);   // a foregrip goes under the handguard only
    }
    if (fit[attach::RAIL] != attach::NONE) {
        out.push_back({std::string("TAKE OFF ") + attach::def(fit[attach::RAIL]).name, 0, attach::RAIL});
    }
    return out;
}

// Can anything go on this spot of this gun as it is fitted (so its dot is shown)?
bool spotUsable(int weapon, int spot, const attach::Fit& fit) {
    return !railEntries(weapon, spot, fit).empty() || (spot == 0 && (fit.rails(weapon) & attach::RAIL_TOP));
}

// EFFECT OF THE PARTS (drawGunsmithTab): where its `count` lines are (two columns, as many rows as it takes), so the
// pointer can single one out and light up the bar it moves (#1155). False when the point is on none of them.
constexpr double kEffectX = kSmithStageX + 350, kEffectY = 546, kEffectColW = 236, kEffectW = 220, kEffectRowH = 18;
bool effectLineAt(int count, double mx, double my, int& line) {
    const size_t rows = std::max<size_t>((static_cast<size_t>(count) + 1) / 2, 1);
    const double rowH = rows > 6 ? 108.0 / rows : kEffectRowH;
    for (size_t i = 0; i < static_cast<size_t>(count); i++) {
        const double x = kEffectX + (i / rows) * kEffectColW, y = kEffectY + (i % rows) * rowH;
        if (inside(mx, my, x - 4, y - 13, kEffectW + 8, 17)) {
            line = static_cast<int>(i);
            return true;
        }
    }
    return false;
}

} // namespace

void MainMenu::keepKitInView() {
    for (int list : {0, 1}) {
        const std::vector<int> ids = group(list == 0);
        const int want = list == 0 ? kit_.primary : kit_.secondary;
        const auto it = std::find(ids.begin(), ids.end(), want);
        if (it != ids.end()) {
            showGunRow(list, static_cast<int>(it - ids.begin()), static_cast<int>(ids.size()));
        }
    }
    shownPrimary_ = kit_.primary;
    shownSecondary_ = kit_.secondary;
}

// Whether the kit summary strip lies over any of the loadout tab's two gun lists (tests).
bool MainMenu::kitStripCoversGunList() {
    for (int list = 0; list < 2; list++) {
        const bool overX = kKitX < kColL + kColLW && kColL < kKitX + kKitW;
        const bool overY = kKitY < kListBottom[list] && kListTop[list] < kKitY + kKitH;
        if (overX && overY) {
            return true;
        }
    }
    return false;
}

// A slim scroll bar at the right edge of a gun list that holds more rows than fit: where you are in the list.
void MainMenu::drawGunListBar(Canvas& g, int list, int count, double x) const {
    const double maxScroll = listMaxScroll(list, count);
    if (maxScroll <= 0) {
        return;
    }
    const double top = kListTop[list], h = kListBottom[list] - kListTop[list];
    const double thumbH = std::max(24.0, h * h / (h + maxScroll));
    const double thumbY = top + (h - thumbH) * std::clamp(listScroll_[list] / maxScroll, 0.0, 1.0);
    g.setColor(RGBA(255, 255, 255, 22));
    g.fillRoundRect(x, top, 4, h, 2, 2);
    g.setColor(RGBA(255, 214, 90, 200));
    g.fillRoundRect(x, thumbY, 4, thumbH, 2, 2);
}

void MainMenu::scrollGunList(int list, double rows, int count) {
    if (list < 0 || list > 2) {
        return;
    }
    listScroll_[list] = std::clamp(listScroll_[list] + rows * kListStep[list], 0.0, listMaxScroll(list, count));
}

void MainMenu::showGunRow(int list, int idx, int count) {
    const double h = list == 2 ? kSmithRowH - 6 : kRowH;
    const double y = listRowY(list, idx, listScroll_[list]);
    if (y < kListTop[list]) {
        listScroll_[list] -= kListTop[list] - y;
    } else if (y + h > kListBottom[list]) {
        listScroll_[list] += y + h - kListBottom[list];
    }
    listScroll_[list] = std::clamp(listScroll_[list], 0.0, listMaxScroll(list, count));
}

bool MainMenu::gunRowShown(int list, int idx, double& y) const {
    y = listRowY(list, idx, listScroll_[list]);
    return listRowShown(list, y, list == 2 ? kSmithRowH - 6 : kRowH);
}

bool MainMenu::lmbPressed() const { return testMouse_ ? testPressed_ : IsMouseButtonPressed(MOUSE_BUTTON_LEFT); }
bool MainMenu::lmbDown() const { return testMouse_ ? testDown_ : IsMouseButtonDown(MOUSE_BUTTON_LEFT); }
bool MainMenu::rmbPressed() const { return testMouse_ ? testRight_ : IsMouseButtonPressed(MOUSE_BUTTON_RIGHT); }

// Where the gun preview put the drag handles and the rail spots this frame (read by the next update).
template <class Handles>
void MainMenu::takeSmithHandles(const Handles& hd, const attach::Fit& fit) const {
    const bool rails = true;   // every gun wears the rails
    const bool turned = std::fabs(smithYaw_) > 1e-3 || std::fabs(smithPitch_) > 1e-3;
    // The slide handles only line up with a side-on view, so turning the gun hides them until it is reset.
    hasOpticHandle_ = rails && !turned && hd.hasOptic;
    hasLaserHandle_ = rails && !turned && hd.hasLaser;
    hasGripHandle_ = rails && !turned && hd.hasGrip;
    hasLightHandle_ = rails && !turned && hd.hasLight;
    hasMagHandle_ = rails && !turned && hd.hasMag;
    laserFar_ = hd.laserFar;
    lightFar_ = hd.lightFar;
    magHx_ = hd.mag.x;
    magHy_ = hd.mag.y;
    lightHx_ = hd.light.x;
    lightHy_ = hd.light.y;
    gripHx_ = hd.grip.x;
    gripHy_ = hd.grip.y;
    opticHx_ = hd.optic.x;
    opticHy_ = hd.optic.y;
    laserHx_ = hd.laser.x;
    laserHy_ = hd.laser.y;
    // Put hidden parts in a separate row below the preview. Horizontal
    // movement still maps to the same rail position as the model.
    auto farHandle = [](double& x, double& y) {
        x = std::clamp(x, kSmithStageX + 125, kSmithStageX + kSmithStageW - 40);
        y = 474;
    };
    if (laserFar_) farHandle(laserHx_, laserHy_);
    if (lightFar_) farHandle(lightHx_, lightHy_);
    if (hasLaserHandle_ && hasLightHandle_ && laserFar_ && lightFar_ && std::abs(laserHx_ - lightHx_) < 38) {
        const double mid = (laserHx_ + lightHx_) * 0.5;
        laserHx_ = mid - 19;
        lightHx_ = mid + 19;
    }
    const decltype(hd.optic)* const ends[6][2] = {{nullptr, nullptr}, {&hd.opticA, &hd.opticB}, {&hd.laserA, &hd.laserB},
                                                  {&hd.gripA, &hd.gripB}, {&hd.lightA, &hd.lightB}, {&hd.magA, &hd.magB}};
    for (int k = 1; k < 6; k++) {
        partAx_[k] = ends[k][0]->x;
        partAy_[k] = ends[k][0]->y;
        partBx_[k] = ends[k][1]->x;
        partBy_[k] = ends[k][1]->y;
    }
    pxPerCm_ = hd.pxPerCm;
    hasSpots_ = rails && hd.hasSpots;
    for (int i = 0; i < kSpotCount; i++) {
        spotX_[i] = hd.spot[i].x;
        spotY_[i] = hd.spot[i].y;
    }
    // A dot wherever something can go now: a rail the gun has (or a mount or rail kit for one it has not), the muzzle and
    // the magazine. Turned, the dots stay (they follow the gun).
    menuFit_ = fit;
    for (int i = 0; i < kSpotCount; i++) {
        spotShown_[i] = spotUsable(smithWeapon_, i, fit);
    }
}

// The gunsmith's stage: where drawGunsmithTab draws the gun.
constexpr double kSmithGunY = 345, kSmithGunLen = 540;

MenuAction MainMenu::gunsmithFrameForTest(const Game& game, Profile& profile, int weapon, double mx, double my,
                                          bool pressed, bool down, bool rightPressed) {
    tab_ = 3;
    smithWeapon_ = weapon;
    const Game::PreviewHandles hd = game.gunPreviewHandles(kSmithStageX + kSmithStageW / 2.0 + smithPanX_, kSmithGunY + smithPanY_,
                                                           kSmithGunLen, smithWeapon_, profile.fit[smithWeapon_], 0, true,
                                                           smithYaw_, smithPitch_, smithZoom_);
    takeSmithHandles(hd, profile.fit[smithWeapon_]);
    testMouse_ = true;
    testPressed_ = pressed;
    testDown_ = down;
    testRight_ = rightPressed;
    const MenuAction r = updateGunsmithTab(mx, my, profile);
    testMouse_ = false;
    return r;
}

double MainMenu::partDist(int mount, double mx, double my) const {
    double hx = 0, hy = 0;
    if (!smithHandle(mount, hx, hy)) {
        return 1e9;
    }
    // Hidden geometry must not intercept clicks on the visible side.
    if ((mount == 2 && laserFar_) || (mount == 4 && lightFar_)) {
        return std::hypot(mx - hx, my - hy);
    }
    // The nearer of its handle and the line along the part.
    const double ax = partAx_[mount], ay = partAy_[mount], bx = partBx_[mount], by = partBy_[mount];
    const double vx = bx - ax, vy = by - ay, len2 = vx * vx + vy * vy;
    const double u = len2 > 1e-9 ? std::max(0.0, std::min(1.0, ((mx - ax) * vx + (my - ay) * vy) / len2)) : 0.0;
    return std::min(std::hypot(mx - hx, my - hy), std::hypot(mx - (ax + vx * u), my - (ay + vy * u)));
}

bool MainMenu::smithHandle(int mount, double& x, double& y) const {
    const bool has[6] = {false, hasOpticHandle_, hasLaserHandle_, hasGripHandle_, hasLightHandle_, hasMagHandle_};
    const double hx[6] = {0, opticHx_, laserHx_, gripHx_, lightHx_, magHx_}, hy[6] = {0, opticHy_, laserHy_, gripHy_, lightHy_, magHy_};
    if (mount < 1 || mount > 5 || !has[mount]) {
        return false;
    }
    x = hx[mount];
    y = hy[mount];
    return true;
}

// ---- the dropdown and the purchase question ----
namespace {
// What was fitted before and is not now (taken off by the rules: no rail, no sight for the magnifier), for a notice.
std::string partsLost(const attach::Fit& before, const attach::Fit& after, int except) {
    std::string out;
    for (int s = 0; s < attach::SLOT_COUNT; s++) {
        if (s != except && before[s] != attach::NONE && before[s] != attach::IRON_SIGHTS && after[s] != before[s]) {
            out += (out.empty() ? "" : ", ") + std::string(attach::def(before[s]).name);
        }
    }
    return out.empty() ? out : out + " CAME OFF (STILL OWNED)";
}
constexpr double kConfirmW = 360, kConfirmH = 118;
constexpr double kConfirmX = kSmithStageX + kSmithStageW / 2.0 - kConfirmW / 2, kConfirmY = 330;
constexpr double kConfirmBtnW = 130, kConfirmBtnH = 32;
double confirmBtnX(bool buy) { return kConfirmX + (buy ? 34 : kConfirmW - 34 - kConfirmBtnW); }
constexpr double kConfirmBtnY = kConfirmY + kConfirmH - kConfirmBtnH - 16;
} // namespace

bool MainMenu::smithSpot(int spot, double& x, double& y) const {
    if (!hasSpots_ || spot < 0 || spot >= kSpotCount || !spotShown_[spot]) {
        return false;
    }
    x = spotX_[spot];
    y = spotY_[spot];
    return true;
}

std::vector<int> MainMenu::smithMenuIds() const {
    std::vector<int> ids;
    if (railMenu_ < 0) {
        return ids;
    }
    // The menu is read from the profile the last frame used (the test's or the game's): the bench gun's fit.
    for (const RailEntry& e : railEntries(smithWeapon_, railMenu_, menuFit_)) {
        ids.push_back(e.skin >= 0 ? 1000 + e.skin : e.id);
    }
    return ids;
}

bool MainMenu::smithMenuEntry(size_t i, double& x, double& y) const {
    if (railMenu_ < 0 || i < railFirst_ || i - railFirst_ >= kRailRows || i >= railEntries(smithWeapon_, railMenu_, menuFit_).size()) {
        return false;
    }
    x = railMenuX_ + kRailMenuW / 2;
    y = railMenuY_ + 24 + static_cast<double>(i - railFirst_) * kRailRowH + kRailRowH / 2;
    return true;
}

bool MainMenu::smithConfirmButton(bool buy, double& x, double& y) const {
    if (confirmId_ == 0) {
        return false;
    }
    x = confirmBtnX(buy) + kConfirmBtnW / 2;
    y = kConfirmBtnY + kConfirmBtnH / 2;
    return true;
}

void MainMenu::cancelHeld() {
    railMenu_ = -1;
    confirmId_ = 0;
    confirmSkin_ = -1;
    confirmSlot_ = confirmSpot_ = -1;
}

MenuAction MainMenu::fitPart(Profile& profile, int spot, int id) {
    attach::Fit& fitNow = profile.fit[smithWeapon_];
    const attach::Def& d = attach::def(id);
    if (!fitNow.canFit(smithWeapon_, id)) {
        notice_ = std::string(d.name) + (d.slot == attach::MAGNIFIER ? " NEEDS A RED DOT OR HOLO, AND NO SCOPE"
                                                                      : " HAS NO RAIL TO GO ON");
        noticeT_ = 2.0;
        return MenuAction::None;
    }
    // Room on this rail first, then the money.
    bool room = true;
    const attach::Fit next = smith::withPart(smithWeapon_, fitNow, d.slot, id, kSpotSide[spot], &room);
    if (!room) {
        notice_ = "NO ROOM ON THAT RAIL";
        noticeT_ = 1.8;
        return MenuAction::None;
    }
    if (!profile.ownsAttachment(id)) {
        if (!profile.unlocked(prog::ATTACH, id)) {
            lockedNotice(prog::ATTACH, id);
            return MenuAction::None;
        }
        if (profile.money < d.price) {
            notice_ = "NOT ENOUGH MONEY";
            noticeT_ = 1.6;
            return MenuAction::None;
        }
        profile.money -= d.price;
        profile.attOwned |= uint64_t{1} << id;
    }
    const attach::Fit before = fitNow;
    fitNow = next;
    fitNow.clampMounts(smithWeapon_);
    const std::string lost = partsLost(before, fitNow, d.slot);
    if (!lost.empty()) {
        notice_ = lost;
        noticeT_ = 2.6;
    }
    return MenuAction::ProfileChanged;
}

MenuAction MainMenu::updateGunsmithTab(double mx, double my, Profile& profile) {
    hoverSmithWeapon_ = -1;
    if (railMenu_ < 0 && inside(mx, my, kSmithListX, kListTop[2], kSmithListW, kListBottom[2] - kListTop[2])) {
        scrollGunList(2, testMouse_ ? 0.0 : -GetMouseWheelMove(), WEAPON_COUNT);
    }
    for (int i = 0; i < WEAPON_COUNT; i++) {
        const double y = listRowY(2, i, listScroll_[2]);
        if (listRowShown(2, y, kSmithRowH - 6) && inside(mx, my, kSmithListX, y, kSmithListW, kSmithRowH - 6)) {
            hoverSmithWeapon_ = i;
        }
    }
    // ---- rails: drag the parts along them; click a dot to put a part on it ----
    attach::Fit& fitNow = profile.fit[smithWeapon_];
    // A line of EFFECT OF THE PARTS under the pointer lights up the bar it moves (#1155); not under an open menu.
    hoverEffect_ = -1;
    if (railMenu_ < 0 && confirmId_ == 0) {
        int line = -1;
        if (effectLineAt(static_cast<int>(smith::changes(smith::handled(smithWeapon_, attach::Fit{}),
                                                         smith::handled(smithWeapon_, fitNow)).size()),
                         mx, my, line)) {
            hoverEffect_ = line;
        }
    }
    // ---- a purchase question is open: only BUY and CANCEL answer it ----
    if (confirmId_ != 0) {
        hoverConfirm_ = 0;
        for (bool buy : {true, false}) {
            if (inside(mx, my, confirmBtnX(buy), kConfirmBtnY, kConfirmBtnW, kConfirmBtnH)) {
                hoverConfirm_ = buy ? 1 : 2;
            }
        }
        if (rmbPressed() || (lmbPressed() && hoverConfirm_ == 2)) {
            cancelHeld();
            return MenuAction::None;
        }
        if (lmbPressed() && hoverConfirm_ == 1) {
            const int id = confirmId_, skin = confirmSkin_, slot = confirmSlot_, spot = confirmSpot_;
            cancelHeld();
            if (skin >= 0) {
                if (!profile.ownsSkin(id, skin) && !profile.unlocked(prog::FINISH, skin)) {
                    lockedNotice(prog::FINISH, skin);
                    return MenuAction::None;
                }
                if (!profile.buySkin(id, skin)) {
                    notice_ = "NOT ENOUGH MONEY";
                    noticeT_ = 1.6;
                    return MenuAction::None;
                }
                fitNow.skin[slot] = skin;
                return MenuAction::ProfileChanged;
            }
            return fitPart(profile, spot, id);
        }
        return MenuAction::None;
    }
    // ---- the dropdown ----
    hoverRailEntry_ = -1;
    hoverSpot_ = -1;
    if (hasSpots_) {
        for (int i = 0; i < kSpotCount; i++) {
            if (spotShown_[i] && std::hypot(mx - spotX_[i], my - spotY_[i]) < 14) {
                hoverSpot_ = i;
            }
        }
    } else {
        railMenu_ = -1;
    }
    if (railMenu_ >= 0) {
        const std::vector<RailEntry> entries = railEntries(smithWeapon_, railMenu_, fitNow);
        const size_t last = entries.size() - std::min(entries.size(), kRailRows);
        railFirst_ = std::min(railFirst_, last);
        if (last && !testMouse_) {
            const float wheel = GetMouseWheelMove();
            if (wheel < 0 && railFirst_ < last) ++railFirst_;
            if (wheel > 0 && railFirst_ > 0) --railFirst_;
        }
        for (size_t i = railFirst_; i < std::min(entries.size(), railFirst_ + kRailRows); i++) {
            if (inside(mx, my, railMenuX_, railMenuY_ + 24 + (i - railFirst_) * kRailRowH, kRailMenuW, kRailRowH)) {
                hoverRailEntry_ = static_cast<int>(i);
            }
        }
        if (lmbPressed()) {
            const int spot = railMenu_;
            railMenu_ = -1;   // picking a row, or a click anywhere else, shuts it
            if (hoverRailEntry_ < 0) {
                return MenuAction::None;
            }
            const RailEntry& e = entries[static_cast<size_t>(hoverRailEntry_)];
            if (e.skin >= 0) {
                const int part = fitNow[e.slot];
                if (!profile.ownsSkin(part, e.skin) && !profile.unlocked(prog::FINISH, e.skin)) {
                    lockedNotice(prog::FINISH, e.skin);
                    return MenuAction::None;
                }
                if (!profile.ownsSkin(part, e.skin)) {
                    confirmId_ = part;      // a finish not yet bought: ask first
                    confirmSkin_ = e.skin;
                    confirmSlot_ = e.slot;
                    return MenuAction::None;
                }
                fitNow.skin[e.slot] = e.skin;   // repaint the part
            } else if (e.id == 0) {
                const attach::Fit before = fitNow;
                fitNow.clearPart(e.slot);
                fitNow.clampMounts(smithWeapon_);
                const std::string lost = partsLost(before, fitNow, e.slot);
                if (!lost.empty()) {
                    notice_ = lost;
                    noticeT_ = 2.6;
                }
            } else if (!profile.unlocked(prog::ATTACH, e.id)) {
                lockedNotice(prog::ATTACH, e.id);
                return MenuAction::None;
            } else if (!profile.ownsAttachment(e.id) && attach::def(e.id).price > 0) {
                confirmId_ = e.id;          // not yet bought: ask first
                confirmSkin_ = -1;
                confirmSlot_ = e.slot;
                confirmSpot_ = spot;
                return MenuAction::None;
            } else if (fitPart(profile, spot, e.id) != MenuAction::ProfileChanged) {
                return MenuAction::None;   // no room (the notice says so)
            }
            fitNow.clampMounts(smithWeapon_);
            return MenuAction::ProfileChanged;
        }
        return MenuAction::None;
    }
    // A drag handle sitting on or near a rail's "+" wins the click, otherwise the rail menu would always open instead.
    bool handleCloser = false;
    if (hoverSpot_ >= 0 && dragMount_ == 0) {
        const double ds = std::hypot(mx - spotX_[hoverSpot_], my - spotY_[hoverSpot_]);
        auto closer = [&](bool has, double hx, double hy) { return has && std::hypot(mx - hx, my - hy) < std::min(18.0, ds + 0.01); };
        handleCloser = closer(hasOpticHandle_, opticHx_, opticHy_) || closer(hasLaserHandle_, laserHx_, laserHy_)
                || closer(hasGripHandle_, gripHx_, gripHy_) || closer(hasLightHandle_, lightHx_, lightHy_)
                || closer(hasMagHandle_, magHx_, magHy_);
        // On the body of a part, clearly nearer it than the dot: the part.
        for (int k = 1; k <= 5; k++) {
            handleCloser = handleCloser || partDist(k, mx, my) < std::min(10.0, ds - 3.0);
        }
        if (handleCloser) {
            hoverSpot_ = -1;
        }
    }
    if (lmbPressed() && hoverSpot_ >= 0) {
        railMenu_ = hoverSpot_;
        railMenuX_ = std::min(spotX_[hoverSpot_] + 16, static_cast<double>(WIDTH) - kRailMenuW - 10);
        railFirst_ = 0;
        const double rows = std::min(kRailRows, railEntries(smithWeapon_, hoverSpot_, fitNow).size());
        railMenuY_ = std::max(60.0, std::min(spotY_[hoverSpot_] - 20, 790.0 - 30 - rows * kRailRowH));   // (on screen: 60..790)
        return MenuAction::None;
    }
    // The view of the gun: right-drag turns it, middle-drag moves it, the wheel zooms, and a button resets.
    hoverViewReset_ = inside(mx, my, kSmithStageX + kSmithStageW - 150, 224, 130, 24);
    if (inside(mx, my, kSmithStageX, 160, kSmithStageW, 530)) {
        const float wheel = GetMouseWheelMove();
        if (wheel != 0.0f) {
            smithZoom_ = std::max(0.7, std::min(3.2, smithZoom_ * (1.0 + 0.12 * wheel)));
        }
        const Vector2 d = GetMouseDelta();
        if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
            smithYaw_ += d.x * 0.012;
            smithPitch_ = std::max(-0.7, std::min(0.9, smithPitch_ + d.y * 0.008));
        }
        if (IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)) {
            smithPanX_ = std::max(-220.0, std::min(220.0, smithPanX_ + d.x));
            smithPanY_ = std::max(-160.0, std::min(160.0, smithPanY_ + d.y));
        }
    }
    if (lmbPressed() && hoverViewReset_) {
        smithYaw_ = smithPitch_ = 0;
        smithZoom_ = 1;
        smithPanX_ = smithPanY_ = 0;
    }
    hoverStrip_ = inside(mx, my, kSmithStageX + kSmithStageW - 150, 190, 130, 28);
    if (lmbPressed() && hoverStrip_) {
        fitNow = attach::Fit{};   // every part off, mounts back to where the gun puts them
        if (attach::fits(smithWeapon_, attach::IRON_SIGHTS)) {
            fitNow[attach::OPTIC] = attach::IRON_SIGHTS;   // the M4 and the sniper rifle go back to their open sights
        }
        dragMount_ = 0;
        return MenuAction::ProfileChanged;
    }
    // Which slot each drag handle moves (1 optic, 2 laser, 3 foregrip, 4 flashlight, 5 magnifier).
    auto dragSlot = [](int mount) {
        return mount == 1 ? attach::OPTIC : mount == 2 ? attach::LASER : mount == 3 ? attach::GRIP
             : mount == 5 ? attach::MAGNIFIER : attach::LIGHT;
    };
    if (dragMount_ != 0) {
        if (lmbDown()) {
            // Whole notches along the rail; a part in the way is shoved along if it has room.
            const double slide = std::round(dragStartSlide_ + (mx - dragStartX_) / pxPerCm_);
            const attach::Fit before = fitNow;
            fitNow.slideTo(smithWeapon_, dragSlot(dragMount_), slide);
            bool changed = false;
            for (int slot : {attach::OPTIC, attach::MAGNIFIER, attach::LASER, attach::LIGHT, attach::GRIP}) {
                changed = changed || before.slideOf(slot) != fitNow.slideOf(slot);
            }
            return changed ? MenuAction::ProfileChanged : MenuAction::None;
        }
        // Let go without having moved: it was a click on the part, so offer to remove or repaint it.
        if (std::hypot(mx - dragStartX_, my - dragStartY_) < 4.0) {
            const int slot = dragSlot(dragMount_);
            railMenu_ = kPartMenu + slot;
            railMenuX_ = std::min(mx + 16, static_cast<double>(WIDTH) - kRailMenuW - 10);
            railFirst_ = 0;
            const double rows = std::min(kRailRows, railEntries(smithWeapon_, railMenu_, fitNow).size());
            railMenuY_ = std::max(60.0, std::min(my - 20, 790.0 - 30 - rows * kRailRowH));
        }
        dragMount_ = 0;
        return MenuAction::ProfileChanged;
    }
    if (lmbPressed()) {
        // Whichever part is nearest the mouse (within reach) is the one picked up: its handle, or anywhere along it
        // (the handle sits at a laser's or light's lens, so a press on the back of the module missed it before).
        int pick = 0;
        double best = 26;   // a generous reach: the part itself is clicked, not only its dot
        for (int k = 1; k <= 5; k++) {
            const double d = partDist(k, mx, my);
            if (d < best) {
                best = d;
                pick = k;
            }
        }
        if (pick != 0) {
            dragMount_ = pick;
            dragStartX_ = mx;
            dragStartY_ = my;
            dragStartSlide_ = fitNow.slideOf(dragSlot(pick));
            return MenuAction::None;
        }
    }
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) {
        smithWeapon_ = (smithWeapon_ + WEAPON_COUNT - 1) % WEAPON_COUNT;
        showGunRow(2, smithWeapon_, WEAPON_COUNT);
    }
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) {
        smithWeapon_ = (smithWeapon_ + 1) % WEAPON_COUNT;
        showGunRow(2, smithWeapon_, WEAPON_COUNT);
    }
    if (!lmbPressed()) {
        return MenuAction::None;
    }
    if (hoverSmithWeapon_ >= 0) {
        railMenu_ = -1;
        smithWeapon_ = hoverSmithWeapon_;
    }
    return MenuAction::None;
}

void MainMenu::drawGunsmithTab(Canvas& g, double time, const Profile& profile, const Game& game) const {
    const attach::Fit& fit = profile.fit[smithWeapon_];
    const WeaponDef& base = def(smithWeapon_);

    // The guns.
    panel(g, kSmithListX - 8, 160, kSmithListW + 16, 530, 16, 170);
    g.setFont(13, true);
    g.setColor(kGold);
    g.drawString("GUNS", kSmithListX + 8, 180);
    drawGunListBar(g, 2, WEAPON_COUNT, kSmithListX + kSmithListW + 1);
    for (int i = 0; i < WEAPON_COUNT; i++) {
        const double y = listRowY(2, i, listScroll_[2]);
        if (!listRowShown(2, y, kSmithRowH - 6)) {
            continue;
        }
        const bool sel = i == smithWeapon_;
        const bool hot = i == hoverSmithWeapon_;
        panel(g, kSmithListX, y, kSmithListW, kSmithRowH - 6, 10, sel ? 215 : hot ? 190 : 130);
        if (sel) {
            g.setColor(kGold);
            g.setStroke(2);
            g.drawRoundRect(kSmithListX, y, kSmithListW, kSmithRowH - 6, 10, 10);
            g.setStroke(1);
        }
        g.setFont(14, true);
        g.setColor(sel ? RGBA(255, 214, 90) : pal::White);
        g.drawString(def(i).name, kSmithListX + 14, y + 22);
        g.setFont(11, false);
        g.setColor(RGBA(255, 255, 255, 130));
        int worn = 0;
        for (int s = 0; s < attach::SLOT_COUNT; s++) {
            worn += profile.fit[i][s] != attach::NONE && profile.fit[i][s] != attach::IRON_SIGHTS;
        }
        g.drawString(std::string(def(i).primary ? "PRIMARY" : "SIDEARM") + (worn ? "   -   " + std::to_string(worn) + " FITTED" : ""),
                     kSmithListX + 14, y + 38);
        if (kit_.primary == i || kit_.secondary == i) {
            g.setColor(kGold);
            g.setFont(11, true);
            rightAligned(g, "IN LOADOUT", kSmithListX + kSmithListW - 12, y + 22);
        }
    }

    // The bench.
    panel(g, kSmithStageX, 160, kSmithStageW, 530, 16, 170);
    g.fillVerticalGradient(kSmithStageX + 8, 168, kSmithStageW - 16, 300, RGBA(255, 255, 255, 12), RGBA(0, 0, 0, 60));
    g.setFont(26, true);
    g.setColor(pal::White);
    g.drawString(base.name, kSmithStageX + 24, 204);
    g.setFont(12, false);
    g.setColor(RGBA(255, 255, 255, 140));
    // (Up to the STRIP ALL PARTS / RESET VIEW buttons on the right.)
    g.drawString(textfit::fit(base.blurb, kSmithStageW - 200, [&](const std::string& s) { return g.stringWidth(s); }),
                 kSmithStageX + 24, 226);
    g.setColor(RGBA(0, 0, 0, 90));
    g.fillOval(kSmithStageX + kSmithStageW / 2.0 - 190, 428, 380, 26);
    {
        // Take everything off the gun in one go.
        bool any = false;
        for (int s = 0; s < attach::SLOT_COUNT; s++) {
            any = any || (fit[s] != attach::NONE && fit[s] != attach::IRON_SIGHTS);
        }
        any = any || (attach::fits(smithWeapon_, attach::IRON_SIGHTS) && fit[attach::OPTIC] != attach::IRON_SIGHTS);
        g.setColor(any ? RGBA(255, 255, 255, hoverStrip_ ? 70 : 34) : RGBA(255, 255, 255, 14));
        g.fillRoundRect(kSmithStageX + kSmithStageW - 150, 190, 130, 28, 10, 10);
        g.setFont(11, true);
        g.setColor(any ? pal::White : RGBA(255, 255, 255, 90));
        centered(g, "STRIP ALL PARTS", kSmithStageX + kSmithStageW - 85, 209);
        // Put the view back after turning, moving or zooming it.
        const bool moved = std::fabs(smithYaw_) > 1e-3 || std::fabs(smithPitch_) > 1e-3 || std::fabs(smithZoom_ - 1) > 1e-3
                || std::fabs(smithPanX_) > 0.5 || std::fabs(smithPanY_) > 0.5;
        g.setColor(moved ? RGBA(255, 255, 255, hoverViewReset_ ? 70 : 34) : RGBA(255, 255, 255, 14));
        g.fillRoundRect(kSmithStageX + kSmithStageW - 150, 224, 130, 24, 10, 10);
        g.setFont(11, true);
        g.setColor(moved ? pal::White : RGBA(255, 255, 255, 90));
        centered(g, "RESET VIEW", kSmithStageX + kSmithStageW - 85, 240);
        g.setFont(11, false);
        g.setColor(RGBA(255, 255, 255, 110));
        centered(g, padPrompts() ? "X + STICK TURN    Y + STICK MOVE    RIGHT STICK ZOOM" : "RIGHT-DRAG TURN    MIDDLE-DRAG MOVE    WHEEL ZOOM", kSmithStageX + kSmithStageW / 2.0, 676);
    }
    const bool rails = true;   // every gun wears the rails
    g.setClip(kSmithStageX + 4, 256, kSmithStageW - 8, 430);   // a zoomed or moved gun stays inside its stage
    const Game::PreviewHandles hd = game.drawGunPreview(g, kSmithStageX + kSmithStageW / 2.0 + smithPanX_, kSmithGunY + smithPanY_,
                                                         kSmithGunLen, smithWeapon_, fit, time, rails, smithYaw_, smithPitch_,
                                                         smithZoom_);
    g.clearClip();
    takeSmithHandles(hd, fit);
    if (hasSpots_) {
        // The places you can click: a dot on each rail (or where a mount or rail kit would go), the muzzle, the magazine.
        for (int i = 0; i < kSpotCount; i++) {
            if (!spotShown_[i]) {
                continue;
            }
            const bool hot = hoverSpot_ == i || railMenu_ == i;
            const double pulse = 0.5 + 0.5 * std::sin(time * 3.0 + i);
            const double rr = hot ? 9.0 : 6.5 + pulse;
            g.setColor(RGBA(255, 196, 60, hot ? 90 : 45));
            g.fillOval(spotX_[i] - rr - 4, spotY_[i] - rr - 4, (rr + 4) * 2, (rr + 4) * 2);
            g.setColor(RGBA(255, 206, 80, hot ? 255 : 220));
            g.fillOval(spotX_[i] - rr, spotY_[i] - rr, rr * 2, rr * 2);
            g.setColor(RGBA(30, 24, 10, 220));
            g.setStroke(1.5);
            g.drawOval(spotX_[i] - rr, spotY_[i] - rr, rr * 2, rr * 2);
            g.setStroke(1);
        }
        if (hoverSpot_ >= 0 && railMenu_ < 0) {
            g.setFont(11, true);
            g.setColor(RGBA(255, 255, 255, 220));
            g.drawString(kRailNames[hoverSpot_], spotX_[hoverSpot_] + 16, spotY_[hoverSpot_] + 4);
        }
    }
    if (rails) {
        if ((hasLaserHandle_ && laserFar_) || (hasLightHandle_ && lightFar_)) {
            g.setColor(RGBA(12, 18, 24, 235));
            g.fillRoundRect(kSmithStageX + 16, 455, kSmithStageW - 32, 38, 8, 8);
            g.setFont(11, true);
            g.setColor(RGBA(215, 223, 230));
            g.drawString("FAR SIDE", kSmithStageX + 28, 472);
            g.setFont(9, false);
            g.drawString("L LASER  F LIGHT", kSmithStageX + 28, 484);
        }
        auto handle = [&](double x, double y, RGBA c, bool active, const char* label = nullptr) {
            g.setColor(c.withAlpha(active ? 120 : 70));
            g.fillOval(x - 15, y - 15, 30, 30);
            g.setColor(c);
            g.setStroke(2);
            g.drawOval(x - 9, y - 9, 18, 18);
            g.setStroke(1);
            if (label) {
                g.setFont(11, true);
                centered(g, label, x, y + 4);
            } else {
                g.fillOval(x - 3, y - 3, 6, 6);
            }
        };
        if (hasOpticHandle_) {
            handle(opticHx_, opticHy_, RGBA(120, 200, 255), dragMount_ == 1);
        }
        if (hasGripHandle_) {
            handle(gripHx_, gripHy_, RGBA(150, 240, 130), dragMount_ == 3);
        }
        if (hasLaserHandle_) {
            handle(laserHx_, laserHy_, RGBA(255, 120, 100), dragMount_ == 2, laserFar_ ? "L" : nullptr);
        }
        if (hasLightHandle_) {
            handle(lightHx_, lightHy_, RGBA(255, 236, 160), dragMount_ == 4, lightFar_ ? "F" : nullptr);
        }
        if (hasMagHandle_) {
            handle(magHx_, magHy_, RGBA(190, 160, 255), dragMount_ == 5);
        }
    }
    {
        // What to do, in words.
        const std::string hint = padPrompts()
                ? "A ON A DOT FITS A PART. A ON A FITTED PART: FINISHES OR REMOVE. HOLD A TO SLIDE IT ALONG ITS RAIL."
                : "CLICK A DOT TO FIT A PART. CLICK A FITTED PART FOR FINISHES OR TO REMOVE IT. DRAG IT ALONG ITS RAIL.";
        const RGBA hintCol(255, 255, 255, 150);
        g.setFont(11, true);
        g.setColor(hintCol);
        const std::vector<std::string> hintLines =
                textfit::wrap(hint, kSmithStageW - 200, 2, [&](const std::string& s) { return g.stringWidth(s); });
        for (size_t k = 0; k < hintLines.size(); k++) {
            g.drawString(hintLines[k], kSmithStageX + 24, 250 + 14.0 * k);
        }
        if (noticeT_ > 0 && !notice_.empty()) {
            g.setFont(13, true);
            g.setColor(RGBA(255, 110, 90, static_cast<int>(255 * std::min(1.0, noticeT_))));
            g.drawString(notice_, kSmithStageX + 24, 260 + 14.0 * hintLines.size());   // under the hint, however many lines
        }
    }

    // The part under the pointer in a rail menu, fitted (or taken off) in a copy of the fit: what buying or fitting it
    // would do, shown on the bars and beside the menu before anything is paid.
    bool previewing = false, previewRoom = true;
    attach::Fit previewFit = fit;
    if (railMenu_ >= 0 && hoverRailEntry_ >= 0) {
        const std::vector<RailEntry> entries = railEntries(smithWeapon_, railMenu_, fit);
        if (static_cast<size_t>(hoverRailEntry_) < entries.size() && entries[static_cast<size_t>(hoverRailEntry_)].skin < 0) {
            const RailEntry& e = entries[static_cast<size_t>(hoverRailEntry_)];
            const int side = railMenu_ < kSpotCount ? kSpotSide[railMenu_] : -1;
            previewFit = smith::withPart(smithWeapon_, fit, e.slot, e.id, side, &previewRoom);
            previewing = previewRoom;
        }
    }
    const WeaponDef nowGun = smith::handled(smithWeapon_, fit);
    const WeaponDef nextGun = smith::handled(smithWeapon_, previewFit);
    // What the fitted parts change from the stock gun: the lines of EFFECT OF THE PARTS, and the bars' green and red.
    const WeaponDef stockGun = smith::handled(smithWeapon_, attach::Fit{});
    const std::vector<smith::Change> lines = smith::changes(stockGun, nowGun);
    const smith::Bars stockBars = smith::bars(smithWeapon_, stockGun);
    // The bar the line of EFFECT OF THE PARTS under the pointer moves (#1155).
    const int litBar = hoverEffect_ >= 0 && static_cast<size_t>(hoverEffect_) < lines.size()
                     ? effectBar(lines[static_cast<size_t>(hoverEffect_)].label) : -1;

    // The gun's bars: the stock gun in the bar's colour with what the parts moved in green and red and, while a part
    // in a menu is hovered, that part's gain in green and its loss in red.
    g.setFont(13, true);
    g.setColor(kGold);
    g.drawString(previewing ? "THE GUN (PREVIEW)" : "THE GUN", kSmithStageX + 24, 520);
    {
        const smith::Bars cur = smith::bars(smithWeapon_, nowGun);
        const smith::Bars nxt = smith::bars(smithWeapon_, nextGun);
        const RGBA cols[smith::BAR_COUNT] = {RGBA(255, 96, 70), RGBA(120, 220, 120), RGBA(90, 190, 255),
                                             RGBA(255, 190, 60), RGBA(230, 230, 230), RGBA(190, 140, 255)};
        const double bx = kSmithStageX + 24 + 96, bw = 204;
        for (int k = 0; k < smith::BAR_COUNT; k++) {
            const double y = 530 + 18.0 * k;
            const double c = std::max(0.0, std::min(1.0, cur.v[k]));
            const double n = previewing ? std::max(0.0, std::min(1.0, nxt.v[k])) : c;
            const double b = std::max(0.0, std::min(1.0, stockBars.v[k]));
            const bool lit = k == litBar;
            g.setFont(12, false);
            g.setColor(lit ? pal::White : RGBA(255, 255, 255, 170));
            g.drawString(smith::barName(k), kSmithStageX + 24, y + 11);
            g.setColor(RGBA(255, 255, 255, 34));
            g.fillRoundRect(bx, y + 2, bw, 10, 5, 5);
            if (previewing) {
                g.setColor(cols[k]);
                g.fillRoundRect(bx, y + 2, std::max(8.0, bw * std::min(c, n)), 10, 5, 5);
                if (std::fabs(n - c) > 1e-3) {
                    g.setColor(n > c ? RGBA(120, 230, 140) : RGBA(255, 110, 90));
                    g.fillRect(bx + bw * std::min(c, n), y + 2, std::max(2.0, bw * std::fabs(n - c)), 10);
                }
            } else {
                // The stock gun's value, then what the parts did to it (#1155).
                g.setColor(cols[k]);
                g.fillRoundRect(bx, y + 2, std::max(8.0, bw * b), 10, 5, 5);
                if (std::fabs(c - b) > 1e-3) {
                    g.setColor(c > b ? RGBA(120, 230, 140) : RGBA(255, 110, 90));
                    g.fillRect(bx + bw * std::min(b, c), y + 2, std::max(2.0, bw * std::fabs(c - b)), 10);
                }
            }
            if (lit) {
                g.setColor(kGold);
                g.setStroke(1.5);
                g.drawRoundRect(bx - 2, y, bw + 4, 14, 7, 7);
                g.setStroke(1);
            }
        }
    }

    const WeaponDef& shown = previewing ? nextGun : nowGun;
    const double hp = bal::typeStats(static_cast<int>(EnemyType::Rifleman)).health;
    const int hits = static_cast<int>(std::ceil(hp / shown.damage));
    g.setFont(12, true);
    g.setColor(kGold);
    g.drawString("RIFLEMAN   /   BODY HITS TO KILL   " + std::to_string(hits)
                 + (shown.pellets > 1 ? " PELLETS" : ""), kSmithStageX + 24, 652);

    // What the fitted parts change from the stock gun: two columns, every line shown. The line under the pointer is
    // singled out, and with it the bar it moves (#1155).
    const double listX = kEffectX;
    g.setFont(13, true);
    g.setColor(kGold);
    g.drawString("EFFECT OF THE PARTS", listX, 520);
    if (lines.empty()) {
        g.setFont(13, false);
        g.setColor(RGBA(255, 255, 255, 120));
        g.drawString("Nothing fitted. Click a gold dot on the gun", listX, 546);
        g.drawString("to fit a part.", listX, 564);
    }
    const size_t rows = (lines.size() + 1) / 2;
    const double rowH = rows > 6 ? 108.0 / rows : kEffectRowH;   // (at most twelve lines today; a longer list packs tighter)
    for (size_t i = 0; i < lines.size(); i++) {
        const double x = listX + (i / std::max<size_t>(rows, 1)) * kEffectColW;
        const double y = kEffectY + (i % std::max<size_t>(rows, 1)) * rowH;
        const bool hot = static_cast<int>(i) == hoverEffect_;
        if (hot) {
            g.setColor(RGBA(255, 255, 255, 34));
            g.fillRoundRect(x - 4, y - 13, kEffectW + 8, 17, 5, 5);
        }
        g.setFont(12, false);
        g.setColor(hot ? pal::White : RGBA(255, 255, 255, 170));
        g.drawString(lines[i].label, x, y);
        g.setFont(13, true);
        g.setColor(lines[i].good > 0 ? RGBA(120, 230, 140) : lines[i].good < 0 ? RGBA(255, 130, 100) : pal::White);
        rightAligned(g, lines[i].value, x + 220, y);
    }

    if (railMenu_ >= 0) {
        const std::vector<RailEntry> entries = railEntries(smithWeapon_, railMenu_, fit);
        panel(g, railMenuX_, railMenuY_, kRailMenuW, 30 + std::min(kRailRows, entries.size()) * kRailRowH, 10, 245);
        g.setFont(12, true);
        g.setColor(kGold);
        g.drawString(railMenu_ >= kPartMenu ? attach::def(fit[railMenu_ - kPartMenu]).name : kRailNames[railMenu_],
                     railMenuX_ + 12, railMenuY_ + 19);
        const size_t end = std::min(entries.size(), railFirst_ + kRailRows);
        if (entries.size() > kRailRows) {
            rightAligned(g, "SCROLL " + std::to_string(railFirst_ + 1) + "-" + std::to_string(end)
                         + "/" + std::to_string(entries.size()), railMenuX_ + kRailMenuW - 10, railMenuY_ + 19);
        }
        for (size_t i = railFirst_; i < end; i++) {
            const RailEntry& e = entries[i];
            const double y = railMenuY_ + 24 + (i - railFirst_) * kRailRowH;
            const bool hot = hoverRailEntry_ == static_cast<int>(i);
            if (hot) {
                g.setColor(RGBA(255, 255, 255, 40));
                g.fillRoundRect(railMenuX_ + 4, y, kRailMenuW - 8, kRailRowH - 2, 6, 6);
            }
            const bool here = e.skin >= 0 ? fit.skin[e.slot] == e.skin
                    : e.id > 0 && fit[e.slot] == e.id
                            && (!attach::Fit::railSlot(e.slot) || fit.sideOf(e.slot) == kSpotSide[railMenu_]);
            g.setFont(11, true);
            g.setColor(here ? RGBA(255, 214, 90) : e.id <= 0 && e.skin < 0 ? RGBA(255, 255, 255, 160) : pal::White);
            g.drawString(e.label, railMenuX_ + 12, y + 17);
            if (e.skin >= 0) {
                // A swatch of the finish.
                const attach::Skin& k = attach::skinDef(e.skin);
                const unsigned c = e.skin == 0 ? 0x8a8e96u : k.base;
                g.setColor(RGBA(static_cast<int>((c >> 16) & 255), static_cast<int>((c >> 8) & 255), static_cast<int>(c & 255)));
                g.fillRoundRect(railMenuX_ + kRailMenuW - 34, y + 5, 22, 14, 4, 4);
                if (k.camo) {
                    g.setColor(RGBA(static_cast<int>((k.a >> 16) & 255), static_cast<int>((k.a >> 8) & 255), static_cast<int>(k.a & 255)));
                    g.fillRoundRect(railMenuX_ + kRailMenuW - 30, y + 8, 8, 6, 3, 3);
                    g.setColor(RGBA(static_cast<int>((k.b >> 16) & 255), static_cast<int>((k.b >> 8) & 255), static_cast<int>(k.b & 255)));
                    g.fillRoundRect(railMenuX_ + kRailMenuW - 22, y + 10, 7, 5, 2, 2);
                }
                // Its price for this part, or that it is already bought.
                const bool owned = profile.ownsSkin(fit[e.slot], e.skin);
                const bool locked = !owned && !profile.unlocked(prog::FINISH, e.skin);
                g.setFont(10, true);
                g.setColor(locked ? RGBA(255, 255, 255, 110) : owned ? RGBA(120, 230, 140)
                                  : profile.money >= bal::SKIN_PRICE ? pal::White : RGBA(255, 110, 90));
                rightAligned(g, locked ? "RANK " + std::to_string(prog::requiredRank(prog::FINISH, e.skin))
                                       : owned ? (e.skin == 0 ? "FREE" : "OWNED") : money(bal::SKIN_PRICE),
                             railMenuX_ + kRailMenuW - 40, y + 17);
            }
            if (e.id > 0) {
                g.setFont(11, true);
                if (here) {
                    g.setColor(kGold);
                    rightAligned(g, "FITTED", railMenuX_ + kRailMenuW - 12, y + 17);
                } else if (profile.ownsAttachment(e.id)) {
                    g.setColor(RGBA(120, 230, 140));
                    rightAligned(g, "OWNED", railMenuX_ + kRailMenuW - 12, y + 17);
                } else if (!profile.unlocked(prog::ATTACH, e.id)) {
                    g.setColor(RGBA(255, 255, 255, 110));
                    rightAligned(g, "RANK " + std::to_string(prog::requiredRank(prog::ATTACH, e.id)), railMenuX_ + kRailMenuW - 12, y + 17);
                } else {
                    g.setColor(profile.money >= attach::def(e.id).price ? pal::White : RGBA(255, 110, 90));
                    rightAligned(g, money(attach::def(e.id).price), railMenuX_ + kRailMenuW - 12, y + 17);
                }
            }
        }
    }
    if (railMenu_ >= 0 && hoverRailEntry_ >= 0 && (previewing || !previewRoom)) {
        // Beside the menu, what the hovered part would change: the pros in green, the cons in red.
        const RailEntry e = railEntries(smithWeapon_, railMenu_, fit)[static_cast<size_t>(hoverRailEntry_)];
        const std::vector<smith::Change> delta = smith::changes(nowGun, nextGun);
        constexpr double kW = 210;
        const double h = 30 + 16.0 * std::max<size_t>(delta.size(), 1);
        const double px = railMenuX_ + kRailMenuW + 6 + kW <= WIDTH - 10 ? railMenuX_ + kRailMenuW + 6 : railMenuX_ - kW - 6;
        const double py = std::max(60.0, std::min(railMenuY_ + 24 + (hoverRailEntry_ - static_cast<int>(railFirst_)) * kRailRowH - 4, 790.0 - h));
        panel(g, px, py, kW, h, 10, 245);
        g.setFont(11, true);
        g.setColor(kGold);
        g.drawString(e.id == attach::NONE ? "IF TAKEN OFF" : "IF FITTED", px + 12, py + 18);
        if (!previewRoom) {
            g.setColor(RGBA(255, 110, 90));
            g.drawString("NO ROOM ON THAT RAIL", px + 12, py + 36);
        } else if (delta.empty()) {
            g.setFont(11, false);
            g.setColor(RGBA(255, 255, 255, 150));
            g.drawString("NO CHANGE TO THE NUMBERS", px + 12, py + 36);
        }
        for (size_t i = 0; previewRoom && i < delta.size(); i++) {
            const double y = py + 36 + 16.0 * i;
            g.setFont(11, true);
            g.setColor(delta[i].good > 0 ? RGBA(120, 230, 140) : RGBA(255, 130, 100));
            g.drawString(std::string(delta[i].good > 0 ? "+ " : "- ") + delta[i].label, px + 12, y);
            rightAligned(g, delta[i].value, px + kW - 12, y);
        }
    }
    if (railMenu_ >= 0 && hoverRailEntry_ >= 0) {
        // What the part under the pointer is, below the menu's gun.
        const std::vector<RailEntry> entries = railEntries(smithWeapon_, railMenu_, fit);
        if (static_cast<size_t>(hoverRailEntry_) < entries.size() && entries[static_cast<size_t>(hoverRailEntry_)].id > 0) {
            g.setFont(12, false);
            g.setColor(RGBA(255, 255, 255, 200));
            g.drawString(attach::def(entries[static_cast<size_t>(hoverRailEntry_)].id).blurb, kSmithStageX + 24, 652);
        }
    }
    if (confirmId_ != 0) {
        // The purchase question: nothing is paid until BUY.
        g.setColor(RGBA(0, 0, 0, 120));
        g.fillRect(kSmithStageX, 160, kSmithStageW, 530);
        panel(g, kConfirmX, kConfirmY, kConfirmW, kConfirmH, 12, 250);
        const int price = confirmSkin_ >= 0 ? bal::SKIN_PRICE : attach::def(confirmId_).price;
        const std::string what = confirmSkin_ >= 0
                ? std::string(attach::skinDef(confirmSkin_).name) + " FOR THE " + attach::def(confirmId_).name
                : std::string(attach::def(confirmId_).name);
        g.setFont(14, true);
        g.setColor(pal::White);
        centered(g, "BUY " + what + "?", kConfirmX + kConfirmW / 2, kConfirmY + 30);
        g.setFont(13, true);
        g.setColor(profile.money >= price ? kGold : RGBA(255, 110, 90));
        centered(g, money(price) + "   (YOU HAVE " + money(profile.money) + ")", kConfirmX + kConfirmW / 2, kConfirmY + 54);
        for (bool buy : {true, false}) {
            const bool hot = hoverConfirm_ == (buy ? 1 : 2);
            g.setColor(buy ? RGBA(70, 150, 90, hot ? 255 : 200) : RGBA(255, 255, 255, hot ? 60 : 30));
            g.fillRoundRect(confirmBtnX(buy), kConfirmBtnY, kConfirmBtnW, kConfirmBtnH, 8, 8);
            g.setFont(13, true);
            g.setColor(pal::White);
            centered(g, buy ? "BUY" : "CANCEL", confirmBtnX(buy) + kConfirmBtnW / 2, kConfirmBtnY + 21);
        }
    }
}

void MainMenu::askQuit() {
    dragMount_ = 0;   // a part or scrollbar held when Esc was pressed is let go, not frozen under the prompt
    draggingBar_ = false;
    quitPrompt_.open("QUIT TO DESKTOP?", "Your loadout is saved. Any map in the background is dropped.");
}

MenuAction MainMenu::quitStep(const MenuInput& in) {
    if (!quitPrompt_.isOpen()) {
        if (in.esc) {
            askQuit();
        }
        return MenuAction::None;
    }
    return quitPrompt_.step(in) == ConfirmPrompt::Answer::Confirmed ? MenuAction::Quit : MenuAction::None;
}

// An open gunsmith dropdown or purchase question is shut when the tab changes or the menu hands over to another screen.
MenuAction MainMenu::update(Profile& profile) {
    const int tabBefore = tab_;
    const MenuAction a = updateFrame(profile);
    if (tab_ != tabBefore || a == MenuAction::Play || a == MenuAction::Settings || a == MenuAction::Quit) {
        cancelHeld();
    }
    return a;
}

MenuAction MainMenu::updateFrame(Profile& profile) {
    Vector2 m = menuInput::pointerPosition();
    noticeT_ = std::max(0.0, noticeT_ - GetFrameTime());
    if (quitPrompt_.isOpen()) {
        return quitStep(readMenuInput());   // the prompt takes every key and click
    }
    hoverButton_ = -1;
    for (int b = 0; b < 3; b++) {
        if (overButton(m.x, m.y, b)) {
            hoverButton_ = b;
        }
    }

    // Tabs.
    hoverTab_ = -1;
    for (int i = 0; i < 4; i++) {
        if (inside(m.x, m.y, kTabX0 + i * 184, kTabY, 172, 38)) {
            hoverTab_ = i;
        }
    }
    // (Through openTab: an open gunsmith menu or question shuts when you leave the tab.)
    if (IsKeyPressed(KEY_TAB)) {
        openTab((tab_ + 1) % 4);
    }
    if (IsKeyPressed(KEY_ONE)) {
        openTab(0);
    }
    if (IsKeyPressed(KEY_TWO)) {
        openTab(1);
    }
    if (IsKeyPressed(KEY_THREE)) {
        openTab(2);
    }
    if (IsKeyPressed(KEY_FOUR)) {
        openTab(3);
    }

    // Enter / Space deploy from the map and loadout tabs; the character and gunsmith tabs need the DEPLOY button (#110).
    if ((IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE)) && tab_ <= 1) {
        return MenuAction::Play;
    }
    if (IsKeyPressed(KEY_ESCAPE) && tab_ == 3 && (confirmId_ != 0 || railMenu_ >= 0)) {
        cancelHeld();   // Esc in the gunsmith first answers CANCEL / shuts the menu
        railMenu_ = -1;
        return MenuAction::None;
    }
    if (IsKeyPressed(KEY_ESCAPE)) {
        askQuit();
        return MenuAction::None;
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (hoverTab_ >= 0) {
            openTab(hoverTab_);
            return MenuAction::None;
        }
        if (hoverButton_ == 0) {
            return MenuAction::Play;
        }
        if (hoverButton_ == 1) {
            return MenuAction::Settings;
        }
        if (hoverButton_ == 2) {
            askQuit();
            return MenuAction::None;
        }
    }

    if (!kitLoaded_) {
        kitLoaded_ = true;
        kit_ = profile.kit;   // the loadout last built
    }
    MenuAction r = MenuAction::None;
    switch (tab_) {
        case 0: r = updateMapTab(m.x, m.y); break;
        case 1: r = updateLoadoutTab(m.x, m.y, profile); break;
        case 2: r = updateCharacterTab(m.x, m.y, profile); break;
        default: r = updateGunsmithTab(m.x, m.y, profile); break;
    }
    if (!pack::sameKit(profile.kit, kit_)) {
        profile.kit = kit_;   // remembered for next time
        if (r == MenuAction::None) {
            r = MenuAction::ProfileChanged;
        }
    }
    return r;
}

// ============================================================
// DRAWING
// ============================================================

void MainMenu::previewMap(int layout, const env::Setting& sky) {
    selected_ = layout >= 0 && layout < static_cast<int>(cards_.size()) - 1 ? layout + 1 : 0;
    mapScroll_ = listscroll::ensureVisible(mapScroll_, selected_, static_cast<int>(cards_.size()), kCardW, kCardGap, kStripW);
    timeSel_ = sky.time >= 0 && sky.time < env::TIME_COUNT ? sky.time : env::TIME_COUNT;
    weatherSel_ = sky.weather >= 0 && sky.weather < env::WEATHER_COUNT ? sky.weather : env::WEATHER_COUNT;
}

std::vector<std::string> MainMenu::briefingLines(bool freeRoam) const {
    const MapLayout& map = cards_[selected_].preview;
    std::vector<std::string> lines;
    if (selected_ == 0) {
        lines.emplace_back("RANDOM DEPLOYMENT");
        lines.emplace_back("Map and mission type will be revealed on arrival.");
    } else if (map.stages.empty()) {
        if (freeRoam) {
            lines.emplace_back("FREE ROAM");
            lines.emplace_back("Explore the area at your own pace.");
        } else {
            lines.emplace_back("OPERATION  /  1 SECTION");
            lines.emplace_back(Game::standardOperationTitle(map.layout));
            lines.emplace_back("Return to the marked extraction point after clearing the area.");
        }
        const double area = map.compound.width > 0 ? double(map.compound.width) * map.compound.height : double(map.width) * map.height;
        const int base = std::max(bal::ENEMY_COUNT, int(std::lround(bal::ENEMY_COUNT * area / (double(MAP_W) * MAP_H))));
        lines.push_back("Main garrison estimate: " + std::to_string(int(std::lround(base * difficulty::scales(difficultySel_).garrison))));
    } else {
        int estimate = 0;
        for (const Stage& stage : map.stages) {
            const int base = Stage::baseGarrison(stage.garrisonArea(map.compound));
            estimate += int(std::lround(base * difficulty::scales(difficultySel_).garrison));
        }
        lines.push_back("OPERATION  /  " + objective::sectionCount(map.stages.size()) +
                        "  /  EST. " + std::to_string(estimate) + " IN SECTION GARRISONS");
        // The preview has its own seed. Only the deployed layout knows the actual goals.
        for (size_t i = 0; i < map.stages.size(); ++i)
            lines.push_back(std::to_string(i + 1) + ". " + objective::placeOf(map.stages[i].title));
        lines.emplace_back("Objectives confirmed on deployment. Extract after the last section.");
    }
    if (timeSel_ == env::NIGHT || weatherSel_ == env::FOG) lines.emplace_back("Visibility is reduced.");
    else if (weatherSel_ == env::RAIN || weatherSel_ == env::STORM) lines.emplace_back("Rain masks movement noise.");
    else if (timeSel_ == env::DUSK) lines.emplace_back("Fading daylight shortens sight lines.");
    else if (timeSel_ == env::TIME_COUNT || weatherSel_ == env::WEATHER_COUNT) lines.emplace_back("Conditions will be confirmed on arrival.");
    else lines.emplace_back("Clear conditions. Expect longer sight lines.");
    return lines;
}

void MainMenu::drawCard(Canvas& g, int i, double x, double y, double time, const Profile& profile, int level, bool freeRoam) const {
    const Card& c = cards_[i];
    const bool sel = i == selected_;
    const bool hot = i == hover_;
    const double ease = menuHover().at(uiease::HoverSet::key(-1 - i, -1), hot);   // (keyed by card, not by where it has scrolled)
    c.hoverLift = 4 * ease;
    y = sel ? kCardY : y - c.hoverLift;

    if (sel) {
        double glow = 0.5 + 0.5 * std::sin(time * 3);
        g.setColor(RGBA(255, 196, 60, static_cast<int>(40 + 50 * glow)));
        g.fillRoundRect(x - 6, y - 6, kCardW + 12, kCardH + 12, 20, 20);
    }
    panel(g, x, y, kCardW, kCardH, 16, sel ? 200 : 165);
    if (sel) {
        g.setColor(kGold);
        g.setStroke(2);
        g.drawRoundRect(x, y, kCardW, kCardH, 16, 16);
        g.setStroke(1);
    }

    g.setFont(18, true);
    g.setColor(sel ? RGBA(255, 214, 90) : pal::White);
    centered(g, c.name, x + kCardW / 2.0, y + 32);

    const double px = x + 12;
    const double py = y + 46;
    const double pw = kCardW - 24;
    const double ph = pw * 0.75;   // every preview sits in the same frame
    g.setColor(RGBA(10, 12, 14, 220));
    g.fillRoundRect(px - 2, py - 2, pw + 4, ph + 4, 8, 8);
    if (c.preview.walls.empty()) {
        g.setFont(64, true);
        g.setColor(RGBA(255, 255, 255, 120 + static_cast<int>(60 * std::sin(time * 2))));
        centered(g, "?", px + pw / 2, py + ph / 2 + 24);
    } else {
        // Leave a dedicated record strip and a full marker radius on all
        // four edges, even when the start lies on the map boundary.
        constexpr double recordH = 28, margin = 4;
        const double mapH = ph - recordH;
        const double s = std::min((pw - 2*margin) / c.preview.width, (mapH - 2*margin) / c.preview.height);
        const double mw = c.preview.width * s, mh = c.preview.height * s;
        const double ox = px + (pw - mw) / 2, oy = py + (mapH - mh) / 2;
        const double sx = s, sy = s;
        g.setColor(zoneTint(c.preview.baseZone));
        g.fillRect(ox, oy, mw, mh);
        for (const Zone& z : c.preview.zones) {
            g.setColor(zoneTint(z.type));
            g.fillRect(ox + z.r.x * sx, oy + z.r.y * sy, z.r.width * sx, z.r.height * sy);
        }
        for (size_t k = 0; k < c.preview.walls.size(); k++) {
            const IRect& w = c.preview.walls[k];
            if (c.preview.wallMat[k] == WallMat::Water) {
                g.setColor(RGBA(40, 84, 128));
            } else {
                const bool low = c.preview.wallHeight[k] < 0.99f;
                g.setColor(low ? RGBA(170, 150, 110) : RGBA(196, 196, 190));
            }
            g.fillRect(ox + w.x * sx, oy + w.y * sy, std::max(1.0, w.width * sx), std::max(1.0, w.height * sy));
        }
        g.setColor(pal::DoorLight);
        for (const Door& d : c.preview.doors) {
            IRect r = d.rect();
            g.fillRect(ox + r.x * sx, oy + r.y * sy, std::max(1.5, r.width * sx), std::max(1.5, r.height * sy));
        }
        g.setColor(pal::Green);
        g.fillOval(ox + c.preview.spawn.x * sx - 3, oy + c.preview.spawn.y * sy - 3, 6, 6);
    }

    if (i > 0) {
        g.setFont(11, true);
        g.setColor(kGold);
        centered(g, freeRoam && c.preview.stages.empty() ? "FREE ROAM" : "OPERATION", x + kCardW / 2.0, py + ph + 16);
    }
    g.setFont(13, false);
    g.setColor(RGBA(255, 255, 255, 190));
    const std::vector<std::string> lines = textfit::wrap(c.blurb, kCardW - 24, 3, [&](const std::string& s) { return g.stringWidth(s); });
    for (size_t k = 0; k < lines.size(); k++) {
        centered(g, lines[k], x + kCardW / 2.0, py + ph + 30 + k * 19);
    }

    // The map's record at this difficulty (#101): grade and targets below the map, best time below the blurb.
    if (c.preview.walls.empty()) {
        return;   // RANDOM has no record of its own
    }
    const auto rec = profile.mapRecords.find({c.name, level});
    const bool won = rec != profile.mapRecords.end() && rec->second.wins > 0;
    if (won && rec->second.bestGrade < prog::GRADE_COUNT) {
        g.setColor(RGBA(0, 0, 0, 190));
        g.fillRoundRect(px + pw - 25, py + ph - 25, 23, 23, 6, 6);
        g.setFont(16, true);
        g.setColor(rec->second.bestGrade == prog::GRADE_S ? kGold : pal::White);
        centered(g, prog::gradeName(rec->second.bestGrade), px + pw - 13.5, py + ph - 8);
    }
    const char* const kTargets[3] = {"GHOST", "NIGHT", "STORM"};
    const bool met[3] = {won && rec->second.ghost, won && rec->second.night, won && rec->second.storm};
    for (int k = 0; k < 3; k++) {
        const double tx = px + 2 + k * 51, ty = py + ph - 21;
        if (met[k]) {   // earned targets are gold badges; unmet ones are plain faint text, not pills that read as toggles (#1150)
            g.setColor(RGBA(255, 196, 60, 220));
            g.fillRoundRect(tx, ty, 48, 16, 6, 6);
        }
        g.setFont(10, true);
        g.setColor(met[k] ? RGBA(20, 18, 12) : RGBA(255, 255, 255, 120));
        centered(g, kTargets[k], tx + 24, ty + 12);
    }
    g.setFont(11, true);
    if (won) {
        const auto best = profile.bestSeconds.find({c.name, level});
        std::string s = std::to_string(rec->second.wins) + (rec->second.wins == 1 ? " CLEAR" : " CLEARS");
        if (best != profile.bestSeconds.end()) {
            s = "BEST " + std::to_string(best->second / 60) + "m " + std::to_string(best->second % 60) + "s   -   " + s;
        }
        g.setColor(kGold);
        centered(g, s, x + kCardW / 2.0, y + kCardH - 15);
    } else {
        g.setColor(RGBA(255, 255, 255, 110));
        centered(g, "NOT YET CLEARED", x + kCardW / 2.0, y + kCardH - 15);
    }
}

void MainMenu::drawMapTab(Canvas& g, double time, const Game& game, const Profile& profile, int level) const {
    g.setFont(14, false);
    g.setColor(RGBA(255, 255, 255, 150));
    g.drawString("CHOOSE A MAP", 60, 150);
    {
        // Scrollbar under the heading.
        const int n = static_cast<int>(cards_.size());
        const listscroll::Thumb th = listscroll::thumb(mapScroll_, n, kCardW, kCardGap, kStripW, kStripW);
        g.setColor(RGBA(255, 255, 255, 28));
        g.fillRoundRect(kStripX, kBarY, kStripW, kBarH, 6, 6);
        g.setColor(draggingBar_ || hoverBar_ ? RGBA(255, 196, 60, 235) : RGBA(255, 196, 60, 150));
        g.fillRoundRect(kStripX + th.x, kBarY, th.w, kBarH, 6, 6);
        g.setFont(12, false);
        g.setColor(RGBA(255, 255, 255, 130));
        g.drawString("MOUSE WHEEL / ARROWS / DRAG BAR TO SCROLL", WIDTH - 60 - g.stringWidth("MOUSE WHEEL / ARROWS / DRAG BAR TO SCROLL"), 150);
    }
    // Cards, clipped to the strip (glow of the selected one included).
    g.setClip(kStripX - 8, kCardY - 12, kStripW + 16, kCardH + 28);
    for (size_t k = 0; k < cards_.size(); k++) {
        const double x = kStripX - mapScroll_ + k * (kCardW + kCardGap);
        if (x + kCardW < kStripX || x > kStripX + kStripW) {
            continue;
        }
        drawCard(g, static_cast<int>(k), x, kCardRestY, time, profile, level, game.freeRoamEnabled());
    }
    g.clearClip();

    // Time of day and weather.
    g.setFont(13, true);
    g.setColor(kGold);
    g.drawString("TIME", 60, kPillY + 20);
    g.drawString("WEATHER", 490, kPillY + 20);
    auto pill = [&](double x, const std::string& label, bool sel, bool hot, double y = kPillY) {
        g.setColor(sel ? RGBA(255, 196, 60, 235) : RGBA(255, 255, 255, hot ? 56 : 26));
        g.fillRoundRect(x, y, kPillW, kPillH, 15, 15);
        g.setFont(12, true);
        g.setColor(sel ? RGBA(20, 18, 12) : pal::White);
        centered(g, label, x + kPillW / 2.0, y + 20);
    };
    for (int i = 0; i <= env::TIME_COUNT; i++) {
        pill(kTimeX + i * (kPillW + kPillGap), i == env::TIME_COUNT ? "RANDOM" : env::timeName(i), timeSel_ == i,
             hoverPill_ == i);
    }
    for (int i = 0; i <= env::WEATHER_COUNT; i++) {
        pill(kWeatherX + i * (kPillW + kPillGap), i == env::WEATHER_COUNT ? "RANDOM" : env::weatherName(i),
             weatherSel_ == i, hoverPill_ == 10 + i);
    }

    const double bx = 60;
    g.setColor(kGold);
    g.drawString("DIFFICULTY", bx, kDifficultyY + 20);
    for (int i = 0; i < difficulty::LEVEL_COUNT; ++i) {
        pill(kDifficultyX + i * (kPillW + kPillGap), difficulty::name(i), difficultySel_ == i,
             hoverPill_ == 20 + i, kDifficultyY);
    }
    // What the chosen level changes, filling the rest of the row (#1150).
    g.setFont(12, false);
    g.setColor(RGBA(255, 255, 255, 150));
    g.drawString(difficulty::summary(difficultySel_),
                 kDifficultyX + difficulty::LEVEL_COUNT * (kPillW + kPillGap) + 16, kDifficultyY + 20);
    const double by = 576;
    const double bw = WIDTH - 120;
    panel(g, bx, by, bw, 133, 14);
    g.setFont(14, true);
    g.setColor(kGold);
    g.drawString("BRIEFING", bx + 20, by + 28);
    g.setFont(13, false);
    g.setColor(RGBA(255, 255, 255, 200));
    const auto brief = briefingLines(game.freeRoamEnabled());
    for (size_t k = 0; k < brief.size(); ++k) {
        g.drawString(brief[k], bx + 20, by + 46 + k * 16);
    }
    // Each key sits over the thing it does: two keys, two things, in that order (#1152). The player's own keys
    // (Settings > KEYBINDS), not fixed text (#63).
    using namespace settings;
    const int* bound = game.settings().keys;
    auto ks = [&](std::initializer_list<settings::Action> acts) {
        std::string s;
        for (settings::Action a : acts) s += (s.empty() ? "" : " / ") + promptName(game.settings(), a, true);
        return s;
    };
    std::string move;
    for (settings::Action a : {ACT_FORWARD, ACT_LEFT, ACT_BACK, ACT_RIGHT}) {
        move += keyShort(bound[a]);
    }
    if (move.size() != 4) {
        move = "MOVE KEYS";   // not four single letters: the names would not fit
    }
    const bool onPad = padPrompts();
    const std::string keys[10][2] = {
        {onPad ? std::string("L STICK / R STICK") : move + " / MOUSE", "MOVE / LOOK"}, {ks({ACT_SPRINT, ACT_CROUCH}), "SPRINT / CROUCH"},
        {ks({ACT_FIRE, ACT_AIM}), "FIRE / AIM"}, {ks({ACT_PRIMARY, ACT_SECONDARY}), "PRIMARY / SECONDARY"},
        {ks({ACT_MELEE, ACT_UTIL1}), "MELEE / UTILITY"}, {ks({ACT_MEDKIT, ACT_FIRE}), "MEDKIT / USE"},
        {ks({ACT_INTERACT}), "OPEN DOOR / PICK UP"}, {ks({ACT_INVENTORY}), "BACKPACK"},
        {ks({ACT_LASER, ACT_FLASHLIGHT, ACT_NVG}), "LASER / LIGHT / NVG"}, {onPad ? "MENU" : "ESC", "PAUSE"},
    };
    for (int k = 0; k < 10; k++) {
        double kx = bx + bw * 0.52 + (k / 5) * bw * 0.24;
        double ky = by + 28 + (k % 5) * 23;
        g.setFont(13, true);
        g.setColor(pal::White);
        g.drawString(keys[k][0], kx, ky);
        g.setFont(13, false);
        g.setColor(RGBA(255, 255, 255, 160));
        g.drawString(keys[k][1], kx + 100, ky);
    }
}

void MainMenu::drawLoadoutTab(Canvas& g, double time, const Profile& profile, const Game& game) const {
    const std::vector<int> prim = group(true);
    const std::vector<int> sec = group(false);
    const int focus = hoverWeapon_ >= 0 ? hoverWeapon_ : kit_.primary;

    auto weaponRow = [&](int id, double y) {
        const WeaponDef& wd = def(id);
        const bool sel = (wd.primary ? kit_.primary : kit_.secondary) == id;
        const bool hot = hoverWeapon_ == id;
        panel(g, kColL, y, kColLW, kRowH, 10, sel ? 210 : hot ? 190 : 140);
        if (sel) {
            g.setColor(kGold);
            g.setStroke(2);
            g.drawRoundRect(kColL, y, kColLW, kRowH, 10, 10);
            g.setStroke(1);
            g.fillRoundRect(kColL, y + 6, 5, kRowH - 12, 2, 2);
        }
        g.setFont(15, true);
        g.setColor(sel ? RGBA(255, 214, 90) : pal::White);
        g.drawString(wd.name, kColL + 16, y + 18);
        g.setFont(11, false);
        g.setColor(RGBA(255, 255, 255, 140));
        g.drawString(wd.kind, kColL + 16, y + 33);
        // The same shaded gun model the gunsmith shows (with the parts fitted), side-on, cut to the row.
        g.setClip(kColL + 2, y + 1, kColLW - 4, kRowH - 2);
        game.drawGunPreview(g, kColL + kColLW - 72, y + 21, 112, id, profile.fit[id], time, true);
        g.clearClip();
        if (!profile.unlocked(prog::GUN, id)) {
            lockOverlay(g, kColL, y, kColLW, kRowH, 10, prog::requiredRank(prog::GUN, id));
        }
    };

    // What the gunsmith put on the muzzle of the gun in a slot: a badge, not a switch.
    auto suppChip = [&](int slot) {
        const int gun = slot == 0 ? kit_.primary : kit_.secondary;
        const bool can = def(gun).suppressedDb > 0;
        const bool on = can && attach::suppressorFitted(gun, profile.fit[gun]);
        const double x = suppChipX(), y = suppChipY(slot);
        g.setColor(on ? RGBA(120, 200, 255, 70) : RGBA(255, 255, 255, can ? 24 : 14));
        g.fillRoundRect(x, y, kSuppW, kSuppH, 10, 10);
        g.setFont(11, true);
        g.setColor(on ? pal::White : RGBA(255, 255, 255, 90));
        centered(g, !can ? "NO SUPPRESSOR" : on ? "SUPPRESSOR FITTED" : "NO CAN FITTED", x + kSuppW / 2.0, y + 14);
    };
    g.setFont(13, true);
    g.setColor(kGold);
    g.drawString("PRIMARY", kColL, 170);
    suppChip(0);
    for (size_t i = 0; i < prim.size(); i++) {
        const double y = listRowY(0, static_cast<int>(i), listScroll_[0]);
        if (listRowShown(0, y, kRowH)) {
            weaponRow(prim[i], y);
        }
    }
    g.setFont(13, true);
    g.setColor(kGold);
    g.drawString("SECONDARY", kColL, kSecY - 10);
    suppChip(1);
    for (size_t i = 0; i < sec.size(); i++) {
        const double y = listRowY(1, static_cast<int>(i), listScroll_[1]);
        if (listRowShown(1, y, kRowH)) {
            weaponRow(sec[i], y);
        }
    }

    // ---- centre: details of the focused weapon ----
    const WeaponDef& wd = def(focus);
    panel(g, kColC, 160, kColCW, 504, 16, 190);
    g.setFont(26, true);
    g.setColor(pal::White);
    centered(g, wd.name, kColC + kColCW / 2.0, 200);
    g.setFont(12, true);
    g.setColor(kGold);
    centered(g, wd.kind, kColC + kColCW / 2.0, 220);
    g.setColor(RGBA(255, 255, 255, 14));
    g.fillRoundRect(kColC + 20, 240, kColCW - 40, 128, 10, 10);
    g.setClip(kColC + 20, 240, kColCW - 40, 128);
    game.drawGunPreview(g, kColC + kColCW / 2.0, 304, 300, focus, profile.fit[focus], time, true);
    g.clearClip();

    g.setFont(13, false);
    g.setColor(RGBA(255, 255, 255, 190));
    // The blurb, wrapped to the column on at most two lines.
    {
        const std::vector<std::string> lines =
                textfit::wrap(wd.blurb, kColCW - 40, 2, [&](const std::string& s) { return g.stringWidth(s); });
        for (size_t k = 0; k < lines.size(); k++) {
            centered(g, lines[k], kColC + kColCW / 2.0, 392 + 18.0 * k);
        }
    }
    const double bx = kColC + 28;
    const double bw = kColCW - 56;
    // Hovering another gun compares it with the one equipped in its slot (#88).
    const int equipped = wd.primary ? kit_.primary : kit_.secondary;
    const bool compare = focus != equipped;
    const WeaponDef& eq = def(equipped);
    auto ref = [&](double v) { return compare ? v : -1.0; };
    statBar(g, bx, 418, bw, "DAMAGE", wd.sDamage, RGBA(255, 96, 70), ref(eq.sDamage));
    statBar(g, bx, 436, bw, "FIRE RATE", wd.sRate, RGBA(255, 190, 60), ref(eq.sRate));
    statBar(g, bx, 454, bw, "ACCURACY", wd.sAccuracy, RGBA(120, 220, 120), ref(eq.sAccuracy));
    statBar(g, bx, 472, bw, "CONTROL", wd.sControl, RGBA(90, 190, 255), ref(eq.sControl));
    statBar(g, bx, 490, bw, "STEALTH", wd.sQuiet, RGBA(190, 140, 255), ref(eq.sQuiet));
    // Backpack and what goes in it.
    auto chip = [&](double x, double y, double w, const std::string& text, bool sel, bool hot) {
        g.setColor(sel ? RGBA(255, 196, 60, 235) : RGBA(255, 255, 255, hot ? 60 : 28));
        g.fillRoundRect(x, y, w, kMedkitH, 11, 11);
        g.setFont(12, true);
        g.setColor(sel ? RGBA(20, 18, 12) : pal::White);
        centered(g, text, x + w / 2.0, y + 16);
    };
    auto label = [&](const char* text, double y) {
        g.setFont(12, true);
        g.setColor(kGold);
        g.drawString(text, kColC + 28, y + 16);
    };
    label("BACKPACK", kPackY);
    for (int i = 0; i < pack::COUNT; i++) {
        static const char* const kShortPack[pack::COUNT] = {"NONE", "SMALL", "LARGE"};
        chip(kColC + 130 + i * kPackChipStep, kPackY, kPackChipW, kShortPack[i], kit_.backpack == i, hoverPack_ == i);
        if (!profile.unlocked(prog::BACKPACK, i)) {
            g.setColor(RGBA(22, 23, 27, 245));   // opaque: the pack's name under it must not show through
            g.fillRoundRect(kColC + 130 + i * kPackChipStep, kPackY, kPackChipW, kMedkitH, 10, 10);
            g.setFont(10, true);
            g.setColor(RGBA(255, 255, 255, 170));
            centered(g, "RANK " + std::to_string(prog::requiredRank(prog::BACKPACK, i)), kColC + 130 + i * kPackChipStep + kPackChipW / 2.0, kPackY + 15);
        }
    }
    label(("MEDKITS (" + promptName(game.settings(), settings::ACT_MEDKIT) + ")").c_str(), kMedkitY);
    for (int i = 0; i <= bal::MAX_MEDKITS; i++) {
        chip(kColC + 130 + i * 56, kMedkitY, 50, std::to_string(i), kit_.medkits == i, hoverMedkit_ == i);
    }
    const int gunIds[2] = {kit_.primary, kit_.secondary};
    auto stepper = [&](int slot, double y, int n, int hoverBase) {
        g.setFont(11, true);
        g.setColor(RGBA(255, 255, 255, 170));
        g.drawString(slot == 0 ? "PRI" : "SEC", stepGroupX(slot), y + 16);
        chip(stepBtnX(slot, 0), y, 22, "-", false, hoverPack_ == hoverBase + slot * 2);
        g.setFont(13, true);
        g.setColor(pal::White);
        centered(g, std::to_string(n), stepBtnX(slot, 0) + 36, y + 16);
        chip(stepBtnX(slot, 1), y, 22, "+", false, hoverPack_ == hoverBase + slot * 2 + 1);
    };
    label("SPARE MAGS", kMagY);
    label("AMMO BOXES", kBoxY);
    for (int slot = 0; slot < 2; slot++) {
        stepper(slot, kMagY, kit_.mags[slot], 10);
        stepper(slot, kBoxY, kit_.boxes[slot], 20);
    }
    {
        const int ms0 = def(gunIds[0]).magSize;
        char line[200];
        const int freeSlots = pack::slotsFree(kit_);
        const double kg = pack::weightKg(kit_);
        std::snprintf(line, sizeof line, "Pack space %d/%d     Weight %.1f kg     Speed %d%%",
                      pack::slotsUsed(kit_), pack::capacity(kit_.backpack), kg,
                      static_cast<int>(pack::speedFactor(kg) * 100.0 + 0.5));
        g.setFont(12, false);
        g.setColor(freeSlots <= 0 ? RGBA(255, 150, 90, 230) : RGBA(255, 255, 255, 150));
        centered(g, line, kColC + kColCW / 2.0, kSupplyInfoY);
        std::snprintf(line, sizeof line, "Primary ammunition     %d rounds per mag     %d per box", ms0, pack::boxRounds(ms0));
        g.setColor(RGBA(255, 255, 255, 150));
        centered(g, line, kColC + kColCW / 2.0, kSupplyInfoY + 20);
    }
    // Details of the gun under the title: magazine, fire rate, suppressor.
    {
        char info[160];
        std::snprintf(info, sizeof info, "%d RND MAG    %d RPM    %s", wd.magSize, static_cast<int>(60.0 / wd.fireDelay),
                      wd.suppressedDb > 0 ? "SUPPRESSOR OK" : "NO SUPPRESSOR");
        g.setFont(11, false);
        g.setColor(RGBA(255, 255, 255, 150));
        centered(g, info, kColC + kColCW / 2.0, 233);
    }

    // ---- right: utilities ----
    g.setFont(13, true);
    g.setColor(kGold);
    {
        int total = 0;
        for (int n : kit_.utils) total += n;
        const int beltN = std::min(total, bal::UTIL_EQUIP_SLOTS);
        g.drawString("UTILITIES  " + std::to_string(total) + "  (" + std::to_string(beltN) + " ON BELT, " +
                         std::to_string(total - beltN) + " IN PACK)", kColR, 170);
    }
    for (int i = 0; i < UTIL_COUNT; i++) {
        const UtilDef& ud = utilDef(i);
        const double y = kUtilY + i * kUtilStep;
        const bool sel = kit_.utils[i] > 0;
        const bool hot = hoverUtil_ == i;
        panel(g, kColR, y, kColRW, kUtilH, 14, sel ? 210 : hot ? 190 : 140);
        if (sel) {
            g.setColor(kGold);
            g.setStroke(2);
            g.drawRoundRect(kColR, y, kColRW, kUtilH, 14, 14);
            g.setStroke(1);
        }
        g.setColor(RGBA(255, 255, 255, 12));
        g.fillRoundRect(kColR + 12, y + 8, 96, kUtilH - 16, 10, 10);
        drawGrenadeSprite(g, kColR + 60, y + kUtilH / 2 + 4, 20, time * 0.7 + i, 0, i);
        g.setFont(14, true);
        g.setColor(sel ? RGBA(255, 214, 90) : pal::White);
        g.drawString(ud.name, kColR + 120, y + 22);
        g.setFont(11, false);
        g.setColor(RGBA(255, 255, 255, 170));
        const std::vector<std::string> lines =
                textfit::wrap(ud.blurb, kColRW - 132, 2, [&](const std::string& s) { return g.stringWidth(s); });
        for (size_t k = 0; k < lines.size(); k++) {
            g.drawString(lines[k], kColR + 120, y + 38 + 13.0 * k);
        }
        g.setFont(13, true);
        g.setColor(sel ? kGold : RGBA(255, 255, 255, 120));
        const std::string cnt = "x" + std::to_string(kit_.utils[i]);
        g.drawString(cnt, kColR + 120, y + kUtilH - 6);
        g.setFont(11, false);
        const auto add = pack::utilityAdd(kit_, i);
        std::string hint = add == pack::UtilityAdd::PackFull ? "PACK FULL"
                         : add == pack::UtilityAdd::AtLimit ? "AT LIMIT" : padPrompts() ? "A +1" : "CLICK +1";
        if (sel) hint += padPrompts() ? "   X -1" : "   RIGHT-CLICK -1";
        g.setColor(add == pack::UtilityAdd::Available ? RGBA(255, 255, 255, hot ? 200 : 140) : kGold);
        g.drawString(hint, kColR + 120 + g.stringWidth(cnt) + 10, y + kUtilH - 6);
        if (!profile.unlocked(prog::UTIL, i)) {
            lockOverlay(g, kColR, y, kColRW, kUtilH, 14, prog::requiredRank(prog::UTIL, i));
        }
    }

    // ---- melee ----
    g.setFont(13, true);
    g.setColor(kGold);
    g.drawString(std::string(padPrompts() ? "MELEE  (" : "MELEE  (KEY ") + promptName(game.settings(), settings::ACT_MELEE) + " IN MISSION)", kColR, kMeleeY - 10);
    for (int i = 0; i < MELEE_COUNT; i++) {
        const double x = kColR + (i % 2) * (kMeleeW + 8);
        const double y = kMeleeY + (i / 2) * kMeleeStep;
        const bool sel = kit_.melee == i;
        const bool hot = hoverMelee_ == i;
        panel(g, x, y, kMeleeW, kMeleeH, 10, sel ? 215 : hot ? 195 : 140);
        if (sel) {
            g.setColor(kGold);
            g.setStroke(2);
            g.drawRoundRect(x, y, kMeleeW, kMeleeH, 10, 10);
            g.setStroke(1);
        }
        g.setFont(12, true);
        g.setColor(sel ? RGBA(255, 214, 90) : pal::White);
        centered(g, melee(i).name, x + kMeleeW / 2.0, y + 22);
        if (!profile.unlocked(prog::MELEE, i)) {
            lockOverlay(g, x, y, kMeleeW, kMeleeH, 10, prog::requiredRank(prog::MELEE, i), true, melee(i).name);
        }
    }
    // ---- bottom strip: current kit + randomise ----
    drawGunListBar(g, 0, static_cast<int>(prim.size()), kColL + kColLW + 5);
    drawGunListBar(g, 1, static_cast<int>(sec.size()), kColL + kColLW + 5);
    panel(g, kKitX, kKitY, kKitW, kKitH, 12);
    g.setFont(12, true);
    g.setColor(kGold);
    g.drawString("YOUR KIT", kKitX + 18, kKitY + 22);
    g.setColor(pal::White);
    std::string utilText;
    for (int t = 0; t < UTIL_COUNT; t++) {
        if (kit_.utils[t] > 0) {
            utilText += (utilText.empty() ? "" : "   ") + std::string(kUtilShort[t]) + " x" + std::to_string(kit_.utils[t]);
        }
    }
    if (utilText.empty()) {
        utilText = "NO UTILITY";
    }
    // Two lines, cut to the strip: the guns beside the heading, the utilities under them.
    g.setClip(kKitX + 8, kKitY, kKitW - 16, kKitH);
    g.setFont(14, true);
    g.drawString(std::string(def(kit_.primary).name) + "  +  " + def(kit_.secondary).name, kKitX + 92, kKitY + 22);
    g.setFont(12, false);
    g.setColor(RGBA(255, 255, 255, 190));
    g.drawString(utilText, kKitX + 18, kKitY + 42);
    g.clearClip();
    panel(g, kColR, 636, kColRW, 54, 12, hoverRandom_ ? 200 : 150);
    g.setFont(15, true);
    g.setColor(hoverRandom_ ? kGold : pal::White);
    centered(g, "RANDOMISE LOADOUT", kColR + kColRW / 2.0, 668);
    // What the next rank brings, or why a click did nothing (a locked item, no room in the pack).
    if (noticeT_ > 0 && !notice_.empty()) {
        g.setFont(13, true);
        g.setColor(RGBA(255, 110, 90, static_cast<int>(255 * std::min(1.0, noticeT_))));
        centered(g, notice_, WIDTH / 2.0, 150);
    } else if (profile.locks && profile.rank() < bal::RANK_COUNT) {
        const int next = profile.rank() + 1;
        std::string items;
        int n = 0;
        for (const prog::Unlock& u : prog::unlocksAt(next)) {
            if (n++ < 3) items += (items.empty() ? "" : ",  ") + prog::itemName(u.kind, u.id);
        }
        if (n > 3) items += "  +" + std::to_string(n - 3);
        g.setFont(12, true);
        g.setColor(RGBA(255, 255, 255, 150));
        centered(g, "NEXT  -  RANK " + std::to_string(next) + ":  " + items + "   (" +
                        std::to_string(prog::xpForRank(next) - profile.xp) + " XP)", WIDTH / 2.0, 150);
    }
}

void MainMenu::drawCharacterTab(Canvas& g, double /*time*/, const Profile& profile, const Game& game) const {
    // Soldier preview.
    panel(g, 50, 160, 380, 530, 16, 170);
    g.fillVerticalGradient(58, 168, 364, 514, RGBA(255, 255, 255, 10), RGBA(0, 0, 0, 70));
    g.setColor(RGBA(0, 0, 0, 90));
    g.setClip(58, 190, 364, 454);
    g.fillOval(120 + charPanX_, 618 + charPanY_, 240, 30);
    game.drawCharacterPreview(g, 240 + charPanX_, 636 + charPanY_, 416 * charZoom_, profile, charYaw_);
    g.clearClip();
    g.setColor(RGBA(255, 255, 255, 36));
    g.fillRoundRect(314, 164, 104, 22, 9, 9);
    g.setFont(11, true);
    g.setColor(pal::White);
    centered(g, "RESET VIEW", 366, 179);
    centered(g, "RMB  rotate     MMB  pan     Wheel  zoom", 240, 656);
    // Two pages: the gear you buy and the look you pick.
    for (int i = 0; i < 2; i++) {
        const bool sel = charPage_ == i;
        g.setColor(sel ? RGBA(255, 196, 60, 220) : RGBA(255, 255, 255, hoverCharTab_ == i ? 60 : 28));
        g.fillRoundRect(60 + i * 78, 164, 72, 22, 9, 9);
        g.setFont(11, true);
        g.setColor(sel ? RGBA(20, 18, 12) : pal::White);
        centered(g, i == 0 ? "GEAR" : "LOOK", 60 + i * 78 + 36, 179);
    }
    g.setFont(13, true);
    g.setColor(kGold);
    centered(g, std::string(cosmetics::uniform(profile.uniform).name) + "  /  " + cosmetics::helmet(profile.helmet).name
                     + (profile.nvg > 0 ? std::string("  /  NVG") : std::string()),
             240, 676);

    if (charPage_ == 1) {
        static const char* const kRowTitle[5] = {"SKIN TONE", "FACE", "PLATE CARRIER", "GLOVES  (SHOWN ON YOUR HANDS)", "PACK"};
        const int cur[5] = {profile.skin, profile.face, profile.vestStyle, profile.gloves, profile.pack};
        for (int row = 0; row < 5; row++) {
            g.setFont(13, true);
            g.setColor(kGold);
            g.drawString(std::string(kRowTitle[row]) + "  (FREE)", kCharX, kLookRowY[row] - 8);
            for (int i = 0; i < kLookCounts[row]; i++) {
                const double x = lookX(row, i), w = lookW(row);
                const bool sel = cur[row] == i;
                const bool hot = hoverCosmetic_ == 300 + row * 20 + i;
                panel(g, x, kLookRowY[row], w, kLookH, 10, sel ? 210 : hot ? 190 : 140);
                if (sel) {
                    g.setColor(kGold);
                    g.setStroke(2);
                    g.drawRoundRect(x, kLookRowY[row], w, kLookH, 10, 10);
                    g.setStroke(1);
                }
                std::string name;
                RGBA swatch(0, 0, 0, 0);
                switch (row) {
                    case 0: name = cosmetics::skinName(i); swatch = cosmetics::skinTone(i); break;
                    case 1: name = cosmetics::faceName(i); break;
                    case 2: name = cosmetics::vestStyleName(i);
                            swatch = cosmetics::vestStyleColor(i, cosmetics::uniform(profile.uniform).vest); break;
                    case 3: name = cosmetics::gloveName(i); swatch = cosmetics::gloveColor(i); break;
                    default: name = cosmetics::packName(i); break;
                }
                if (swatch.a > 0) {
                    g.setColor(swatch);
                    g.fillRoundRect(x + w / 2 - 16, kLookRowY[row] + 8, 32, 22, 6, 6);
                }
                g.setFont(11, true);
                g.setColor(sel ? kGold : pal::White);
                centered(g, name, x + w / 2, kLookRowY[row] + (swatch.a > 0 ? 46 : 33));
                static const int kKinds[5] = {-1, prog::FACE, prog::VEST, prog::GLOVES, prog::PACK_STYLE};
                if (kKinds[row] >= 0 && !profile.unlocked(kKinds[row], i)) {
                    lockOverlay(g, x, kLookRowY[row], w, kLookH, 10, prog::requiredRank(kKinds[row], i), true);
                }
            }
        }
        return;
    }

    g.setFont(13, true);
    g.setColor(kGold);
    g.drawString("UNIFORM  (FREE)", kCharX, 172);
    for (int i = 0; i < cosmetics::kUniformCount; i++) {
        const cosmetics::UniformDef& u = cosmetics::uniform(i);
        const double x = kCharX + i * kUniStep;
        const bool sel = profile.uniform == i;
        const bool hot = hoverCosmetic_ == i;
        panel(g, x, kUniY, kUniW, kUniH, 10, sel ? 210 : hot ? 190 : 140);
        if (sel) {
            g.setColor(kGold);
            g.setStroke(2);
            g.drawRoundRect(x, kUniY, kUniW, kUniH, 10, 10);
            g.setStroke(1);
        }
        const RGBA sw[3] = {u.uniform, u.pants, u.vest};
        for (int k = 0; k < 3; k++) {
            g.setColor(sw[k]);
            g.fillRoundRect(x + 10 + k * 30, kUniY + 10, 26, 28, 6, 6);
        }
        g.setFont(11, true);
        g.setColor(sel ? kGold : pal::White);
        centered(g, u.name, x + kUniW / 2.0, kUniY + 60);
        if (!profile.unlocked(prog::UNIFORM, i)) {
            lockOverlay(g, x, kUniY, kUniW, kUniH, 10, prog::requiredRank(prog::UNIFORM, i), true);
        }
    }

    g.setFont(13, true);
    g.setColor(kGold);
    g.drawString("HELMET", kCharX, 280);
    for (int i = 0; i < cosmetics::kHelmetCount; i++) {
        const cosmetics::HelmetDef& h = cosmetics::helmet(i);
        const double y = kHelY + i * kHelStep;
        const bool sel = profile.helmet == i;
        const bool owned = profile.ownsHelmet(i);
        const bool hot = hoverCosmetic_ == 100 + i;
        panel(g, kCharX, y, kCharW, kHelH, 9, sel ? 210 : hot ? 190 : 140);
        if (sel) {
            g.setColor(kGold);
            g.setStroke(2);
            g.drawRoundRect(kCharX, y, kCharW, kHelH, 9, 9);
            g.setStroke(1);
        }
        g.setFont(14, true);
        g.setColor(sel ? RGBA(255, 214, 90) : pal::White);
        g.drawString(h.name, kCharX + 14, y + 22);
        g.setFont(11, false);
        g.setColor(RGBA(255, 255, 255, 140));
        g.drawString(h.blurb, kCharX + 160, y + 22);
        if (h.armor > 0) {
            g.setColor(RGBA(120, 200, 255));
            g.drawString("ARMOR " + std::to_string(static_cast<int>(h.armor * 100)) + "%", kCharX + 470, y + 22);
        }
        shopState(g, sel, owned, h.price, profile.money, kCharX + kCharW - 14, y + 22);
        if (!profile.unlocked(prog::HELMET, i)) {
            lockOverlay(g, kCharX, y, kCharW, kHelH, 9, prog::requiredRank(prog::HELMET, i));
        }
    }

    g.setFont(13, true);
    g.setColor(kGold);
    g.drawString("NIGHT VISION  (" + promptName(game.settings(), settings::ACT_NVG) + " IN MISSION)", kCharX, 544);
    for (int i = 0; i < cosmetics::kNvgCount; i++) {
        const cosmetics::NvgDef& n = cosmetics::nvg(i);
        const double y = kNvgY + i * kNvgStep;
        const bool sel = profile.nvg == i;
        const bool owned = profile.ownsNvg(i);
        const bool hot = hoverCosmetic_ == 200 + i;
        panel(g, kCharX, y, kCharW, kNvgH, 9, sel ? 210 : hot ? 190 : 140);
        if (sel) {
            g.setColor(kGold);
            g.setStroke(2);
            g.drawRoundRect(kCharX, y, kCharW, kNvgH, 9, 9);
            g.setStroke(1);
        }
        if (i > 0) {
            g.setColor(n.tint);
            g.fillOval(kCharX + 12, y + 9, 16, 16);
        }
        g.setFont(14, true);
        g.setColor(sel ? RGBA(255, 214, 90) : pal::White);
        g.drawString(n.name, kCharX + 40, y + 22);
        g.setFont(11, false);
        g.setColor(RGBA(255, 255, 255, 140));
        g.drawString(n.blurb, kCharX + 220, y + 22);
        shopState(g, sel, owned, n.price, profile.money, kCharX + kCharW - 14, y + 22);
        if (!profile.unlocked(prog::NVG, i)) {
            lockOverlay(g, kCharX, y, kCharW, kNvgH, 9, prog::requiredRank(prog::NVG, i));
        }
    }
    if (noticeT_ > 0) {
        g.setFont(15, true);
        g.setColor(RGBA(255, 110, 90, static_cast<int>(255 * std::min(1.0, noticeT_))));
        centered(g, notice_, kCharX + kCharW / 2.0, 690);
    }
}

void MainMenu::draw(Canvas& g, double time, const Profile& profile, const Game& game) const {
    g.fillVerticalGradient(0, 0, WIDTH, HEIGHT, RGBA(0, 0, 0, 120), RGBA(0, 0, 0, 215));

    g.setFont(40, true);
    g.setColor(RGBA(0, 0, 0, 120));
    g.drawString(gameinfo::kName, 52, 66);
    g.setColor(pal::White);
    g.drawString(gameinfo::kName, 50, 63);
    g.setFont(13, true);
    g.setColor(kGold);
    g.drawString("STEALTH   /   SOUND   /   TACTICS", 52, 82);

    // Money chip.
    {
        const std::string m = money(profile.money);
        g.setFont(20, true);
        const double w = g.stringWidth(m) + 40;
        panel(g, WIDTH - 50 - w, 40, w, 40, 20, 190);
        g.setColor(RGBA(120, 230, 140));
        g.drawString(m, WIDTH - 50 - w + 20, 67);
        // Rank badge beside it: number and name, with the way to the next rank as a thin bar under them.
        const int r = profile.rank();
        const std::string x = std::to_string(r) + "  " + prog::rankName(r);
        g.setFont(15, true);
        const double xw = std::max(150.0, static_cast<double>(g.stringWidth(x)) + 40);
        const double bx = WIDTH - 60 - w - xw;
        panel(g, bx, 40, xw, 40, 20, 190);
        g.setColor(kGold);
        g.drawString(x, bx + 20, 62);
        g.setColor(RGBA(255, 255, 255, 40));
        g.fillRoundRect(bx + 20, 68, xw - 40, 4, 2, 2);
        g.setColor(kGold);
        g.fillRoundRect(bx + 20, 68, (xw - 40) * prog::rankProgress(profile.xp), 4, 2, 2);
    }

    // Tabs.
    const char* const tabs[4] = {"1  MAP", "2  LOADOUT", "3  CHARACTER", "4  GUNSMITH"};
    for (int i = 0; i < 4; i++) {
        const double x = kTabX0 + i * 184;
        const bool sel = tab_ == i;
        const double e = menuHover().at(uiease::HoverSet::key(x, kTabY), hoverTab_ == i);
        g.setColor(sel ? RGBA(255, 196, 60, 235) : RGBA(255, 255, 255, static_cast<int>(28 + 32 * e)));
        g.fillRoundRect(x, kTabY, 172, 38, 19, 19);
        g.setFont(15, true);
        g.setColor(sel ? RGBA(20, 18, 12) : pal::White);
        centered(g, tabs[i], x + 86, kTabY + 25);
    }

    switch (tab_) {
        case 0: drawMapTab(g, time, game, profile, difficultyLevel()); break;
        case 1: drawLoadoutTab(g, time, profile, game); break;
        case 2: drawCharacterTab(g, time, profile, game); break;
        default: drawGunsmithTab(g, time, profile, game); break;
    }
    // A new tab's page comes up out of the dark instead of in one frame.
    if (drawnTab_ != tab_) {
        tabSince_ = drawnTab_ < 0 ? -1e9 : time;   // (not on the menu's first frame)
        drawnTab_ = tab_;
    }
    const double cover = uiease::fadeLeft(time - tabSince_, bal::UI_TAB_FADE);
    if (cover > 0) {
        g.setColor(RGBA(0, 0, 0, static_cast<int>(255 * bal::UI_TAB_FADE_PEAK * cover)));
        g.fillRect(0, kTabY + 44, WIDTH, kButtonY - kTabY - 52);
    }

    button(g, mainButtonX(0), kButtonY, "DEPLOY", true, hoverButton_ == 0);
    button(g, mainButtonX(1), kButtonY, "SETTINGS", false, hoverButton_ == 1);
    button(g, mainButtonX(2), kButtonY, "QUIT", false, hoverButton_ == 2);

    if (game.settings().keysChanged) {
        // An update's new default key was already one of the player's own: that action is now unbound (#79).
        g.setFont(12, true);
        g.setColor(RGBA(255, 196, 90));
        centered(g, "SOME KEYBINDS CHANGED IN THIS UPDATE: CHECK SETTINGS > KEYBINDS", WIDTH / 2.0, HEIGHT - 12);
    } else {
        g.setFont(12, false);
        g.setColor(RGBA(255, 255, 255, 150));
        centered(g, menuFooterHint(tab_), WIDTH / 2.0, HEIGHT - 12);
    }
    g.setFont(12, false);
    g.setColor(RGBA(255, 255, 255, 80));
    rightAligned(g, std::string("v") + gameinfo::kVersion, WIDTH - 14, HEIGHT - 12);   // (#72)
    quitPrompt_.draw(g);
}

// ============================================================
// CONFIRM PROMPT (#110)
// ============================================================

namespace {

constexpr double kPromptW = 480, kPromptH = 190, kPromptBtnW = 190;

} // namespace

void ConfirmPrompt::buttonCentre(int i, double& x, double& y) {
    x = WIDTH / 2.0 + (i == 0 ? -1 : 1) * (kPromptBtnW / 2.0 + 12);
    y = HEIGHT / 2.0 + kPromptH / 2.0 - 24 - kButtonH / 2.0;
}

ConfirmPrompt::Answer ConfirmPrompt::step(const MenuInput& in) {
    if (!open_) {
        return Answer::Pending;
    }
    auto close = [&](Answer a) {
        open_ = false;
        focus_ = 1;
        return a;
    };
    if (in.esc) {
        return close(Answer::Cancelled);
    }
    for (int i = 0; i < 2; i++) {
        double cx, cy;
        buttonCentre(i, cx, cy);
        if (inside(in.mx, in.my, cx - kPromptBtnW / 2.0, cy - kButtonH / 2.0, kPromptBtnW, kButtonH)) {
            focus_ = i;
            if (in.click) {
                return close(i == 0 ? Answer::Confirmed : Answer::Cancelled);
            }
        }
    }
    if (in.left || in.up) {
        focus_ = 0;
    }
    if (in.right || in.down) {
        focus_ = 1;
    }
    if (in.enter) {
        return close(focus_ == 0 ? Answer::Confirmed : Answer::Cancelled);
    }
    return Answer::Pending;
}

void ConfirmPrompt::draw(Canvas& g) const {
    if (!open_) {
        return;
    }
    g.setColor(RGBA(0, 0, 0, 170));
    g.fillRect(0, 0, WIDTH, HEIGHT);
    const double x = WIDTH / 2.0 - kPromptW / 2.0, y = HEIGHT / 2.0 - kPromptH / 2.0;
    panel(g, x, y, kPromptW, kPromptH, 18, 235);
    const auto measure = [&](const std::string& s) { return g.stringWidth(s); };
    g.setFont(26, true);
    g.setColor(pal::White);
    centered(g, textfit::fit(title_, kPromptW - 40, measure), WIDTH / 2.0, y + 46);
    g.setFont(14, false);
    g.setColor(RGBA(255, 255, 255, 170));
    const std::vector<std::string> lines = textfit::wrap(detail_, kPromptW - 56, 2, measure);
    for (size_t i = 0; i < lines.size(); i++) {
        centered(g, lines[i], WIDTH / 2.0, y + 76 + 20.0 * static_cast<double>(i));
    }
    for (int i = 0; i < 2; i++) {
        double cx, cy;
        buttonCentre(i, cx, cy);
        button(g, cx - kPromptBtnW / 2.0, cy - kButtonH / 2.0, i == 0 ? "CONFIRM" : "CANCEL", i == focus_, i == focus_,
               kPromptBtnW);
    }
}

// ============================================================
// PAUSE MENU
// ============================================================

namespace {

constexpr int kPauseCount = 8;
constexpr int kPauseControls = 5;   // the item that opens the reference on this screen (#879)
const char* const kPauseItems[kPauseCount] = {"RESUME", "RESTART MAP", "NEW MAP", "LOADOUT", "SETTINGS", "CONTROLS", "MAIN MENU", "QUIT"};
constexpr int kPauseItemY = 270;
constexpr int kPauseStep = 52;

} // namespace

int PauseMenu::itemAt(double mx, double my) const {
    double x = WIDTH / 2.0 - kButtonW / 2.0;
    for (int i = 0; i < kPauseCount; i++) {
        double y = kPauseItemY + i * kPauseStep;
        if (inside(mx, my, x, y, kButtonW, kButtonH)) {
            return i;
        }
    }
    return -1;
}

void PauseMenu::itemCentre(int i, double& x, double& y) {
    x = WIDTH / 2.0;
    y = kPauseItemY + i * kPauseStep + kButtonH / 2.0;
}

MenuAction PauseMenu::update() {
    MenuInput in = readMenuInput();
    in.up = in.up || IsKeyPressed(KEY_W);
    in.down = in.down || IsKeyPressed(KEY_S);
    return step(in);
}

MenuAction PauseMenu::step(const MenuInput& in) {
    static const MenuAction kActions[kPauseCount] = {MenuAction::Resume, MenuAction::Restart, MenuAction::NewMap, MenuAction::Loadout,
                                                     MenuAction::Settings, MenuAction::None, MenuAction::MainMenu, MenuAction::Quit};
    if (prompt_.isOpen()) {
        if (prompt_.step(in) == ConfirmPrompt::Answer::Confirmed) {
            const MenuAction a = pending_;
            pending_ = MenuAction::None;
            hover_ = 0;
            return a;
        }
        return MenuAction::None;
    }
    if (controls_) {
        controls_ = !(in.esc || in.enter || in.click);
        return MenuAction::None;
    }
    int at = itemAt(in.mx, in.my);
    if (at >= 0) {
        hover_ = at;
    }
    if (in.esc) {
        hover_ = 0;
        return MenuAction::Resume;
    }
    if (in.up) {
        hover_ = (hover_ + kPauseCount - 1) % kPauseCount;
    }
    if (in.down) {
        hover_ = (hover_ + 1) % kPauseCount;
    }
    if (in.enter || (in.click && at >= 0)) {
        if (hover_ == kPauseControls) {
            controls_ = true;
            return MenuAction::None;
        }
        const MenuAction chosen = kActions[hover_];
        switch (chosen) {
            case MenuAction::Restart:
                prompt_.open("RESTART THE MAP?", "The same map from the start. Progress will be lost.");
                break;
            case MenuAction::NewMap:
                prompt_.open("START A NEW MAP?", "A fresh map. Progress in this mission will be lost.");
                break;
            case MenuAction::Loadout:
                prompt_.open("LEAVE THE MISSION?", "Changing loadout starts a new map. Progress will be lost.");
                break;
            case MenuAction::MainMenu:
                prompt_.open("LEAVE THE MISSION?", "Progress in this mission will be lost.");
                break;
            case MenuAction::Quit:
                prompt_.open("QUIT TO DESKTOP?", "Progress in this mission will be lost.");
                break;
            default:
                hover_ = 0;
                return chosen;
        }
        pending_ = chosen;
    }
    return MenuAction::None;
}

void PauseMenu::draw(Canvas& g, const std::string& mapName, const std::vector<std::string>& footer,
                     const settings::Settings* bindings) const {
    if (controls_ && bindings) {
        drawControls(g, *bindings);
        return;
    }
    g.setColor(RGBA(0, 0, 0, 150));
    g.fillRect(0, 0, WIDTH, HEIGHT);
    const double h = kPauseCount * kPauseStep + 150;
    panel(g, WIDTH / 2.0 - 150, kPauseItemY - 110, 300, h, 18, 200);
    g.setFont(32, true);
    g.setColor(pal::White);
    centered(g, "PAUSED", WIDTH / 2.0, kPauseItemY - 54);
    g.setFont(13, false);
    g.setColor(RGBA(255, 255, 255, 140));
    centered(g, "MAP: " + mapName, WIDTH / 2.0, kPauseItemY - 28);
    for (int i = 0; i < kPauseCount; i++) {
        button(g, WIDTH / 2.0 - kButtonW / 2.0, kPauseItemY + i * kPauseStep, kPauseItems[i], i == hover_,
               i == hover_);
    }
    g.setFont(12, false);
    for (size_t k = 0; k < footer.size(); k++) {
        g.setColor(RGBA(255, 255, 255, k == 0 ? 235 : 205));   // over the dimmed view, which can be a pale wall (#1163)
        centered(g, footer[k], WIDTH / 2.0, kPauseItemY - 110 + h + 24 + 18.0 * k);
    }
    prompt_.draw(g);
}

// ============================================================
// SETTINGS MENU
// ============================================================

namespace {

using settings::Settings;

enum class RowKind { Slider, Choice, Action };

struct SettingsRow {
    const char* label;
    RowKind kind;
    int options;          // choices (sliders: 0)
    int section;
};

// The settings come on pages (#98): the tabs under the title pick one. A section sits on one page.
const char* const kSectionNames[] = {"CONTROLS", "AUDIO", "COMFORT", "CONTROLLER", "WINDOW"};
constexpr int kSectionPage[] = {0, 1, 0, 2, 3};
const char* const kPageNames[] = {"GAME", "AUDIO", "CONTROLLER", "DISPLAY"};
constexpr int kSettingsPages = sizeof(kPageNames) / sizeof(kPageNames[0]);
constexpr int kSettingsSections = sizeof(kSectionNames) / sizeof(kSectionNames[0]);
static_assert(sizeof(kSectionPage) / sizeof(kSectionPage[0]) == kSettingsSections);

enum Row { R_SENS, R_AIM, R_VERT, R_PAD, R_LOOK_DEAD, R_MOVE_DEAD, R_CURVE, R_PAD_INVERT, R_INVERT, R_MOUSE_SMOOTH, R_CROUCH_MODE, R_SPRINT_MODE, R_LEAN_MODE, R_AIM_MODE, R_MASTER, R_EFFECTS, R_AMBIENCE, R_WEATHER, R_VOICE, R_UI, R_MUSIC, R_FLASH_COLOR, R_FLASH_STRENGTH, R_LIGHTNING, R_GORE, R_FLINCH, R_SHAKE, R_BOB, R_FOV, R_SMOOTH, R_LENS, R_HUD, R_COLORBLIND, R_REPLAY_TIPS,
    R_DISPLAY_MODE, R_WINDOW_RESOLUTION,
    R_COUNT };

constexpr SettingsRow kRows[R_COUNT] = {
    {"MOUSE SENSITIVITY", RowKind::Slider, 0, 0},
    {"AIM SENSITIVITY", RowKind::Slider, 0, 0},
    {"VERTICAL SENSITIVITY", RowKind::Slider, 0, 0},
    {"CONTROLLER LOOK SPEED", RowKind::Slider, 0, 3},
    {"LOOK DEAD ZONE", RowKind::Slider, 0, 3},
    {"MOVE DEAD ZONE", RowKind::Slider, 0, 3},
    {"LOOK CURVE", RowKind::Slider, 0, 3},
    {"CONTROLLER INVERT Y", RowKind::Choice, 2, 3},
    {"MOUSE INVERT Y", RowKind::Choice, 2, 0},
    {"MOUSE SMOOTHING", RowKind::Choice, 2, 0},
    {"CROUCH", RowKind::Choice, settings::MODE_COUNT, 0},
    {"SPRINT", RowKind::Choice, settings::MODE_COUNT, 0},
    {"LEAN", RowKind::Choice, settings::MODE_COUNT, 0},
    {"AIM DOWN SIGHTS", RowKind::Choice, settings::MODE_COUNT, 0},
    {"MASTER VOLUME", RowKind::Slider, 0, 1},
    {"EFFECTS", RowKind::Slider, 0, 1},
    {"AMBIENCE", RowKind::Slider, 0, 1},
    {"RAIN AND THUNDER", RowKind::Slider, 0, 1},
    {"VOICES", RowKind::Slider, 0, 1},
    {"MENU SOUNDS", RowKind::Slider, 0, 1},
    {"MUSIC", RowKind::Slider, 0, 1},
    {"FLASHBANG COLOR", RowKind::Choice, settings::FLASH_COLOR_COUNT, 2},
    {"FLASHBANG STRENGTH", RowKind::Slider, 0, 2},
    {"LIGHTNING FLASHES", RowKind::Choice, settings::LIGHTNING_COUNT, 2},
    {"GORE", RowKind::Choice, 2, 2},
    {"HIT FLINCH", RowKind::Slider, 0, 2},
    {"CAMERA SHAKE", RowKind::Slider, 0, 2},
    {"HEAD AND GUN BOB", RowKind::Slider, 0, 2},
    {"FIELD OF VIEW", RowKind::Slider, 0, 2},
    {"EDGE SMOOTHING", RowKind::Choice, settings::SMOOTH_COUNT, 2},
    {"LENS EFFECTS", RowKind::Choice, lens::LENS_COUNT, 2},
    {"HUD", RowKind::Choice, settings::HUD_COUNT, 2},
    {"COLOR BLIND PALETTE", RowKind::Choice, settings::CB_COUNT, 2},
    {"REPLAY TIPS", RowKind::Action, 0, 2},
    {"WINDOW MODE", RowKind::Choice, settings::DISPLAY_MODE_COUNT, 4},
    {"WINDOWED RESOLUTION", RowKind::Choice, settings::kWindowResolutionCount, 4},
};

constexpr double kPanelW = 760;
constexpr double kPanelX = (WIDTH - kPanelW) / 2.0;
constexpr double kPanelY = 56;
constexpr double kControlX = kPanelX + 300;
constexpr double kControlW = kPanelW - 336;       // right edge sits 36 inside the panel
constexpr double kTrackW = kControlW - 84;        // room for the value text
constexpr double kSettingsButtonY = 712;
constexpr double kPageTabY = kPanelY + 58;   // the page tabs, under the title
constexpr double kPageTabW = 150, kPageTabH = 26;
constexpr double kRowTop = 172;

constexpr int rowPage(int i) { return kSectionPage[kRows[i].section]; }
// How many row heights down its page row i sits: the rows above it there, plus a gap for each section heading
// after the page's first.
constexpr int rowSlot(int i) {
    int slot = 0;
    int section = -1;
    for (int j = 0; j <= i; j++) {
        if (rowPage(j) != rowPage(i)) {
            continue;
        }
        if (section >= 0) {
            slot += kRows[j].section != section ? 2 : 1;
        }
        section = kRows[j].section;
    }
    return slot;
}
constexpr int lastRowOn(int page) {
    int last = -1;
    for (int i = 0; i < R_COUNT; i++) {
        if (rowPage(i) == page) last = i;
    }
    return last;
}
constexpr int kMaxPageSlots = [] {
    int most = 0;
    for (int p = 0; p < kSettingsPages; p++) most = std::max(most, rowSlot(lastRowOn(p)) + 1);
    return most;
}();
// Rows close up to fit when more are added: the last row of the fullest page and the note under it stay above the
// buttons.
constexpr double kSetRowStep = std::min(28.0, (kSettingsButtonY - kRowTop - 27) / kMaxPageSlots);
constexpr double kSetRowH = kSetRowStep - 1;

double rowY(int i) {
    return kRowTop + rowSlot(i) * kSetRowStep;
}
double tabX(int page) {
    return WIDTH / 2.0 - kSettingsPages * (kPageTabW + 8) / 2.0 + 4 + page * (kPageTabW + 8);
}

double sliderMin(int row) {
    if (row == R_CURVE) return 1.0;
    return row == R_SENS || row == R_AIM || row == R_PAD ? Settings::kSensMin : row == R_VERT ? Settings::kVertMin
         : row == R_FLASH_STRENGTH ? Settings::kFlashMin : row == R_FOV ? Settings::kFovMin : 0.0;
}
double sliderMax(int row) {
    if (row == R_CURVE) return 3.0;
    if (row == R_LOOK_DEAD || row == R_MOVE_DEAD) return 0.5;
    return row == R_SENS || row == R_AIM || row == R_PAD ? Settings::kSensMax : row == R_VERT ? Settings::kVertMax
         : row == R_FOV ? Settings::kFovMax : 1.0;
}
// The sensitivities move in steps of 0.01 (fine enough to match another game); the field of view in whole degrees;
// everything else in 0.05.
double sliderStep(int row) {
    if (row == R_LOOK_DEAD || row == R_MOVE_DEAD) return 0.01;
    return row == R_SENS || row == R_AIM || row == R_VERT || row == R_PAD ? 0.01 : row == R_FOV ? 1.0 : 0.05;
}
template <class S>
auto& sliderRef(S& s, int row) {
    switch (row) {
        case R_SENS: return s.mouseSens;
        case R_AIM: return s.aimSens;
        case R_VERT: return s.verticalSens;
        case R_LOOK_DEAD: return s.padDeadzone;
        case R_MOVE_DEAD: return s.padMoveDeadzone;
        case R_CURVE: return s.padCurve;
        case R_PAD: return s.padSens;
        case R_MASTER: return s.masterVolume;
        case R_WEATHER: return s.weatherVolume;
        case R_EFFECTS: return s.effectsVolume;
        case R_AMBIENCE: return s.ambienceVolume;
        case R_VOICE: return s.voiceVolume;
        case R_UI: return s.uiVolume;
        case R_MUSIC: return s.musicVolume;
        case R_FLINCH: return s.hitFlinch;
        case R_SHAKE: return s.cameraShake;
        case R_BOB: return s.viewBob;
        case R_FOV: return s.fov;
        default: return s.flashStrength;
    }
}
double sliderNorm(const Settings& s, int row) {
    return (sliderRef(s, row) - sliderMin(row)) / (sliderMax(row) - sliderMin(row));
}
// Every slider snaps to its step (sliderStep: 0.01 for the sensitivities, 5 % for the volumes).
void setSliderNorm(Settings& s, int row, double t) {
    t = std::max(0.0, std::min(1.0, t));
    double v = sliderMin(row) + t * (sliderMax(row) - sliderMin(row));
    sliderRef(s, row) = std::round(v / sliderStep(row)) * sliderStep(row);
    s.clamp();
}
std::string sliderText(const Settings& s, int row) {
    char buf[16];
    double v = sliderRef(s, row);
    if (row == R_CURVE) {
        std::snprintf(buf, sizeof buf, "%.2f", v);
    } else if (row == R_SENS || row == R_AIM || row == R_VERT || row == R_PAD) {
        std::snprintf(buf, sizeof buf, "%.2fx", v);
    } else if (row == R_FOV) {
        std::snprintf(buf, sizeof buf, "%d DEG", static_cast<int>(std::lround(v)));
    } else {
        std::snprintf(buf, sizeof buf, "%d%%", static_cast<int>(std::lround(v * 100)));
    }
    return buf;
}

int choiceValue(const Settings& s, int row) {
    switch (row) {
        case R_MOUSE_SMOOTH: return s.mouseSmoothing;
        case R_CROUCH_MODE: return s.crouchMode;
        case R_SPRINT_MODE: return s.sprintMode;
        case R_LEAN_MODE: return s.leanMode;
        case R_AIM_MODE: return s.aimMode;
        case R_PAD_INVERT: return s.padInvertY;
        case R_INVERT: return s.invertY ? 1 : 0;
        case R_GORE: return s.gore ? 1 : 0;
        case R_FLASH_COLOR: return s.flashColor;
        case R_SMOOTH: return s.smoothing;
        case R_LENS: return s.lens;
        case R_HUD: return s.hud;
        case R_COLORBLIND: return s.colorblind;
        case R_DISPLAY_MODE: return s.displayMode;
        case R_WINDOW_RESOLUTION: return s.windowResolution;
        default: return s.lightning;
    }
}
void setChoice(Settings& s, int row, int v) {
    switch (row) {
        case R_MOUSE_SMOOTH: s.mouseSmoothing = v != 0; break;
        case R_CROUCH_MODE: s.crouchMode = v; break;
        case R_SPRINT_MODE: s.sprintMode = v; break;
        case R_LEAN_MODE: s.leanMode = v; break;
        case R_AIM_MODE: s.aimMode = v; break;
        case R_PAD_INVERT: s.padInvertY = v != 0; break;
        case R_INVERT: s.invertY = v != 0; break;
        case R_GORE: s.gore = v != 0; break;
        case R_FLASH_COLOR: s.flashColor = v; break;
        case R_SMOOTH: s.smoothing = v; break;
        case R_LENS: s.lens = v; break;
        case R_HUD: s.hud = v; break;
        case R_COLORBLIND: s.colorblind = v; break;
        case R_DISPLAY_MODE: s.displayMode = v; break;
        case R_WINDOW_RESOLUTION: s.windowResolution = v; break;
        default: s.lightning = v; break;
    }
    s.clamp();
}
std::string choiceName(int row, int i) {
    if (row == R_DISPLAY_MODE) {
        constexpr const char* names[] = {"WINDOWED", "BORDERLESS", "FULLSCREEN"};
        return names[i];
    }
    if (row == R_WINDOW_RESOLUTION) {
        const auto size = settings::kWindowResolutions[i];
        return std::to_string(size.width) + " x " + std::to_string(size.height);
    }
    if (row == R_PAD_INVERT || row == R_INVERT || row == R_MOUSE_SMOOTH || row == R_GORE) return i ? "ON" : "OFF";
    if (row == R_FLASH_COLOR) return settings::flashColorName(i);
    if (row >= R_CROUCH_MODE && row <= R_AIM_MODE) return settings::holdModeName(i);
    if (row == R_SMOOTH) return settings::smoothingName(i);
    if (row == R_LENS) return lens::modeName(i);
    if (row == R_HUD) return settings::hudName(i);
    if (row == R_COLORBLIND) return settings::colorBlindName(i);
    return settings::lightningName(i);
}

// The choice pills end flush with the column's right edge. A row of two (OFF / ON) takes the width of three, so its
// pills sit where the rows above and below have theirs instead of as one wide bar of its own (#1157).
double pillW(int n) {
    const int columns = std::max(n, 3);
    return (kControlW - 8.0 * (columns - 1)) / columns;
}
double pillX(int i, int n) {
    return kControlX + kControlW - (n - i) * (pillW(n) + 8) + 8;
}

// Three buttons on the settings page (BACK, KEYBINDS, RESET); two on the keybinds page (BACK, RESET).
double backX(bool keys) { return keys ? WIDTH / 2.0 - kButtonW - 10 : WIDTH / 2.0 - kButtonW * 1.5 - 20; }
double keysBtnX() { return WIDTH / 2.0 - kButtonW / 2.0; }
double resetX(bool keys) { return keys ? WIDTH / 2.0 + 10 : WIDTH / 2.0 + kButtonW * 0.5 + 20; }

constexpr int kKeyRows = (settings::ACTION_COUNT + 1) / 2;   // actions per column on the keybinds page (two columns)
constexpr double kKeyRowH = 27;   // (room for 21 rows a column)
constexpr double kKeyColW = 330;
double keyColX(int a) { return kPanelX + 36 + (a / kKeyRows) * (kKeyColW + 24); }
double keyRowY(int a) { return 128 + (a % kKeyRows) * kKeyRowH; }
constexpr double kKeyBoxW = 120;

} // namespace

bool SettingsMenu::rowsFit() {
    for (int p = 0; p < kSettingsPages; p++) {
        const int last = lastRowOn(p);
        if (last < 0 || rowY(last) + kSetRowH + 22 > kSettingsButtonY - 4) {
            return false;
        }
    }
    return kSetRowH >= 20 && kPageTabY + kPageTabH < kRowTop - 20;   // (20: room for 24 row heights on a page)
}

bool SettingsMenu::keyLayoutFits() {
    for (int a = 0; a < settings::ACTION_COUNT; a++) {
        if (keyColX(a) + kKeyColW > kPanelX + kPanelW + 1e-9 || keyRowY(a) + kKeyRowH > kPanelY + 664 - 1e-9) {
            return false;
        }
    }
    return true;
}

const char* menuFooterHint(int tab) {
#ifdef DEADZONE_METAL_CANVAS
    // On a controller (#873): past the map tab the left stick moves a pointer (platform/ogre/GameUi.cpp).
    if (padPrompts()) {
        return tab == 0 ? "RB  NEXT PAGE      A  DEPLOY      B  QUIT"
                        : "RB  NEXT PAGE    LEFT STICK  POINT    A  CLICK    X  RIGHT CLICK    RIGHT STICK  SCROLL    B  QUIT";
    }
#endif
    return tab <= 1 ? "TAB  NEXT PAGE      ENTER  DEPLOY      ESC  QUIT"
                    : "TAB  NEXT PAGE      CLICK THE DEPLOY BUTTON      ESC  QUIT";
}

std::string keyShort(int code) {
    static const char* const mouse[] = {"LMB", "RMB", "MMB"};
    const int b = code - settings::kMouseBase;
    return b >= 0 && b < 3 ? mouse[b] : keyName(code);
}

void hudPill(Canvas& g, double x, double y, double w, double h, double r) {
    g.setColor(RGBA(4, 5, 7, 215));
    g.fillRoundRect(x, y, w, h, r, r);
}

void hudText(Canvas& g, const std::string& s, double x, double y, RGBA colour) {
    g.setColor(RGBA(0, 0, 0, static_cast<int>(colour.a * 190.0 / 255.0)));   // fades with the label
    g.drawString(s, x + 1, y + 1);
    g.setColor(colour);
    g.drawString(s, x, y);
}

int effectBar(const std::string& label) {
    if (label == "DAMAGE") return smith::DAMAGE;
    if (label == "RECOIL") return smith::CONTROL;
    if (label == "ACCURACY" || label == "HIP ACCURACY") return smith::ACCURACY;
    if (label == "SIGHTS UP" || label == "RELOAD TIME") return smith::HANDLING;
    if (label == "WALKING SPEED") return smith::MOBILITY;
    if (label == "REPORT" || label == "MUZZLE FLASH") return smith::STEALTH;
    return -1;   // MAGAZINE and ZOOM: no bar shows them
}

bool padPrompts() { return pad::reader().lastInputWasGamepad(); }

std::string promptName(const settings::Settings& s, int action, bool brief) {
    if (padPrompts()) {
        if (action == settings::ACT_FORWARD || action == settings::ACT_BACK || action == settings::ACT_LEFT ||
            action == settings::ACT_RIGHT) {
            return "LEFT STICK";
        }
        return pad::codeName(s.padKeys[action]);
    }
    return brief ? keyShort(s.keys[action]) : keyName(s.keys[action]);
}

std::string keyName(int code) {
    if (code == settings::kKeyNone) {
        return "UNBOUND";
    }
    if (code == settings::kWheelUp) {
        return "WHEEL UP";
    }
    if (code == settings::kWheelDown) {
        return "WHEEL DOWN";
    }
    if (code >= settings::kMouseBase) {
        const int b = code - settings::kMouseBase;
        static const char* const names[] = {"LEFT CLICK", "RIGHT CLICK", "MIDDLE CLICK"};
        return b >= 0 && b < 3 ? names[b] : "MOUSE " + std::to_string(b + 1);
    }
    if ((code >= 'A' && code <= 'Z') || (code >= '0' && code <= '9')) {
        return std::string(1, static_cast<char>(code));
    }
    // Saved bindings use GLFW codes, including keys outside the shared menu input subset.
    if (code >= 320 && code <= 329) {
        return "KP " + std::to_string(code - 320);
    }
    if (code >= KEY_F1 && code <= 314) {
        return "F" + std::to_string(code - KEY_F1 + 1);
    }
    switch (code) {
        case 256: return "ESC";
        case 260: return "INSERT";
        case 261: return "DELETE";
        case 266: return "PAGE UP";
        case 267: return "PAGE DOWN";
        case 268: return "HOME";
        case 269: return "END";
        case 280: return "CAPS LOCK";
        case 281: return "SCROLL LOCK";
        case 282: return "NUM LOCK";
        case 283: return "PRINT SCREEN";
        case 284: return "PAUSE";
        case 330: return "KP .";
        case 331: return "KP /";
        case 332: return "KP *";
        case 333: return "KP -";
        case 334: return "KP +";
        case 335: return "KP ENTER";
        case 336: return "KP =";
        case 343: case 347: return "SUPER";
        case 348: return "MENU";
        case KEY_SPACE: return "SPACE";
        case KEY_LEFT_SHIFT: case KEY_RIGHT_SHIFT: return "SHIFT";
        case KEY_LEFT_CONTROL: case KEY_RIGHT_CONTROL: return "CTRL";
        case KEY_LEFT_ALT: case KEY_RIGHT_ALT: return "ALT";
        case KEY_TAB: return "TAB";
        case KEY_ENTER: return "ENTER";
        case KEY_BACKSPACE: return "BACKSPACE";
        case KEY_UP: return "UP";
        case KEY_DOWN: return "DOWN";
        case KEY_LEFT: return "LEFT";
        case KEY_RIGHT: return "RIGHT";
        case KEY_APOSTROPHE: return "'";
        case KEY_COMMA: return ",";
        case KEY_MINUS: return "-";
        case KEY_PERIOD: return ".";
        case KEY_SLASH: return "/";
        case KEY_SEMICOLON: return ";";
        case KEY_EQUAL: return "=";
        case KEY_LEFT_BRACKET: return "[";
        case KEY_RIGHT_BRACKET: return "]";
        case KEY_BACKSLASH: return "\\";
        case KEY_GRAVE: return "`";
        default: return "KEY " + std::to_string(code);
    }
}

int SettingsMenu::rowAt(double mx, double my) const {
    for (int i = 0; i < R_COUNT; i++) {
        if (rowPage(i) == page_ && inside(mx, my, kPanelX + 16, rowY(i), kPanelW - 32, kSetRowH)) {
            return i;
        }
    }
    return -1;
}

void SettingsMenu::openPage(int page) {
    page_ = std::max(0, std::min(kSettingsPages - 1, page));
    drag_ = -1;
    focus_ = 0;
    while (rowPage(focus_) != page_) {
        focus_++;
    }
}

int SettingsMenu::pageCount() { return kSettingsPages; }
int SettingsMenu::pageOfRow(int row) { return row >= 0 && row < R_COUNT ? rowPage(row) : -1; }
int SettingsMenu::rowCount() { return R_COUNT; }

MenuAction SettingsMenu::update(Settings& s, Profile* profile) {
    if (keysPage_) {
        return updateKeys(s);
    }
    const Vector2 m = menuInput::pointerPosition();
    if (pad::reader().pressed(pad::FACE_X)) {
        keysPage_ = padPage_ = true;
        keyFocus_ = 0;
        keyFocusHot_ = false;
        listening_ = -1;
        return MenuAction::None;
    }
    const Settings before = s;
    const bool moved = m.x != lastMx_ || m.y != lastMy_;
    lastMx_ = m.x;
    lastMy_ = m.y;

    hoverButton_ = inside(m.x, m.y, backX(false), kSettingsButtonY, kButtonW, kButtonH) ? 0
                 : inside(m.x, m.y, resetX(false), kSettingsButtonY, kButtonW, kButtonH) ? 1
                 : inside(m.x, m.y, keysBtnX(), kSettingsButtonY, kButtonW, kButtonH) ? 2 : -1;
    for (int p = 0; p < kSettingsPages; p++) {
        if (inside(m.x, m.y, tabX(p), kPageTabY, kPageTabW, kPageTabH)) {
            hoverButton_ = 3 + p;
        }
    }
    const int at = rowAt(m.x, m.y);
    if (moved && at >= 0 && drag_ < 0) {
        focus_ = at;
    }

    // Enter (pad A) presses a focused button row; on any other row it leaves, as Esc does.
    if (IsKeyPressed(KEY_ENTER) && kRows[focus_].kind == RowKind::Action && rowPage(focus_) == page_ && profile) {
        profile->replayTips();
        return MenuAction::ProfileChanged;
    }
    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_ENTER)) {
        drag_ = -1;
        return MenuAction::Back;
    }
    if (IsKeyPressed(KEY_TAB)) {
        const bool back = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
        openPage((page_ + (back ? kSettingsPages - 1 : 1)) % kSettingsPages);
    }
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) {
        do focus_ = (focus_ + R_COUNT - 1) % R_COUNT; while (rowPage(focus_) != page_);
    }
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) {
        do focus_ = (focus_ + 1) % R_COUNT; while (rowPage(focus_) != page_);
    }
    const int dir = (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D) ? 1 : 0) -
                    (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A) ? 1 : 0);
    if (dir != 0) {
        if (kRows[focus_].kind == RowKind::Slider) {
            // One step per press (0.01 on a sensitivity); with Shift ten steps (#69).
            const bool coarse = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
            const double step = sliderStep(focus_) * (coarse ? 10 : 1) / (sliderMax(focus_) - sliderMin(focus_));
            setSliderNorm(s, focus_, sliderNorm(s, focus_) + dir * step);
        } else if (kRows[focus_].kind == RowKind::Action) {
            if (profile) {
                profile->replayTips();
                return MenuAction::ProfileChanged;
            }
        } else {
            const int n = kRows[focus_].options;
            setChoice(s, focus_, (choiceValue(s, focus_) + dir + n) % n);
        }
    }

    bool released = false;
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (hoverButton_ == 0) {
            return MenuAction::Back;
        }
        if (hoverButton_ == 2) {
            padPage_ = false;
            keysPage_ = true;
            keyFocus_ = 0;
            keyFocusHot_ = false;
            listening_ = -1;
            if (s.keysChanged) {
                s.keysChanged = false;   // the update notice has been followed (#79)
                return MenuAction::SettingsChanged;   // (so the front end keeps the cleared flag)
            }
            return MenuAction::None;
        }
        if (hoverButton_ >= 3) {
            openPage(hoverButton_ - 3);
            return MenuAction::None;
        }
        if (hoverButton_ == 1) {
            Settings fresh;
            std::copy(s.padKeys, s.padKeys + settings::ACTION_COUNT, fresh.padKeys);
            std::copy(s.keys, s.keys + settings::ACTION_COUNT, fresh.keys);   // keybinds have their own reset
            s = fresh;
        } else if (at >= 0) {
            focus_ = at;
            if (kRows[at].kind == RowKind::Slider) {
                if (m.x >= kControlX - 12 && m.x <= kControlX + kTrackW + 12) {
                    drag_ = at;
                }
            } else if (kRows[at].kind == RowKind::Action) {
                if (profile) {
                    profile->replayTips();
                    return MenuAction::ProfileChanged;
                }
            } else {
                const int n = kRows[at].options;
                for (int i = 0; i < n; i++) {
                    if (inside(m.x, m.y, pillX(i, n), rowY(at), pillW(n), kSetRowH)) {
                        setChoice(s, at, i);
                    }
                }
            }
        }
    }
    if (drag_ >= 0) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            setSliderNorm(s, drag_, (m.x - kControlX) / kTrackW);
        } else {
            drag_ = -1;
            released = true;
        }
    }

    // Compare the same values the rows display, including other pages
    // affected by RESET DEFAULTS. A drag release still requests a save.
    for (int row = 0; row < R_COUNT; ++row) {
        const bool changed = kRows[row].kind == RowKind::Slider
            ? sliderRef(before, row) != sliderRef(s, row)
            : kRows[row].kind == RowKind::Choice && choiceValue(before, row) != choiceValue(s, row);
        if (changed) return MenuAction::SettingsChanged;
    }
    return released ? MenuAction::SettingsChanged : MenuAction::None;
}

void SettingsMenu::draw(Canvas& g, const Settings& s) const {
    if (keysPage_) {
        drawKeys(g, s);
        return;
    }
    g.setColor(RGBA(0, 0, 0, 170));
    g.fillRect(0, 0, WIDTH, HEIGHT);
    panel(g, kPanelX, kPanelY, kPanelW, kSettingsButtonY + kButtonH + 22 - kPanelY, 18, 215);

    g.setFont(32, true);
    g.setColor(pal::White);
    centered(g, "SETTINGS", WIDTH / 2.0, kPanelY + 46);

    for (int p = 0; p < kSettingsPages; p++) {
        const bool sel = p == page_;
        g.setColor(sel ? RGBA(255, 196, 60, 235) : hoverButton_ == 3 + p ? RGBA(255, 255, 255, 60) : RGBA(255, 255, 255, 28));
        g.fillRoundRect(tabX(p), kPageTabY, kPageTabW, kPageTabH, 18, 18);
        g.setFont(13, true);
        g.setColor(sel ? RGBA(20, 18, 12) : pal::White);
        centered(g, kPageNames[p], tabX(p) + kPageTabW / 2.0, kPageTabY + kPageTabH - 8);
    }

    for (int sec = 0; sec < kSettingsSections; sec++) {
        if (kSectionPage[sec] != page_) {
            continue;
        }
        int first = 0;
        while (kRows[first].section != sec) {
            first++;
        }
        g.setFont(12, true);
        g.setColor(kGold);
        g.drawString(kSectionNames[sec], kPanelX + 36, rowY(first) - 14);
        g.setColor(RGBA(255, 255, 255, 30));
        g.fillRect(kPanelX + 36 + g.stringWidth(kSectionNames[sec]) + 12, rowY(first) - 18, kPanelW - 72 -
                   g.stringWidth(kSectionNames[sec]) - 12, 1);
    }

    for (int i = 0; i < R_COUNT; i++) {
        if (rowPage(i) != page_) {
            continue;
        }
        const double y = rowY(i);
        const bool hot = i == focus_;
        if (hot) {
            g.setColor(RGBA(255, 255, 255, 16));
            g.fillRoundRect(kPanelX + 16, y, kPanelW - 32, kSetRowH, 12, 12);
        }
        g.setFont(15, true);
        g.setColor(hot ? pal::White : RGBA(255, 255, 255, 200));
        g.drawString(kRows[i].label, kPanelX + 36, y + kSetRowH - 5);

        if (kRows[i].kind == RowKind::Slider) {
            const double t = sliderNorm(s, i);
            const double ty = y + kSetRowH / 2.0;
            g.setColor(RGBA(255, 255, 255, 40));
            g.fillRoundRect(kControlX, ty - 3, kTrackW, 6, 3, 3);
            g.setColor(kGold);
            g.fillRoundRect(kControlX, ty - 3, kTrackW * t, 6, 3, 3);
            g.setColor(pal::White);
            g.fillOval(kControlX + kTrackW * t - 9, ty - 9, 18, 18);
            g.setFont(15, true);
            g.setColor(hot ? kGold : pal::White);
            rightAligned(g, sliderText(s, i), kControlX + kControlW, y + kSetRowH - 5);
        } else if (kRows[i].kind == RowKind::Action) {
            g.setColor(hot ? RGBA(255, 196, 60, 235) : RGBA(255, 255, 255, 28));
            g.fillRoundRect(kControlX, y, kControlW, kSetRowH, 18, 18);
            g.setFont(12, true);
            g.setColor(hot ? RGBA(20, 18, 12) : pal::White);
            centered(g, "CLEAR", kControlX + kControlW / 2.0, y + kSetRowH - 6);
        } else {
            const int n = kRows[i].options;
            const int cur = choiceValue(s, i);
            for (int k = 0; k < n; k++) {
                const double x = pillX(k, n);
                const double w = pillW(n);
                const bool sel = k == cur;
                g.setColor(sel ? RGBA(255, 196, 60, 235) : RGBA(255, 255, 255, 28));
                g.fillRoundRect(x, y, w, kSetRowH, 18, 18);
                g.setFont(12, true);
                g.setColor(sel ? RGBA(20, 18, 12) : pal::White);
                std::string name = textfit::fit(choiceName(i, k), w - 12, [&g](const std::string& t) { return static_cast<double>(g.stringWidth(t)); });
                double tx = x + w / 2.0;
                if (i == R_FLASH_COLOR) {
                    // A swatch of the colour in front of its name.
                    const RGBA c = settings::flashColorRgb(k);
                    const double total = 14 + 6 + g.stringWidth(name);
                    const double sx = x + (w - total) / 2.0;
                    g.setColor(c);
                    g.fillOval(sx, y + kSetRowH / 2.0 - 7, 14, 14);
                    g.setColor(sel ? RGBA(20, 18, 12, 180) : RGBA(255, 255, 255, 120));
                    g.drawOval(sx, y + kSetRowH / 2.0 - 7, 14, 14);
                    g.setColor(sel ? RGBA(20, 18, 12) : pal::White);
                    g.drawString(name, sx + 20, y + kSetRowH - 6);
                } else {
                    centered(g, name, tx, y + kSetRowH - 6);
                }
            }
        }
    }

    // A note under the page's last row, clear of the buttons below it (#1157).
    {
        const double y = rowY(lastRowOn(page_)) + kSetRowH + 16;
        g.setFont(12, false);
        g.setColor(RGBA(255, 255, 255, 175));
        g.drawString(page_ == 2 ? "Raise dead zones to prevent drift. A higher curve slows small movements for fine aim."
                                : page_ == 0 ? "Flashbangs hurt your eyes? Lower the strength or pick a darker color. Lightning SOFT dims the "
                                  "flashes, OFF removes them."
                                : page_ == 3 ? "ALT + ENTER toggles fullscreen. Windowed sizes fit within the desktop."
                                : "EFFECTS: guns, footsteps, doors. VOICES: callouts, radio, cries. A moved slider plays a "
                                  "sample.", kPanelX + 36, y);
    }

    button(g, backX(false), kSettingsButtonY, "BACK", true, hoverButton_ == 0);
    button(g, keysBtnX(), kSettingsButtonY, "KEYBINDS  [X]", false, hoverButton_ == 2);
    button(g, resetX(false), kSettingsButtonY, "RESET DEFAULTS", false, hoverButton_ == 1);

    g.setFont(12, false);
    g.setColor(RGBA(255, 255, 255, 150));
    centered(g, padPrompts() ? "RB  PAGE      UP / DOWN  PICK      LEFT / RIGHT  CHANGE      B  BACK"
                         : "TAB  PAGE      UP / DOWN  PICK      LEFT / RIGHT  CHANGE      ESC  BACK", WIDTH / 2.0, HEIGHT - 12);
}

MenuAction SettingsMenu::updateKeys(Settings& s) {
    using settings::ACTION_COUNT;
    const Vector2 m = menuInput::pointerPosition();
    const bool moved = m.x != lastMx_ || m.y != lastMy_;
    lastMx_ = m.x;
    lastMy_ = m.y;

    int at = -1;
    for (int a = 0; a < ACTION_COUNT; a++) {
        if (inside(m.x, m.y, keyColX(a) - 8, keyRowY(a), kKeyColW + 16, kKeyRowH - 2)) {
            at = a;
        }
    }
    hoverButton_ = inside(m.x, m.y, backX(true), kSettingsButtonY, kButtonW, kButtonH) ? 0
                 : inside(m.x, m.y, resetX(true), kSettingsButtonY, kButtonW, kButtonH) ? 1 : -1;

    if (listening_ >= 0) {
        if (padPage_) {
            // B and RB are bindable here, so bypass their menu translations.
            if (pad::reader().pausePressed() || GetKeyPressed() == KEY_ESCAPE) {
                listening_ = -1;
            } else if (int code = pad::reader().captureCode()) {
                s.rebindPad(listening_, code);
                listening_ = -1;
                return MenuAction::SettingsChanged;
            }
            return MenuAction::None;
        }
        // Waiting for the new key: ESC cancels, anything else (key or mouse button) binds.
        int code = settings::kKeyNone;
        for (int k = GetKeyPressed(); k != 0; k = GetKeyPressed()) {
            if (k == KEY_ESCAPE) {
                listening_ = -1;
                return MenuAction::None;
            }
            code = k == KEY_RIGHT_SHIFT ? KEY_LEFT_SHIFT : k;
        }
        for (int b = 0; b < 7 && code == settings::kKeyNone; b++) {
            if (IsMouseButtonPressed(b)) {
                code = settings::kMouseBase + b;
            }
        }
        if (code == settings::kKeyNone && GetMouseWheelMove() != 0.0f) {
            code = GetMouseWheelMove() > 0 ? settings::kWheelUp : settings::kWheelDown;
        }
        if (code != settings::kKeyNone) {
            s.rebind(listening_, code);
            listening_ = -1;
            return MenuAction::SettingsChanged;
        }
        return MenuAction::None;
    }

    if (IsKeyPressed(KEY_TAB) || (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)
        && inside(m.x, m.y, kPanelX, kPanelY, kPanelW, 64))) {
        padPage_ = !padPage_;
        return MenuAction::None;
    }
    if (moved) {
        // The focused row's highlight follows the pointer, and goes when the pointer leaves the rows (#1157); a key
        // press brings it back.
        keyFocusHot_ = at >= 0;
        if (at >= 0) {
            keyFocus_ = at;
        }
    }
    if (IsKeyPressed(KEY_ESCAPE)) {
        keysPage_ = false;
        return MenuAction::None;
    }
    if (IsKeyPressed(KEY_UP)) {
        keyFocus_ = (keyFocus_ + ACTION_COUNT - 1) % ACTION_COUNT;
        keyFocusHot_ = true;
    }
    if (IsKeyPressed(KEY_DOWN)) {
        keyFocus_ = (keyFocus_ + 1) % ACTION_COUNT;
        keyFocusHot_ = true;
    }
    if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_RIGHT)) {
        const int other = keyFocus_ < kKeyRows ? keyFocus_ + kKeyRows : keyFocus_ - kKeyRows;
        keyFocus_ = std::min(other, ACTION_COUNT - 1);
        keyFocusHot_ = true;
    }
    if (IsKeyPressed(KEY_ENTER)) {
        listening_ = keyFocus_;
        keyFocusHot_ = true;
        return MenuAction::None;
    }
    if (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressed(KEY_DELETE)) {
        keyFocusHot_ = true;
        if (padPage_) s.rebindPad(keyFocus_, pad::defaultCode(keyFocus_));
        else s.rebind(keyFocus_, settings::defaultKey(keyFocus_));   // (an unbound default clears the key)
        return MenuAction::SettingsChanged;
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (hoverButton_ == 0) {
            keysPage_ = false;
        } else if (hoverButton_ == 1) {
            if (padPage_) s.resetPad();
            else s.resetKeys();
            return MenuAction::SettingsChanged;
        } else if (at >= 0) {
            keyFocus_ = at;
            listening_ = at;
            keyFocusHot_ = true;
        }
    }
    return MenuAction::None;
}

void SettingsMenu::drawKeys(Canvas& g, const Settings& s) const {
    g.setColor(RGBA(0, 0, 0, 170));
    g.fillRect(0, 0, WIDTH, HEIGHT);
    panel(g, kPanelX, kPanelY, kPanelW, kSettingsButtonY + kButtonH + 22 - kPanelY, 18, 215);

    g.setFont(32, true);
    g.setColor(pal::White);
    centered(g, padPage_ ? "CONTROLLER BINDINGS" : "KEYBINDS", WIDTH / 2.0, kPanelY + 50);

    for (int a = 0; a < settings::ACTION_COUNT; a++) {
        const double x = keyColX(a);
        const double y = keyRowY(a);
        const bool hot = a == keyFocus_ && keyFocusHot_;
        const bool waiting = a == listening_;
        if (hot) {
            g.setColor(RGBA(255, 255, 255, 16));
            g.fillRoundRect(x - 8, y, kKeyColW + 16, kKeyRowH - 2, 10, 10);
        }
        g.setFont(13, true);
        g.setColor(hot ? pal::White : RGBA(255, 255, 255, 200));
        g.drawString(settings::actionName(a), x, y + 19);

        const double bx = x + kKeyColW - kKeyBoxW;
        const bool changed = padPage_ ? s.padKeys[a] != pad::defaultCode(a) : s.keys[a] != settings::defaultKey(a);
        g.setColor(waiting ? RGBA(255, 196, 60, 235) : RGBA(255, 255, 255, 28));
        g.fillRoundRect(bx, y + 3, kKeyBoxW, kKeyRowH - 8, 12, 12);
        g.setFont(12, true);
        g.setColor(waiting ? RGBA(20, 18, 12) : changed ? kGold : pal::White);
        const std::string label = padPage_ ? (waiting ? "PRESS PAD..." : pad::codeName(s.padKeys[a]))
                                           : (waiting ? "PRESS A KEY..." : keyName(s.keys[a]));
        centered(g, label, bx + kKeyBoxW / 2.0, y + 18);
        if (!padPage_ && label.size() == 1 && label[0] >= '0' && label[0] <= '9') {
            // The face's 0 reads like its O (#1157): a slash through a digit key says which it is.
            const double gx = bx + kKeyBoxW / 2.0 - g.stringWidth(label) / 2.0;
            g.setColor(RGBA(6, 8, 10, 220));
            g.setStroke(1.5);
            g.drawLine(gx - 0.5, y + 19, gx + g.stringWidth(label) + 0.5, y + 8);
            g.setStroke(1);
        }
    }

    button(g, backX(true), kSettingsButtonY, "BACK", true, hoverButton_ == 0);
    button(g, resetX(true), kSettingsButtonY, padPage_ ? "RESET PAD" : "RESET KEYS", false, hoverButton_ == 1);

    g.setFont(12, false);
    g.setColor(RGBA(255, 255, 255, 150));
    centered(g, padPage_ ? "TAB / RB  KEYBOARD BINDINGS      A / ENTER  BIND      HOLD LB OR VIEW FOR CHORDS      MENU / ESC  CANCEL      BACKSPACE  RESTORE"
                         : "TAB / RB  CONTROLLER BINDINGS      ENTER / CLICK  BIND THE ROW      ESC  BACK OR CANCEL      BACKSPACE  RESTORE DEFAULT",
              WIDTH / 2.0, HEIGHT - 12);
}

// The pause menu's CONTROLS (#879): every action and what it is bound to on the device in use, in the keybinds layout.
void PauseMenu::drawControls(Canvas& g, const Settings& s) const {
    g.setColor(RGBA(0, 0, 0, 170));
    g.fillRect(0, 0, WIDTH, HEIGHT);
    panel(g, kPanelX, kPanelY, kPanelW, kSettingsButtonY + kButtonH + 22 - kPanelY, 18, 235);
    g.setFont(32, true);
    g.setColor(pal::White);
    centered(g, padPrompts() ? "CONTROLS  -  CONTROLLER" : "CONTROLS", WIDTH / 2.0, kPanelY + 50);
    for (int a = 0; a < settings::ACTION_COUNT; a++) {
        const double x = keyColX(a);
        const double y = keyRowY(a);
        g.setFont(13, true);
        g.setColor(RGBA(255, 255, 255, 200));
        g.drawString(settings::actionName(a), x, y + 19);
        g.setColor(kGold);
        rightAligned(g, promptName(s, a), x + kKeyColW, y + 19);
    }
    g.setFont(14, true);
    g.setColor(pal::White);
    centered(g, padPrompts() ? "RIGHT STICK  LOOK      MENU  PAUSE      B  BACK" : "MOUSE  LOOK      ESC  PAUSE / BACK",
             WIDTH / 2.0, kSettingsButtonY + 26);
}

// ============================================================
// DEBRIEF
// ============================================================

namespace {
constexpr double kDebW = 820, kDebH = 600;
constexpr double kDebX = WIDTH / 2.0 - kDebW / 2.0, kDebY = HEIGHT / 2.0 - kDebH / 2.0;
constexpr double kDebButtonY = kDebY + kDebH - 70;
constexpr double kDebButtonW = 200, kDebButtonGap = 24;
const char* const kDebItems[DebriefMenu::kItems] = {"MAIN MENU", "RETRY", "NEXT MAP"};
const char* const kDebItemsCp[DebriefMenu::kItems + 1] = {"MAIN MENU", "CHECKPOINT", "RESTART", "NEXT MAP"};   // (#77)

// Four buttons are a little narrower, to stay inside the panel.
double debButtonW(int n) {
    return n > DebriefMenu::kItems ? 180 : kDebButtonW;
}

double debButtonX(int i, int n = DebriefMenu::kItems) {
    const double total = n * debButtonW(n) + (n - 1) * kDebButtonGap;
    return WIDTH / 2.0 - total / 2.0 + i * (debButtonW(n) + kDebButtonGap);
}

std::string clock(double s) {
    const int t = static_cast<int>(std::max(0.0, s));
    char buf[16];
    std::snprintf(buf, sizeof buf, "%d:%02d", t / 60, t % 60);
    return buf;
}

std::string withSign(int v, const char* unit) {
    return (v >= 0 ? "+" : "") + std::to_string(v) + unit;
}
} // namespace

MenuAction DebriefMenu::actionAt(int i) const {
    static const MenuAction kActions[kItems] = {MenuAction::MainMenu, MenuAction::Restart, MenuAction::NextMap};
    static const MenuAction kActionsCp[kItems + 1] = {MenuAction::MainMenu, MenuAction::RetryCheckpoint, MenuAction::Restart,
                                                      MenuAction::NextMap};
    if (i < 0 || i >= items()) {
        return MenuAction::None;
    }
    return checkpoint_ ? kActionsCp[i] : kActions[i];
}

int DebriefMenu::itemAt(double mx, double my) const {
    const int n = items();
    for (int i = 0; i < n; i++) {
        if (inside(mx, my, debButtonX(i, n), kDebButtonY, debButtonW(n), kButtonH)) {
            return i;
        }
    }
    return -1;
}

MenuAction DebriefMenu::update(double dt) {
    const int n = items();
    const bool fresh = t_ < kInputGrace;
    t_ += dt;
    if (fresh) {
        return MenuAction::None;
    }
    Vector2 m = menuInput::pointerPosition();
    const int at = itemAt(m.x, m.y);
    const bool moved = pointerSeen_ && (m.x != lastMx_ || m.y != lastMy_);
    pointerMoved_ = pointerMoved_ || moved;
    if (at >= 0 && moved) {
        hover_ = at;
    }
    pointerSeen_ = true;
    lastMx_ = m.x;
    lastMy_ = m.y;
    if (IsKeyPressed(KEY_ESCAPE) && !lost_) {
        return MenuAction::MainMenu;
    }
    if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A)) {
        hover_ = (hover_ + n - 1) % n;
    }
    if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D)) {
        hover_ = (hover_ + 1) % n;
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && at >= 0 && (!lost_ || pointerMoved_)) {
        return actionAt(at);
    }
    if (IsKeyPressed(KEY_ENTER)) {
        return actionAt(hover_);
    }
    return MenuAction::None;
}

void DebriefMenu::draw(Canvas& g, const Game& game) const {
    const Game::Debrief d = game.debrief();
    const prog::MissionStats& m = d.mission;
    g.setColor(RGBA(0, 0, 0, 170));
    g.fillRect(0, 0, WIDTH, HEIGHT);
    // Opaque: the K.I.A. the HUD drew under the card must not ghost through its MONEY / EXPERIENCE (#1158).
    panel(g, kDebX, kDebY, kDebW, kDebH, 18, 255);

    // ---- result ----
    g.setFont(40, true);
    g.setColor(d.won ? RGBA(120, 230, 140) : RGBA(255, 70, 60));
    centered(g, d.won ? "MISSION COMPLETE" : "K.I.A.", WIDTH / 2.0, kDebY + 62);
    g.setFont(14, false);
    g.setColor(RGBA(255, 255, 255, 160));
    std::string where = "MAP: " + d.map;
    if (d.env.time >= 0 && d.env.time < env::TIME_COUNT && d.env.weather >= 0 && d.env.weather < env::WEATHER_COUNT) {
        where += std::string("   -   ") + env::timeName(d.env.time) + "   -   " + env::weatherName(d.env.weather);
    }
    where += std::string("   -   ") + difficulty::name(game.difficultyLevel());
    const auto best = game.profile().bestSeconds.find({d.map, game.difficultyLevel()});
    if (best != game.profile().bestSeconds.end()) {
        where += "   -   BEST " + std::to_string(best->second / 60) + "m " + std::to_string(best->second % 60) + "s";
    }
    centered(g, where, WIDTH / 2.0, kDebY + 90);
    if (!d.won && !d.cause.empty()) {
        g.setFont(14, true);
        g.setColor(RGBA(255, 214, 90));
        centered(g, d.cause, WIDTH / 2.0, kDebY + 112);
    }
    if (d.won && (m.firstClear || m.newBestTime || m.newBestGrade)) {
        // What this win did to the map's record (#101).
        std::string rec = m.firstClear ? "FIRST CLEAR OF THIS MAP" : "";
        if (m.newBestGrade) {
            rec = "NEW BEST GRADE";
        }
        if (m.newBestTime) {
            rec += rec.empty() ? "NEW BEST TIME" : "   -   NEW BEST TIME";
        }
        g.setFont(14, true);
        g.setColor(kGold);
        centered(g, rec, WIDTH / 2.0, kDebY + 112);
    }

    // ---- the grade: the letter large on the left, what it came from on the right ----
    {
        const prog::MissionGrade& gr = d.grade;
        static const RGBA kGradeCol[prog::GRADE_COUNT] = {RGBA(255, 214, 90), RGBA(120, 230, 140), RGBA(140, 220, 255),
                                                          RGBA(255, 255, 255), RGBA(255, 90, 70)};
        g.setFont(12, false);
        g.setColor(RGBA(255, 255, 255, 130));
        centered(g, "GRADE", kDebX + 90, kDebY + 34);
        g.setFont(84, true);
        g.setColor(kGradeCol[std::max(0, std::min(prog::GRADE_COUNT - 1, gr.grade))]);
        centered(g, prog::gradeName(gr.grade), kDebX + 90, kDebY + 112);
        g.setFont(12, false);
        g.setColor(RGBA(255, 255, 255, 150));
        const double fx = kDebX + kDebW - 30;
        rightAligned(g, "SCORE " + std::to_string(gr.score) + "/100", fx, kDebY + 34);
        const std::string parts[4] = {"STEALTH " + std::to_string(gr.stealth) + "/" + std::to_string(bal::GRADE_STEALTH_MAX),
                                      "ACCURACY " + std::to_string(gr.accuracy) + "/" + std::to_string(bal::GRADE_ACCURACY_MAX),
                                      "PRECISION " + std::to_string(gr.precision) + "/" + std::to_string(bal::GRADE_HEADSHOT_MAX + bal::GRADE_UNDETECTED_MAX),
                                      "SPEED " + std::to_string(gr.speed) + "/" + std::to_string(bal::GRADE_SPEED_MAX)};
        for (int i = 0; i < 4; i++) {
            rightAligned(g, parts[i], fx, kDebY + 54 + i * 18);
        }
        int extra = 4;
        if (gr.penalty > 0) {
            g.setColor(RGBA(255, 120, 90));
            rightAligned(g, "SURRENDERED SHOT -" + std::to_string(gr.penalty), fx, kDebY + 54 + extra * 18);
            extra++;
        }
        if (!d.won) {
            g.setColor(RGBA(255, 120, 90));
            rightAligned(g, "NOT COMPLETE: D", fx, kDebY + 54 + extra * 18);
        }
    }

    // ---- the mission in numbers ----
    const int acc = d.shotsFired > 0 ? d.shotsHit * 100 / d.shotsFired : 0;
    const std::string labels[6] = {"TIME", "KILLS", "HEADSHOTS", "UNDETECTED", "ACCURACY", "DETECTED"};
    const std::string values[6] = {clock(d.time), std::to_string(d.kills), std::to_string(m.headshots),
                                   std::to_string(m.undetectedKills), std::to_string(acc) + "%", std::to_string(m.detections)};
    const double colW = (kDebW - 60) / 6.0;
    for (int i = 0; i < 6; i++) {
        const double cx = kDebX + 30 + colW * (i + 0.5);
        g.setFont(12, false);
        g.setColor(RGBA(255, 255, 255, 130));
        centered(g, labels[i], cx, kDebY + 150);
        g.setFont(26, true);
        g.setColor(pal::White);
        centered(g, values[i], cx, kDebY + 182);
    }
    g.setFont(13, true);
    if (m.raid) {
        g.setColor(RGBA(255, 120, 90));
        centered(g, "RAID ALARM: RAISED", WIDTH / 2.0, kDebY + 214);
    } else {
        g.setColor(RGBA(140, 220, 255));
        centered(g, d.won ? "RAID ALARM: NEVER RAISED   -   GHOST " + withSign(bal::XP_GHOST, " XP") : std::string("RAID ALARM: NEVER RAISED"),
                 WIDTH / 2.0, kDebY + 214);
    }
    g.setColor(RGBA(255, 255, 255, 30));
    g.fillRect(kDebX + 30, kDebY + 232, kDebW - 60, 1);

    // ---- money, one line per source ----
    const double lx = kDebX + 40, lw = 300;
    double y = kDebY + 262;
    g.setFont(12, false);
    g.setColor(RGBA(255, 255, 255, 130));
    g.drawString("MONEY", lx, y);
    y += 26;
    g.setFont(15, false);
    for (int s = 0; s < prog::MONEY_SOURCE_COUNT; s++) {
        if (m.money[s] == 0) {
            continue;
        }
        g.setColor(RGBA(255, 255, 255, 200));
        g.drawString(prog::moneySourceName(s), lx, y);
        rightAligned(g, "$" + std::to_string(m.money[s]), lx + lw, y);
        y += 24;
    }
    if (m.moneyTotal() == 0) {
        g.setColor(RGBA(255, 255, 255, 120));
        g.drawString("NOTHING EARNED", lx, y);
        y += 24;
    }
    g.setColor(RGBA(255, 255, 255, 40));
    g.fillRect(lx, y - 14, lw, 1);
    y += 8;
    g.setFont(17, true);
    g.setColor(RGBA(255, 214, 90));
    g.drawString("TOTAL", lx, y);
    rightAligned(g, "$" + std::to_string(m.moneyTotal()), lx + lw, y);
    if (m.kia) {   // killed in action: only a share of the pot was banked (#103)
        y += 24;
        g.setFont(15, false);
        g.setColor(RGBA(255, 120, 100, 230));
        char paidLabel[48];
        std::snprintf(paidLabel, sizeof paidLabel, "PAID (K.I.A., %d%%)", static_cast<int>(std::lround(bal::KIA_PAYOUT_FRAC * 100)));
        g.drawString(paidLabel, lx, y);
        rightAligned(g, "$" + std::to_string(std::max(0, m.paid)), lx + lw, y);
    }

    // ---- experience and rank ----
    const double rx = kDebX + kDebW / 2.0 + 20, rw = kDebW / 2.0 - 60;
    y = kDebY + 262;
    g.setFont(12, false);
    g.setColor(RGBA(255, 255, 255, 130));
    g.drawString("EXPERIENCE", rx, y);
    g.setFont(17, true);
    g.setColor(RGBA(255, 214, 90));
    rightAligned(g, withSign(m.xp, " XP"), rx + rw, y + 2);
    // The bar runs from the experience the mission started with to what it has now, rank by rank.
    const double k = barFraction();
    const double ease = 1 - (1 - k) * (1 - k);
    const int shownXp = m.xpStart + static_cast<int>(std::lround((d.xpAfter - m.xpStart) * ease));
    const int rankNow = prog::rankForXp(shownXp);
    const int rankStart = prog::rankForXp(m.xpStart);
    y += 34;
    g.setFont(18, true);
    g.setColor(pal::White);
    g.drawString(std::to_string(rankNow) + "  " + prog::rankName(rankNow), rx, y);
    y += 14;
    g.setColor(RGBA(255, 255, 255, 40));
    g.fillRoundRect(rx, y, rw, 10, 5, 5);
    g.setColor(RGBA(255, 196, 60));
    g.fillRoundRect(rx, y, rw * prog::rankProgress(shownXp), 10, 5, 5);
    y += 28;
    g.setFont(12, false);
    g.setColor(RGBA(255, 255, 255, 150));
    if (rankNow >= bal::RANK_COUNT) {
        g.drawString("TOP RANK", rx, y);
    } else {
        g.drawString(std::to_string(prog::xpForRank(rankNow + 1) - shownXp) + " XP TO RANK " + std::to_string(rankNow + 1), rx, y);
    }
    if (rankNow > rankStart) {
        y += 30;
        g.setFont(16, true);
        g.setColor(RGBA(120, 230, 140));
        g.drawString("RANK UP!", rx, y);
        // What the ranks gained so far unlocked (newest first), as many lines as fit.
        g.setFont(12, false);
        g.setColor(RGBA(255, 255, 255, 200));
        int shown = 0, more = 0;
        for (int r = rankNow; r > rankStart; r--) {
            for (const prog::Unlock& u : prog::unlocksAt(r)) {
                if (shown < 5) {
                    y += 18;
                    g.drawString("UNLOCKED  " + prog::itemName(u.kind, u.id), rx, y);
                    shown++;
                } else {
                    more++;
                }
            }
        }
        if (more > 0) {
            y += 18;
            g.setColor(RGBA(255, 255, 255, 130));
            g.drawString("AND " + std::to_string(more) + " MORE", rx, y);
        }
    }

    // ---- buttons ----
    const int n = items();
    for (int i = 0; i < n; i++) {
        button(g, debButtonX(i, n), kDebButtonY, checkpoint_ ? kDebItemsCp[i] : kDebItems[i], i == hover_, i == hover_, debButtonW(n));
    }
}

const std::string& MainMenu::selectedMapName() const {
    static const std::string kNone;
    return selected_ >= 0 && selected_ < static_cast<int>(cards_.size()) ? cards_[static_cast<size_t>(selected_)].name : kNone;
}

void drawLoadingOverlay(Canvas& g, const std::string& mapName) {
    g.setColor(RGBA(0, 0, 0, 170));
    g.fillRect(0, 0, WIDTH, HEIGHT);
    panel(g, WIDTH / 2.0 - 180, HEIGHT / 2.0 - 40, 360, 80, 16, 220);
    g.setFont(22, true);
    g.setColor(pal::White);
    centered(g, "LOADING  " + mapName, WIDTH / 2.0, HEIGHT / 2.0 + 8);
}
