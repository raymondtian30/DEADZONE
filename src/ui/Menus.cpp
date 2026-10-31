#include "ui/Menus.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/Attachments.h"
#include "core/Config.h"
#include "core/Pack.h"
#include "core/Random.h"
#include "game/Game.h"
#include "gfx/Canvas.h"
#include "raylib.h"
#include "world/MapGenerator.h"
#include "core/ListScroll.h"

using namespace cfg;
using namespace loadout;

namespace {

constexpr int kCardW = 204;
constexpr int kCardH = 290;
constexpr int kCardGap = 14;
constexpr int kCardY = 164;
constexpr int kButtonY = 722;
constexpr int kButtonW = 220;
constexpr int kButtonH = 44;
constexpr int kTabY = 92;
constexpr double kTabX0 = WIDTH / 2.0 - 362;   // four tabs, centred

// All maps sit in one horizontal strip that scrolls (wheel, arrow keys, scrollbar).
constexpr double kStripX = 60, kStripW = WIDTH - 120;
constexpr double kBarY = 134, kBarH = 12;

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
    }
    return RGBA(0, 0, 0);
}

const RGBA kGold(255, 196, 60);

void button(Canvas& g, double x, double y, const std::string& label, bool primary, bool hot, double w = kButtonW) {
    RGBA fill = primary ? RGBA(255, 196, 60, hot ? 255 : 225) : RGBA(255, 255, 255, hot ? 60 : 30);
    g.setColor(fill);
    g.fillRoundRect(x, y, w, kButtonH, 22, 22);
    if (!primary) {
        g.setColor(RGBA(255, 255, 255, 90));
        g.drawRoundRect(x, y, w, kButtonH, 22, 22);
    }
    g.setFont(18, true);
    g.setColor(primary ? RGBA(20, 18, 12) : pal::White);
    centered(g, label, x + w / 2.0, y + 29);
}

std::string money(int v) {
    std::string s = std::to_string(v);
    for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3) {
        s.insert(static_cast<size_t>(i), ",");
    }
    return "$" + s;
}

// Side-view silhouette of a gun for the menu, facing right. (x, y) is the
// centre; k scales the authored geometry (about 380 units long).
void gunIcon(Canvas& g, GunStyle st, double cx, double cy, double k, RGBA tint) {
    auto R = [&](double x0, double y0, double x1, double y1, RGBA c) {
        g.setColor(c);
        g.fillRect(cx + x0 * k, cy + y0 * k, (x1 - x0) * k, (y1 - y0) * k);
    };
    auto P = [&](const double (&xs)[4], const double (&ys)[4], RGBA c) {
        double X[4], Y[4];
        for (int i = 0; i < 4; i++) {
            X[i] = cx + xs[i] * k;
            Y[i] = cy + ys[i] * k;
        }
        g.setColor(c);
        g.fillPolygon(X, Y, 4);
    };
    const RGBA body(46, 48, 54);
    const RGBA dark(24, 25, 29);
    const RGBA light(96, 100, 110);
    const RGBA wood(122, 78, 44);
    const RGBA col = RGBA((body.r + tint.r) / 2, (body.g + tint.g) / 2, (body.b + tint.b) / 2);

    switch (st) {
        case GunStyle::Pistol:
        case GunStyle::MachinePistol: {
            const bool mp = st == GunStyle::MachinePistol;
            R(-30, -34, 130, -4, col);                    // slide
            R(-30, -34, 130, -30, light);
            R(130, -26, 176, -12, dark);                   // barrel
            double gx[4] = {-30, 6, -4, -44};
            double gy[4] = {-4, -4, 74, 74};
            P(gx, gy, dark);                               // grip
            if (mp) {
                R(-44, 70, -2, 118, RGBA(30, 31, 36));     // extended mag
            }
            R(20, -6, 70, 4, dark);                        // trigger guard
            break;
        }
        case GunStyle::Revolver: {
            R(-30, -30, 24, 6, RGBA(60, 62, 70));          // frame
            R(16, -40, 80, 14, RGBA(86, 88, 98));          // cylinder
            for (int i = 0; i < 4; i++) {
                R(24 + i * 14, -38, 27 + i * 14, 12, RGBA(40, 42, 48));
            }
            R(80, -26, 230, -10, RGBA(70, 72, 80));        // barrel
            R(60, -10, 200, 4, RGBA(54, 56, 64));          // underlug
            double gx[4] = {-30, 6, -8, -52};
            double gy[4] = {6, 6, 80, 80};
            P(gx, gy, wood);
            R(-34, -44, -12, -30, RGBA(48, 50, 56));       // hammer
            break;
        }
        default: {
            const bool ak = st == GunStyle::Ak;
            const bool smg = st == GunStyle::Smg;
            const bool sg = st == GunStyle::Shotgun;
            const bool sn = st == GunStyle::Sniper;
            const bool lmg = st == GunStyle::Lmg;
            const double butt = smg ? -150 : -190;
            const double muzzle = smg ? 190 : sn ? 280 : 250;
            // stock
            if (smg) {
                R(butt, -22, butt + 6, 22, dark);
                R(butt, -20, -70, -14, light);
                R(butt, 14, -70, 20, light);
            } else {
                double sx[4] = {butt, -76, -76, butt + 6};
                double sy[4] = {-30, -26, 22, 40};
                P(sx, sy, ak || sg ? wood : dark);
            }
            // receiver
            R(-76, -32, 70, 14, col);
            R(-76, -32, 70, -26, light);
            // handguard / forend
            R(70, -22, smg ? 150 : 190, 12, ak || sg ? wood : RGBA(34, 36, 40));
            if (sg) {
                R(60, 14, 196, 24, RGBA(34, 36, 40));       // tube magazine
            }
            // barrel + muzzle
            R(smg ? 150 : 190, -8, muzzle, 4, dark);
            if (lmg) {
                R(190, -14, muzzle - 24, 10, RGBA(28, 30, 28));
            }
            // magazine
            if (!sg) {
                double mx[4] = {-6, 28, ak ? 66.0 : 38.0, ak ? 34.0 : 6.0};
                double my[4] = {14, 14, 100, 100};
                if (lmg) {
                    R(-14, 14, 56, 84, RGBA(44, 50, 40));
                } else if (smg) {
                    R(-2, 14, 28, 110, dark);
                } else if (sn) {
                    R(-2, 14, 30, 44, dark);
                } else {
                    P(mx, my, ak ? RGBA(70, 52, 38) : dark);
                }
            }
            // grip
            double gx[4] = {-60, -32, -22, -50};
            double gy[4] = {14, 14, 80, 80};
            P(gx, gy, ak ? wood : dark);
            // sights / optics
            if (sn) {
                R(-20, -62, 150, -40, RGBA(22, 24, 28));    // scope
                R(150, -68, 176, -38, RGBA(18, 19, 22));
                R(-6, -40, 4, -32, dark);
                R(100, -40, 110, -32, dark);
                R(40, -42, 56, -30, dark);                  // bolt handle
                R(190, 12, 230, 20, RGBA(22, 23, 26));      // bipod
            } else if (!ak && !sg && !lmg && !smg) {
                R(-20, -60, 36, -34, RGBA(22, 24, 28));     // red dot
                R(34, -56, 38, -40, RGBA(90, 160, 210));
            } else {
                R(-30, -42, -22, -32, dark);                // rear sight
                R(muzzle - 70, -44, muzzle - 64, -26, dark);   // front sight
            }
            if (lmg) {
                R(-10, -48, 70, -32, RGBA(34, 38, 32));     // feed cover
                R(190, 12, 232, 20, RGBA(22, 23, 26));      // bipod
            }
            break;
        }
    }
}

void statBar(Canvas& g, double x, double y, double w, const std::string& label, double v, RGBA col) {
    g.setFont(12, false);
    g.setColor(RGBA(255, 255, 255, 170));
    g.drawString(label, x, y + 11);
    const double bx = x + 96;
    const double bw = w - 96;
    g.setColor(RGBA(255, 255, 255, 34));
    g.fillRoundRect(bx, y + 2, bw, 10, 5, 5);
    g.setColor(col);
    g.fillRoundRect(bx, y + 2, std::max(8.0, bw * std::max(0.0, std::min(1.0, v))), 10, 5, 5);
}

const char* const kUtilShort[UTIL_COUNT] = {"FRAG", "FLASH", "DECOY"};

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
        {"Container yard, two", "warehouses and a dock", "office on a quay."},
        {"Walled grounds, a hedge", "maze, and a manor with", "a basement."},
        {"Tank farm, pipe racks,", "drums that go up, and", "a control bunker."},
        {"A long crossing: check-", "point, village, then a", "fortified compound."},
    };
    for (int i = 0; i < MapGenerator::kLayoutCount; i++) {
        Rng rng(1000 + i * 77);
        MapLayout layout = MapGenerator::generate(rng, i);
        cards_.push_back({layout.name, {blurbs[i][0], blurbs[i][1], blurbs[i][2]}, std::move(layout)});
    }
}

int MainMenu::cardAt(double mx, double my) const {
    if (my < kCardY || my >= kCardY + kCardH) {
        return -1;
    }
    return listscroll::itemAt(mx - kStripX, mapScroll_, static_cast<int>(cards_.size()), kCardW, kCardGap, kStripW);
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

void MainMenu::randomizeLoadout() {
    Rng rng(static_cast<uint64_t>(GetTime() * 1000.0) + 7);
    std::vector<int> prim, sec;
    for (int i = 0; i < WEAPON_COUNT; i++) {
        (def(i).primary ? prim : sec).push_back(i);
    }
    kit_.primary = prim[static_cast<size_t>(rng.nextInt(static_cast<int>(prim.size())))];
    kit_.secondary = sec[static_cast<size_t>(rng.nextInt(static_cast<int>(sec.size())))];
    kit_.util[0] = rng.nextInt(UTIL_COUNT);
    do {
        kit_.util[1] = rng.nextInt(UTIL_COUNT);
    } while (kit_.util[1] == kit_.util[0]);
    kit_.backpack = rng.nextInt(pack::COUNT);
    kit_.medkits = rng.nextInt(bal::MAX_MEDKITS + 1);
    kit_.mags[0] = 1 + rng.nextInt(6);
    kit_.mags[1] = 1 + rng.nextInt(4);
    kit_.boxes[0] = rng.nextInt(2);
    kit_.boxes[1] = 0;
    pack::sanitize(kit_);
}

// ---- layout of the loadout tab ----
namespace {
constexpr double kColL = 50, kColLW = 330;
constexpr double kColC = 400, kColCW = 400;
constexpr double kColR = 820, kColRW = 330;
constexpr double kRowH = 40, kRowStep = 44;
constexpr double kPrimY = 178;
constexpr double kSecY = 480;
constexpr double kUtilY = 178, kUtilH = 112, kUtilStep = 118;
// Supplies under the stat bars: backpack, medkits, spare magazines, ammo boxes, then a summary line.
constexpr double kPackY = 512, kMedkitY = 536, kMagY = 560, kBoxY = 584, kSupplyInfoY = 612, kMedkitH = 22;
constexpr double kPackChipW = 72, kPackChipStep = 78;
double stepGroupX(int slot) { return kColC + 130 + slot * 130; }
// Hit boxes of a -/+ stepper: part 0 minus, 1 plus.
double stepBtnX(int slot, int part) { return stepGroupX(slot) + 32 + part * 50; }
// Suppressor toggle chip for the chosen gun of a slot, on the same line as its PRIMARY / SECONDARY heading.
constexpr double kSuppW = 130, kSuppH = 20;
double suppChipX() { return kColL + kColLW - kSuppW; }
double suppChipY(int slot) { return slot == 0 ? 152 : kSecY - 28; }
constexpr double kMeleeY = 556, kMeleeH = 34, kMeleeStep = 38, kMeleeW = 161;   // two by two under the utilities

double primaryRowY(int idx) { return kPrimY + idx * kRowStep; }
double secondaryRowY(int idx) { return kSecY + idx * kRowStep; }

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
constexpr double kPillY = 474, kPillH = 30, kPillW = 78, kPillGap = 8;
constexpr double kTimeX = 112, kWeatherX = 572;
}

MenuAction MainMenu::updateMapTab(double mx, double my) {
    const int n = static_cast<int>(cards_.size());
    hover_ = cardAt(mx, my);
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
    hoverSuppressorChip_ = -1;
    for (int slot = 0; slot < 2; slot++) {
        if (inside(mx, my, suppChipX(), suppChipY(slot), kSuppW, kSuppH)) {
            hoverSuppressorChip_ = slot;
        }
    }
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
    for (size_t i = 0; i < prim.size(); i++) {
        if (inside(mx, my, kColL, primaryRowY(static_cast<int>(i)), kColLW, kRowH)) {
            hoverWeapon_ = prim[i];
        }
    }
    for (size_t i = 0; i < sec.size(); i++) {
        if (inside(mx, my, kColL, secondaryRowY(static_cast<int>(i)), kColLW, kRowH)) {
            hoverWeapon_ = sec[i];
        }
    }
    for (int i = 0; i < UTIL_COUNT; i++) {
        if (inside(mx, my, kColR, kUtilY + i * kUtilStep, kColRW, kUtilH)) {
            hoverUtil_ = i;
        }
    }

    auto stepIn = [](const std::vector<int>& ids, int cur, int dir) {
        auto it = std::find(ids.begin(), ids.end(), cur);
        int idx = it == ids.end() ? 0 : static_cast<int>(it - ids.begin());
        return ids[static_cast<size_t>((idx + dir + static_cast<int>(ids.size())) % static_cast<int>(ids.size()))];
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
        randomizeLoadout();
    }

    bool suppChanged = false;
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (hoverSuppressorChip_ >= 0) {
            // The same switch as the gunsmith page: profile.suppressed[gun].
            const int gun = hoverSuppressorChip_ == 0 ? kit_.primary : kit_.secondary;
            if (def(gun).suppressedDb > 0) {
                profile.suppressed[gun] = !profile.suppressed[gun];
                suppChanged = true;
            }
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
            // Toggle a utility into the two slots (the oldest pick drops out).
            int t = hoverUtil_;
            if (kit_.util[0] == t || kit_.util[1] == t) {
                // Keep two: swap the clicked one for the unused type.
                int other = kit_.util[0] == t ? kit_.util[1] : kit_.util[0];
                for (int c = 0; c < UTIL_COUNT; c++) {
                    if (c != t && c != other) {
                        kit_.util[0] = other;
                        kit_.util[1] = c;
                        break;
                    }
                }
            } else {
                kit_.util[1] = kit_.util[0];
                kit_.util[0] = t;
            }
        } else if (hoverRandom_) {
            randomizeLoadout();
        }
    }
    pack::sanitize(kit_);   // a new gun can change what a magazine takes, a smaller pack holds less
    return suppChanged ? MenuAction::ProfileChanged : MenuAction::None;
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

constexpr double kSmithListX = 50, kSmithListY = 188, kSmithListW = 250, kSmithRowH = 54;
constexpr double kSmithStageX = 316, kSmithStageW = 420;
constexpr double kSmithRightX = 750, kSmithRightW = 400, kSmithOptH = 30;
constexpr double kSmithColW = 182, kSmithColStep = 194;

struct SmithRow {
    int id;      // attachment, or -(slot + 1) for a slot heading
    double y;
    int col;     // two columns of slots
};

// The right-hand list for a gun: a heading per slot that has anything that fits, then the parts.
// Optics and magazines go down the left column, the rest down the right.
std::vector<SmithRow> smithRows(int weapon) {
    std::vector<SmithRow> rows;
    double y[2] = {176, 176};
    for (int slot = 0; slot < attach::SLOT_COUNT; slot++) {
        const int col = slot == attach::OPTIC || slot == attach::MAG ? 0 : 1;
        bool any = false;
        for (int id = 1; id < attach::COUNT; id++) {
            if (attach::def(id).slot == slot && attach::fits(weapon, id)) {
                if (!any) {
                    rows.push_back({-(slot + 1), y[col], col});
                    y[col] += 22;
                    any = true;
                }
                rows.push_back({id, y[col], col});
                y[col] += kSmithOptH + 4;
            }
        }
        if (any) {
            y[col] += 12;
        }
    }
    return rows;
}

const char* const kSlotNames[attach::SLOT_COUNT] = {"OPTIC", "MUZZLE", "GRIP", "MAGAZINE", "LASER", "RAILS", "FLASHLIGHT"};
constexpr double kSideY = 438, kSideH = 24, kSideW = 62;   // the laser-side buttons under the preview
const char* const kSideNames[4] = {"RIGHT", "LEFT", "TOP", "BOTTOM"};
const char* const kRailNames[4] = {"TOP RAIL", "HANDGUARD TOP", "HANDGUARD SIDE", "UNDER RAIL"};
constexpr double kRailRowH = 26, kRailMenuW = 250;

// What can go on each rail. id 0 = take it off; side = where a laser sits (-1: not a laser).
struct RailEntry {
    std::string label;
    int id;
    int side;
};

std::vector<RailEntry> railEntries(int weapon, int spot) {
    std::vector<RailEntry> out;
    auto parts = [&](attach::Slot slot, int side, const char* tag) {
        for (int id = 1; id < attach::COUNT; id++) {
            if (attach::def(id).slot == slot && attach::fits(weapon, id)) {
                out.push_back({std::string(attach::def(id).name) + tag, id, side});
            }
        }
    };
    if (spot == 0) {
        out.push_back({"NO OPTIC", 0, -1});
        parts(attach::OPTIC, -1, "");
    } else if (spot == 1) {
        out.push_back({"NO LASER", 0, -1});
        parts(attach::LASER, 2, "");
    } else if (spot == 2) {
        out.push_back({"NO LASER", 0, -1});
        parts(attach::LASER, 0, "  (RIGHT)");
        parts(attach::LASER, 1, "  (LEFT)");
    } else {
        out.push_back({"NO GRIP", 0, -1});
        parts(attach::GRIP, -1, "");
        out.push_back({"NO LASER", -2, -1});
        parts(attach::LASER, 3, "  (UNDER)");
    }
    return out;
}

} // namespace

MenuAction MainMenu::updateGunsmithTab(double mx, double my, Profile& profile) {
    hoverSmithWeapon_ = -1;
    hoverAtt_ = -1;
    for (int i = 0; i < WEAPON_COUNT; i++) {
        if (inside(mx, my, kSmithListX, kSmithListY + i * kSmithRowH, kSmithListW, kSmithRowH - 6)) {
            hoverSmithWeapon_ = i;
        }
    }
    for (const SmithRow& r : smithRows(smithWeapon_)) {
        if (r.id > 0 && inside(mx, my, kSmithRightX + 12 + r.col * kSmithColStep, r.y, kSmithColW, kSmithOptH)) {
            hoverAtt_ = r.id;
        }
    }
    // ---- rails: drag the optic or the laser along them, and pick the laser's side ----
    attach::Fit& fitNow = profile.fit[smithWeapon_];
    // ---- the rail menu ----
    hoverRailEntry_ = -1;
    hoverSpot_ = -1;
    if (fitNow.hasRails() && hasSpots_) {
        for (int i = 0; i < 4; i++) {
            if (std::hypot(mx - spotX_[i], my - spotY_[i]) < 14) {
                hoverSpot_ = i;
            }
        }
    } else {
        railMenu_ = -1;
    }
    if (railMenu_ >= 0) {
        const std::vector<RailEntry> entries = railEntries(smithWeapon_, railMenu_);
        for (size_t i = 0; i < entries.size(); i++) {
            if (inside(mx, my, railMenuX_, railMenuY_ + 24 + i * kRailRowH, kRailMenuW, kRailRowH)) {
                hoverRailEntry_ = static_cast<int>(i);
            }
        }
        if (IsKeyPressed(KEY_ESCAPE)) {
            railMenu_ = -1;
            return MenuAction::None;
        }
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (hoverRailEntry_ >= 0) {
                const RailEntry& e = entries[static_cast<size_t>(hoverRailEntry_)];
                bool ok = true;
                if (e.id == 0) {
                    // Off: the optic, the laser, or the grip, according to the rail.
                    fitNow.clearPart(railMenu_ == 0 ? attach::OPTIC : railMenu_ == 3 ? attach::GRIP : attach::LASER);
                } else if (e.id == -2) {
                    fitNow.clearPart(attach::LASER);
                } else {
                    const attach::Def& d = attach::def(e.id);
                    if (!profile.ownsAttachment(e.id)) {
                        if (profile.money < d.price) {
                            ok = false;
                        } else {
                            profile.money -= d.price;
                            profile.attOwned |= 1u << e.id;
                        }
                    }
                    if (ok) {
                        fitNow[d.slot] = e.id;
                        if (e.side >= 0) {
                            fitNow.laserSide = e.side;
                        }
                    }
                }
                fitNow.clampMounts();
                if (!ok) {
                    notice_ = "NOT ENOUGH MONEY";
                    noticeT_ = 1.6;
                    return MenuAction::None;
                }
                railMenu_ = -1;
                return MenuAction::ProfileChanged;
            }
            railMenu_ = -1;   // a click anywhere else shuts it
            return MenuAction::None;
        }
        return MenuAction::None;
    }
    // A drag handle sitting on or near a rail's "+" wins the click, otherwise the rail menu would always open instead.
    bool handleCloser = false;
    if (hoverSpot_ >= 0 && dragMount_ == 0) {
        const double ds = std::hypot(mx - spotX_[hoverSpot_], my - spotY_[hoverSpot_]);
        auto closer = [&](bool has, double hx, double hy) { return has && std::hypot(mx - hx, my - hy) < std::min(18.0, ds + 0.01); };
        handleCloser = closer(hasOpticHandle_, opticHx_, opticHy_) || closer(hasLaserHandle_, laserHx_, laserHy_)
                || closer(hasGripHandle_, gripHx_, gripHy_);
        if (handleCloser) {
            hoverSpot_ = -1;
        }
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && hoverSpot_ >= 0) {
        railMenu_ = hoverSpot_;
        railMenuX_ = std::min(spotX_[hoverSpot_] + 16, static_cast<double>(WIDTH) - kRailMenuW - 10);
        railMenuY_ = std::max(120.0, std::min(spotY_[hoverSpot_] - 20, 760.0 - 24 - 9 * kRailRowH));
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
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && hoverViewReset_) {
        smithYaw_ = smithPitch_ = 0;
        smithZoom_ = 1;
        smithPanX_ = smithPanY_ = 0;
    }
    // The suppressor (chosen here only; it is on from deployment): a free toggle for guns that take one.
    hoverSuppressor_ = inside(mx, my, kSmithStageX + kSmithStageW - 150, 254, 130, 24);
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && hoverSuppressor_ && loadout::def(smithWeapon_).suppressedDb > 0) {
        profile.suppressed[smithWeapon_] = !profile.suppressed[smithWeapon_];
        return MenuAction::ProfileChanged;
    }
    hoverStrip_ = inside(mx, my, kSmithStageX + kSmithStageW - 150, 190, 130, 28);
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && hoverStrip_) {
        fitNow = attach::Fit{};   // every part off, mounts back to where the gun puts them
        dragMount_ = 0;
        return MenuAction::ProfileChanged;
    }
    hoverSide_ = -1;
    if (fitNow.hasRails() && hasLaserHandle_) {
        for (int i = 0; i < 4; i++) {
            if (inside(mx, my, kSmithStageX + 24 + 110 + i * (kSideW + 6), kSideY, kSideW, kSideH)) {
                hoverSide_ = i;
            }
        }
    }
    if (dragMount_ != 0) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            const int slide = dragStartSlide_ + static_cast<int>(std::lround((mx - dragStartX_) / pxPerCm_));
            const attach::Fit before = fitNow;
            (dragMount_ == 1 ? fitNow.opticSlide : dragMount_ == 2 ? fitNow.laserSlide : fitNow.gripSlide) = slide;
            fitNow.clampMounts();
            return before.opticSlide != fitNow.opticSlide || before.laserSlide != fitNow.laserSlide
                    || before.gripSlide != fitNow.gripSlide ? MenuAction::ProfileChanged : MenuAction::None;
        }
        dragMount_ = 0;
        return MenuAction::ProfileChanged;
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && fitNow.hasRails()) {
        if (hoverSide_ >= 0) {
            fitNow.laserSide = hoverSide_;
            return MenuAction::ProfileChanged;
        }
        // Whichever handle is nearest the mouse (within reach) is the one picked up.
        int pick = 0;
        double best = 18;
        auto consider = [&](bool has, double hx, double hy, int which) {
            const double d = std::hypot(mx - hx, my - hy);
            if (has && d < best) {
                best = d;
                pick = which;
            }
        };
        consider(hasOpticHandle_, opticHx_, opticHy_, 1);
        consider(hasLaserHandle_, laserHx_, laserHy_, 2);
        consider(hasGripHandle_, gripHx_, gripHy_, 3);
        if (pick != 0) {
            dragMount_ = pick;
            dragStartX_ = mx;
            dragStartSlide_ = pick == 1 ? fitNow.opticSlide : pick == 2 ? fitNow.laserSlide : fitNow.gripSlide;
            return MenuAction::None;
        }
    }
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) {
        smithWeapon_ = (smithWeapon_ + WEAPON_COUNT - 1) % WEAPON_COUNT;
    }
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) {
        smithWeapon_ = (smithWeapon_ + 1) % WEAPON_COUNT;
    }
    if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        return MenuAction::None;
    }
    if (hoverSmithWeapon_ >= 0) {
        railMenu_ = -1;
        smithWeapon_ = hoverSmithWeapon_;
    } else if (hoverAtt_ > 0) {
        if (!profile.buyOrFit(smithWeapon_, hoverAtt_)) {
            notice_ = "NOT ENOUGH MONEY";
            noticeT_ = 1.6;
            return MenuAction::None;
        }
        if (profile.railPartsOff > 0) {
            notice_ = "RAILS OFF: THE PARTS ON THEM CAME OFF TOO";
            noticeT_ = 2.2;
        }
        return MenuAction::ProfileChanged;
    }
    return MenuAction::None;
}

void MainMenu::drawGunsmithTab(Canvas& g, double time, const Profile& profile, const Game& game) const {
    const attach::Fit& fit = profile.fit[smithWeapon_];
    const WeaponDef& base = def(smithWeapon_);
    const WeaponDef eff = attach::effective(smithWeapon_, fit);

    // The guns.
    panel(g, kSmithListX - 8, 160, kSmithListW + 16, 530, 16, 170);
    g.setFont(13, true);
    g.setColor(kGold);
    g.drawString("GUNS", kSmithListX + 8, 180);
    for (int i = 0; i < WEAPON_COUNT; i++) {
        const double y = kSmithListY + i * kSmithRowH;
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
            worn += profile.fit[i][s] != attach::NONE;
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
    g.drawString(base.blurb, kSmithStageX + 24, 226);
    g.setColor(RGBA(0, 0, 0, 90));
    g.fillOval(kSmithStageX + 70, 410, 280, 26);
    {
        // Take everything off the gun in one go.
        bool any = false;
        for (int s = 0; s < attach::SLOT_COUNT; s++) {
            any = any || fit[s] != attach::NONE;
        }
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
        const bool canSuppress = base.suppressedDb > 0;
        const bool suppOn = canSuppress && profile.suppressed[smithWeapon_];
        g.setColor(suppOn ? RGBA(120, 200, 255, hoverSuppressor_ ? 110 : 70) : RGBA(255, 255, 255, canSuppress ? (hoverSuppressor_ ? 70 : 34) : 14));
        g.fillRoundRect(kSmithStageX + kSmithStageW - 150, 254, 130, 24, 10, 10);
        g.setFont(11, true);
        g.setColor(canSuppress ? pal::White : RGBA(255, 255, 255, 90));
        centered(g, !canSuppress ? "NO SUPPRESSOR" : suppOn ? "SUPPRESSOR: ON" : "SUPPRESSOR: OFF", kSmithStageX + kSmithStageW - 85, 270);
        g.setFont(11, false);
        g.setColor(RGBA(255, 255, 255, 110));
        centered(g, "RIGHT-DRAG TURN    MIDDLE-DRAG MOVE    WHEEL ZOOM", kSmithStageX + kSmithStageW / 2.0, 676);
    }
    const bool rails = fit.hasRails();
    const bool turned = std::fabs(smithYaw_) > 1e-3 || std::fabs(smithPitch_) > 1e-3;
    g.setClip(kSmithStageX + 4, 256, kSmithStageW - 8, 430);   // a zoomed or moved gun stays inside its stage
    const Game::PreviewHandles hd = game.drawGunPreview(g, kSmithStageX + kSmithStageW / 2.0 + smithPanX_, 345 + smithPanY_,
                                                         370, smithWeapon_, fit, time, rails, smithYaw_, smithPitch_,
                                                         smithZoom_);
    g.clearClip();
    // The slide handles only line up with a side-on view, so turning the gun hides them until it is reset.
    hasOpticHandle_ = rails && !turned && hd.hasOptic;
    hasLaserHandle_ = rails && !turned && hd.hasLaser;
    hasGripHandle_ = rails && !turned && hd.hasGrip;
    gripHx_ = hd.grip.x;
    gripHy_ = hd.grip.y;
    opticHx_ = hd.optic.x;
    opticHy_ = hd.optic.y;
    laserHx_ = hd.laser.x;
    laserHy_ = hd.laser.y;
    pxPerCm_ = hd.pxPerCm;
    hasSpots_ = rails && hd.hasSpots;
    for (int i = 0; i < 4; i++) {
        spotX_[i] = hd.spot[i].x;
        spotY_[i] = hd.spot[i].y;
    }
    if (hasSpots_) {
        // The rails you can click.
        for (int i = 0; i < 4; i++) {
            const bool hot = hoverSpot_ == i || railMenu_ == i;
            g.setColor(RGBA(255, 196, 60, hot ? 200 : 110));
            g.fillRoundRect(spotX_[i] - 11, spotY_[i] - 11, 22, 22, 6, 6);
            g.setColor(RGBA(20, 18, 12));
            g.setStroke(2);
            g.drawLine(spotX_[i] - 5, spotY_[i], spotX_[i] + 5, spotY_[i]);
            g.drawLine(spotX_[i], spotY_[i] - 5, spotX_[i], spotY_[i] + 5);
            g.setStroke(1);
        }
        if (hoverSpot_ >= 0 && railMenu_ < 0) {
            g.setFont(11, true);
            g.setColor(RGBA(255, 255, 255, 220));
            g.drawString(kRailNames[hoverSpot_], spotX_[hoverSpot_] + 16, spotY_[hoverSpot_] + 4);
        }
    }
    if (rails) {
        auto handle = [&](double x, double y, RGBA c, bool active) {
            g.setColor(c.withAlpha(active ? 120 : 70));
            g.fillOval(x - 15, y - 15, 30, 30);
            g.setColor(c);
            g.setStroke(2);
            g.drawOval(x - 9, y - 9, 18, 18);
            g.fillOval(x - 3, y - 3, 6, 6);
            g.setStroke(1);
        };
        if (hasOpticHandle_) {
            handle(opticHx_, opticHy_, RGBA(120, 200, 255), dragMount_ == 1);
        }
        if (hasGripHandle_) {
            handle(gripHx_, gripHy_, RGBA(150, 240, 130), dragMount_ == 3);
        }
        if (hasLaserHandle_) {
            handle(laserHx_, laserHy_, RGBA(255, 120, 100), dragMount_ == 2);
            g.setFont(11, true);
            g.setColor(RGBA(255, 255, 255, 150));
            g.drawString("LASER SIDE", kSmithStageX + 24, kSideY + 17);
            for (int i = 0; i < 4; i++) {
                const double x = kSmithStageX + 24 + 110 + i * (kSideW + 6);
                const bool sel = fit.laserSide == i;
                g.setColor(sel ? kGold : RGBA(255, 255, 255, hoverSide_ == i ? 70 : 34));
                g.fillRoundRect(x, kSideY, kSideW, kSideH, 8, 8);
                g.setColor(sel ? RGBA(20, 18, 12) : pal::White);
                g.setFont(11, true);
                centered(g, kSideNames[i], x + kSideW / 2.0, kSideY + 17);
            }
        }
        if (hasOpticHandle_ || hasLaserHandle_ || hasGripHandle_) {
            g.setFont(11, false);
            g.setColor(RGBA(255, 255, 255, 140));
            g.drawString("DRAG THE DOTS ALONG THE RAILS", kSmithStageX + 24, 428);
        }
    }

    // What the fitted parts change.
    g.setFont(13, true);
    g.setColor(kGold);
    g.drawString("EFFECT OF THE PARTS", kSmithStageX + 24, 474);
    struct Line {
        std::string label, value;
        int good;   // +1 better, -1 worse, 0 unchanged
    };
    std::vector<Line> lines;
    auto pct = [](double ratio) {
        const int v = static_cast<int>(std::lround((ratio - 1.0) * 100));
        return (v > 0 ? "+" : "") + std::to_string(v) + "%";
    };
    auto add = [&](const char* label, double now, double was, bool lowerIsBetter) {
        if (std::fabs(now / was - 1.0) < 0.005) {
            return;
        }
        const bool up = now > was;
        lines.push_back({label, pct(now / was), up != lowerIsBetter ? 1 : -1});
    };
    add("RECOIL", eff.recoil, base.recoil, true);
    add("ACCURACY", eff.spread, base.spread, true);
    add("HIP ACCURACY", eff.hipSpread, 1.0, true);
    add("ZOOM", base.adsFov / eff.adsFov, 1.0, false);
    add("SIGHTS UP", eff.adsSpeed, 1.0, false);
    add("RELOAD TIME", eff.reloadTime, base.reloadTime, true);
    add("WALKING SPEED", eff.moveSpeed, base.moveSpeed, false);
    if (eff.magSize != base.magSize) {
        lines.push_back({"MAGAZINE", std::to_string(base.magSize) + " -> " + std::to_string(eff.magSize), 1});
    }
    if (eff.noiseDb != base.noiseDb) {
        lines.push_back({"REPORT", "+" + std::to_string(static_cast<int>(eff.noiseDb - base.noiseDb)) + " dB", -1});
    }
    if (eff.firingVis < 1.0) {
        lines.push_back({"MUZZLE FLASH", "HIDDEN", 1});
    }
    if (lines.empty()) {
        g.setFont(13, false);
        g.setColor(RGBA(255, 255, 255, 120));
        g.drawString("Nothing fitted. Pick a part on the right.", kSmithStageX + 24, 502);
    }
    for (size_t i = 0; i < lines.size() && i < 9; i++) {
        const double x = kSmithStageX + 24 + (i % 2) * 200;
        const double y = 500 + (i / 2) * 26;
        g.setFont(12, false);
        g.setColor(RGBA(255, 255, 255, 170));
        g.drawString(lines[i].label, x, y);
        g.setFont(13, true);
        g.setColor(lines[i].good > 0 ? RGBA(120, 230, 140) : lines[i].good < 0 ? RGBA(255, 130, 100) : pal::White);
        rightAligned(g, lines[i].value, x + 176, y);
    }
    if (lines.size() > 9) {
        g.setFont(11, false);
        g.setColor(RGBA(255, 255, 255, 110));
        g.drawString("...", kSmithStageX + 24, 640);
    }

    // The parts.
    panel(g, kSmithRightX, 160, kSmithRightW, 530, 16, 170);
    for (const SmithRow& r : smithRows(smithWeapon_)) {
        if (r.id < 0) {
            g.setFont(13, true);
            g.setColor(kGold);
            g.drawString(kSlotNames[-r.id - 1], kSmithRightX + 16 + r.col * kSmithColStep, r.y + 12);
            continue;
        }
        const attach::Def& a = attach::def(r.id);
        const bool worn = fit[a.slot] == r.id;
        const bool owned = profile.ownsAttachment(r.id);
        const bool hot = hoverAtt_ == r.id;
        const double rx = kSmithRightX + 12 + r.col * kSmithColStep;
        panel(g, rx, r.y, kSmithColW, kSmithOptH, 8, worn ? 215 : hot ? 195 : 140);
        if (worn) {
            g.setColor(kGold);
            g.setStroke(2);
            g.drawRoundRect(rx, r.y, kSmithColW, kSmithOptH, 8, 8);
            g.setStroke(1);
        }
        g.setFont(11, true);
        g.setColor(worn ? RGBA(255, 214, 90) : pal::White);
        g.drawString(a.name, rx + 9, r.y + 20);
        g.setFont(11, true);
        if (worn) {
            g.setColor(kGold);
            rightAligned(g, "FITTED", rx + kSmithColW - 9, r.y + 20);
        } else if (owned) {
            g.setColor(RGBA(120, 230, 140));
            rightAligned(g, "OWNED", rx + kSmithColW - 9, r.y + 20);
        } else {
            g.setColor(profile.money >= a.price ? RGBA(255, 255, 255) : RGBA(255, 110, 90));
            rightAligned(g, money(a.price), rx + kSmithColW - 9, r.y + 20);
        }
    }
    if (railMenu_ >= 0) {
        const std::vector<RailEntry> entries = railEntries(smithWeapon_, railMenu_);
        panel(g, railMenuX_, railMenuY_, kRailMenuW, 30 + entries.size() * kRailRowH, 10, 245);
        g.setFont(12, true);
        g.setColor(kGold);
        g.drawString(kRailNames[railMenu_], railMenuX_ + 12, railMenuY_ + 19);
        for (size_t i = 0; i < entries.size(); i++) {
            const RailEntry& e = entries[i];
            const double y = railMenuY_ + 24 + i * kRailRowH;
            const bool hot = hoverRailEntry_ == static_cast<int>(i);
            if (hot) {
                g.setColor(RGBA(255, 255, 255, 40));
                g.fillRoundRect(railMenuX_ + 4, y, kRailMenuW - 8, kRailRowH - 2, 6, 6);
            }
            const bool here = e.id > 0 && fit[attach::def(e.id).slot] == e.id
                    && (e.side < 0 || fit.laserSide == e.side);
            g.setFont(11, true);
            g.setColor(here ? RGBA(255, 214, 90) : e.id <= 0 ? RGBA(255, 255, 255, 160) : pal::White);
            g.drawString(e.label, railMenuX_ + 12, y + 17);
            if (e.id > 0) {
                g.setFont(11, true);
                if (here) {
                    g.setColor(kGold);
                    rightAligned(g, "FITTED", railMenuX_ + kRailMenuW - 12, y + 17);
                } else if (profile.ownsAttachment(e.id)) {
                    g.setColor(RGBA(120, 230, 140));
                    rightAligned(g, "OWNED", railMenuX_ + kRailMenuW - 12, y + 17);
                } else {
                    g.setColor(profile.money >= attach::def(e.id).price ? pal::White : RGBA(255, 110, 90));
                    rightAligned(g, money(attach::def(e.id).price), railMenuX_ + kRailMenuW - 12, y + 17);
                }
            }
        }
    }
    if (hoverAtt_ > 0) {
        g.setFont(12, false);
        g.setColor(RGBA(255, 255, 255, 190));
        g.drawString(attach::def(hoverAtt_).blurb, kSmithRightX + 16, 676);
    } else if (smithRows(smithWeapon_).empty()) {
        g.setFont(13, false);
        g.setColor(RGBA(255, 255, 255, 130));
        g.drawString("Nothing fits this gun.", kSmithRightX + 16, 200);
    }
}

MenuAction MainMenu::update(Profile& profile) {
    Vector2 m = GetMousePosition();
    noticeT_ = std::max(0.0, noticeT_ - GetFrameTime());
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
    if (IsKeyPressed(KEY_TAB)) {
        tab_ = (tab_ + 1) % 4;
    }
    if (IsKeyPressed(KEY_ONE)) {
        tab_ = 0;
    }
    if (IsKeyPressed(KEY_TWO)) {
        tab_ = 1;
    }
    if (IsKeyPressed(KEY_THREE)) {
        tab_ = 2;
    }
    if (IsKeyPressed(KEY_FOUR)) {
        tab_ = 3;
    }

    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE)) {
        return MenuAction::Play;
    }
    if (IsKeyPressed(KEY_ESCAPE)) {
        return MenuAction::Quit;
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (hoverTab_ >= 0) {
            tab_ = hoverTab_;
            return MenuAction::None;
        }
        if (hoverButton_ == 0) {
            return MenuAction::Play;
        }
        if (hoverButton_ == 1) {
            return MenuAction::Settings;
        }
        if (hoverButton_ == 2) {
            return MenuAction::Quit;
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
        // The map at its own proportions, centred in the frame.
        const double s = std::min(pw / c.preview.width, ph / c.preview.height);
        const double mw = c.preview.width * s, mh = c.preview.height * s;
        const double ox = px + (pw - mw) / 2, oy = py + (ph - mh) / 2;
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

    g.setFont(13, false);
    g.setColor(RGBA(255, 255, 255, 190));
    for (size_t k = 0; k < c.blurb.size(); k++) {
        centered(g, c.blurb[k], x + kCardW / 2.0, py + ph + 30 + k * 19);
    }
}

void MainMenu::drawMapTab(Canvas& g, double time) const {
    g.setFont(14, false);
    g.setColor(RGBA(255, 255, 255, 150));
    g.drawString("CHOOSE A MAP", 60, 126);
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
        g.drawString("MOUSE WHEEL / ARROWS / DRAG BAR TO SCROLL", WIDTH - 60 - 290, 126);
    }
    // Cards, clipped to the strip (glow of the selected one included).
    g.setClip(kStripX - 8, kCardY - 12, kStripW + 16, kCardH + 28);
    for (size_t k = 0; k < cards_.size(); k++) {
        const double x = kStripX - mapScroll_ + k * (kCardW + kCardGap);
        if (x + kCardW < kStripX || x > kStripX + kStripW) {
            continue;
        }
        drawCard(g, static_cast<int>(k), x, kCardY + 8, time);
    }
    g.clearClip();

    // Time of day and weather.
    g.setFont(13, true);
    g.setColor(kGold);
    g.drawString("TIME", 60, kPillY + 20);
    g.drawString("WEATHER", 490, kPillY + 20);
    auto pill = [&](double x, const std::string& label, bool sel, bool hot) {
        g.setColor(sel ? RGBA(255, 196, 60, 235) : RGBA(255, 255, 255, hot ? 56 : 26));
        g.fillRoundRect(x, kPillY, kPillW, kPillH, 15, 15);
        g.setFont(12, true);
        g.setColor(sel ? RGBA(20, 18, 12) : pal::White);
        centered(g, label, x + kPillW / 2.0, kPillY + 20);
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
    const double by = 520;
    const double bw = WIDTH - 120;
    panel(g, bx, by, bw, 180, 14);
    g.setFont(14, true);
    g.setColor(kGold);
    g.drawString("BRIEFING", bx + 20, by + 28);
    g.setFont(13, false);
    g.setColor(RGBA(255, 255, 255, 200));
    const char* const brief[5] = {
        "Every step, reload and shot makes noise (watch the dB meter).",
        "Walls and doors muffle it; enemies investigate what they hear.",
        "Seen = engaged: they radio squad mates, flank and set ambushes.",
        "Night and fog shorten enemy sight; rain and thunder hide your noise.",
        "Kills pay $30, +$10 for a headshot, +$5 if they never saw you.",
    };
    for (int k = 0; k < 5; k++) {
        g.drawString(brief[k], bx + 20, by + 54 + k * 22);
    }
    const char* const keys[10][2] = {
        {"WASD / MOUSE", "Move / look"}, {"SHIFT / C", "Sprint / crouch"}, {"LMB / RMB", "Fire / aim"},
        {"1 / 2", "Gun / holster"}, {"3 / 4", "Utility (hold, release)"}, {"5", "Medkit (click)"},
        {"F", "Open door / shout"},      {"G", "Backpack"},                {"J / Y / N", "Laser / light / NVG"},
        {"ESC", "Pause"},
    };
    for (int k = 0; k < 10; k++) {
        double kx = bx + bw * 0.52 + (k / 5) * bw * 0.24;
        double ky = by + 28 + (k % 5) * 26;
        g.setFont(13, true);
        g.setColor(pal::White);
        g.drawString(keys[k][0], kx, ky);
        g.setFont(13, false);
        g.setColor(RGBA(255, 255, 255, 160));
        g.drawString(keys[k][1], kx + 100, ky);
    }
}

void MainMenu::drawLoadoutTab(Canvas& g, double time, const Profile& profile) const {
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
        gunIcon(g, wd.style, kColL + kColLW - 66, y + 20, 0.17, RGBA(120, 124, 134));
    };

    // Suppressor switch of the chosen gun in a slot (shared with the gunsmith page).
    auto suppChip = [&](int slot) {
        const int gun = slot == 0 ? kit_.primary : kit_.secondary;
        const bool can = def(gun).suppressedDb > 0;
        const bool on = can && profile.suppressed[gun];
        const bool hot = hoverSuppressorChip_ == slot;
        const double x = suppChipX(), y = suppChipY(slot);
        g.setColor(on ? RGBA(120, 200, 255, hot ? 110 : 70) : RGBA(255, 255, 255, can ? (hot ? 70 : 34) : 14));
        g.fillRoundRect(x, y, kSuppW, kSuppH, 10, 10);
        g.setFont(11, true);
        g.setColor(can ? pal::White : RGBA(255, 255, 255, 90));
        centered(g, !can ? "NO SUPPRESSOR" : on ? "SUPPRESSOR: ON" : "SUPPRESSOR: OFF", x + kSuppW / 2.0, y + 14);
    };
    g.setFont(13, true);
    g.setColor(kGold);
    g.drawString("PRIMARY", kColL, 170);
    suppChip(0);
    for (size_t i = 0; i < prim.size(); i++) {
        weaponRow(prim[i], primaryRowY(static_cast<int>(i)));
    }
    g.setFont(13, true);
    g.setColor(kGold);
    g.drawString("SECONDARY", kColL, kSecY - 10);
    suppChip(1);
    for (size_t i = 0; i < sec.size(); i++) {
        weaponRow(sec[i], secondaryRowY(static_cast<int>(i)));
    }

    // ---- centre: details of the focused weapon ----
    const WeaponDef& wd = def(focus);
    panel(g, kColC, 160, kColCW, 464, 16, 190);
    g.setFont(26, true);
    g.setColor(pal::White);
    centered(g, wd.name, kColC + kColCW / 2.0, 200);
    g.setFont(12, true);
    g.setColor(kGold);
    centered(g, wd.kind, kColC + kColCW / 2.0, 220);
    g.setColor(RGBA(255, 255, 255, 14));
    g.fillRoundRect(kColC + 20, 240, kColCW - 40, 128, 10, 10);
    gunIcon(g, wd.style, kColC + kColCW / 2.0 - 8, 300, 0.68, RGBA(150, 154, 164));

    g.setFont(13, false);
    g.setColor(RGBA(255, 255, 255, 190));
    // Wrap the blurb on two lines.
    {
        std::string text = wd.blurb;
        size_t cut = text.size() > 44 ? text.rfind(' ', 44) : std::string::npos;
        if (cut == std::string::npos) {
            centered(g, text, kColC + kColCW / 2.0, 392);
        } else {
            centered(g, text.substr(0, cut), kColC + kColCW / 2.0, 392);
            centered(g, text.substr(cut + 1), kColC + kColCW / 2.0, 410);
        }
    }
    const double bx = kColC + 28;
    const double bw = kColCW - 56;
    statBar(g, bx, 418, bw, "DAMAGE", wd.sDamage, RGBA(255, 96, 70));
    statBar(g, bx, 436, bw, "FIRE RATE", wd.sRate, RGBA(255, 190, 60));
    statBar(g, bx, 454, bw, "ACCURACY", wd.sAccuracy, RGBA(120, 220, 120));
    statBar(g, bx, 472, bw, "CONTROL", wd.sControl, RGBA(90, 190, 255));
    statBar(g, bx, 490, bw, "STEALTH", wd.sQuiet, RGBA(190, 140, 255));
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
    }
    label("MEDKITS (K)", kMedkitY);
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
        std::snprintf(line, sizeof line, "SPACE %d/%d   LOAD %.1f KG   SPEED %d%%   MAG %d RND  BOX %d RND",
                      pack::slotsUsed(kit_), pack::capacity(kit_.backpack), kg,
                      static_cast<int>(pack::speedFactor(kg) * 100.0 + 0.5), ms0, pack::boxRounds(ms0));
        g.setFont(12, false);
        g.setColor(freeSlots <= 0 ? RGBA(255, 150, 90, 230) : RGBA(255, 255, 255, 150));
        centered(g, line, kColC + kColCW / 2.0, kSupplyInfoY);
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
    g.drawString("UTILITIES  (PICK TWO)", kColR, 170);
    for (int i = 0; i < UTIL_COUNT; i++) {
        const UtilDef& ud = utilDef(i);
        const double y = kUtilY + i * kUtilStep;
        const bool sel = kit_.util[0] == i || kit_.util[1] == i;
        const bool hot = hoverUtil_ == i;
        panel(g, kColR, y, kColRW, kUtilH, 14, sel ? 210 : hot ? 190 : 140);
        if (sel) {
            g.setColor(kGold);
            g.setStroke(2);
            g.drawRoundRect(kColR, y, kColRW, kUtilH, 14, 14);
            g.setStroke(1);
        }
        g.setColor(RGBA(255, 255, 255, 12));
        g.fillRoundRect(kColR + 12, y + 14, 96, 106, 10, 10);
        drawGrenadeSprite(g, kColR + 60, y + 70, 30, time * 0.7 + i, 0, i);
        g.setFont(15, true);
        g.setColor(sel ? RGBA(255, 214, 90) : pal::White);
        g.drawString(ud.name, kColR + 120, y + 30);
        g.setFont(12, false);
        g.setColor(RGBA(255, 255, 255, 170));
        std::string text = ud.blurb;
        int line1 = 0;
        size_t pos = 0;
        while (pos < text.size() && line1 < 4) {
            size_t end = std::min(text.size(), pos + 26);
            if (end < text.size()) {
                size_t sp = text.rfind(' ', end);
                if (sp != std::string::npos && sp > pos) {
                    end = sp;
                }
            }
            g.drawString(text.substr(pos, end - pos), kColR + 120, y + 52 + line1 * 16);
            pos = end + 1;
            line1++;
        }
        g.setFont(13, true);
        g.setColor(sel ? kGold : RGBA(255, 255, 255, 120));
        g.drawString("x" + std::to_string(ud.count), kColR + 120, y + kUtilH - 12);
    }

    // ---- melee ----
    g.setFont(13, true);
    g.setColor(kGold);
    g.drawString("MELEE  (Z IN MISSION)", kColR, kMeleeY - 10);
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
    }
    // ---- bottom strip: current kit + randomise ----
    panel(g, 50, 636, 740, 54, 12);
    g.setFont(13, true);
    g.setColor(kGold);
    g.drawString("YOUR KIT", 68, 658);
    g.setFont(15, true);
    g.setColor(pal::White);
    std::string kit = std::string(def(kit_.primary).name) + "   +   " + def(kit_.secondary).name + "   +   "
            + kUtilShort[kit_.util[0]] + " x" + std::to_string(utilDef(kit_.util[0]).count) + "   "
            + kUtilShort[kit_.util[1]] + " x" + std::to_string(utilDef(kit_.util[1]).count);
    g.drawString(kit, 68, 678);
    panel(g, kColR, 636, kColRW, 54, 12, hoverRandom_ ? 200 : 150);
    g.setFont(15, true);
    g.setColor(hoverRandom_ ? kGold : pal::White);
    centered(g, "RANDOMISE LOADOUT", kColR + kColRW / 2.0, 668);
}

void MainMenu::drawCharacterTab(Canvas& g, double time, const Profile& profile, const Game& game) const {
    // Soldier preview.
    panel(g, 50, 160, 380, 530, 16, 170);
    g.fillVerticalGradient(58, 168, 364, 514, RGBA(255, 255, 255, 10), RGBA(0, 0, 0, 70));
    g.setColor(RGBA(0, 0, 0, 90));
    g.fillOval(120, 622, 240, 30);
    game.drawCharacterPreview(g, 240, 640, 430, profile, time);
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
        g.setFont(13, true);
        if (sel) {
            g.setColor(kGold);
            rightAligned(g, "EQUIPPED", kCharX + kCharW - 14, y + 22);
        } else if (owned) {
            g.setColor(RGBA(120, 230, 140));
            rightAligned(g, "OWNED - EQUIP", kCharX + kCharW - 14, y + 22);
        } else {
            g.setColor(profile.money >= h.price ? RGBA(255, 255, 255) : RGBA(255, 110, 90));
            rightAligned(g, "BUY  " + money(h.price), kCharX + kCharW - 14, y + 22);
        }
    }

    g.setFont(13, true);
    g.setColor(kGold);
    g.drawString("NIGHT VISION  (B IN MISSION)", kCharX, 544);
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
        g.setFont(13, true);
        if (sel) {
            g.setColor(kGold);
            rightAligned(g, "EQUIPPED", kCharX + kCharW - 14, y + 22);
        } else if (owned) {
            g.setColor(RGBA(120, 230, 140));
            rightAligned(g, "OWNED - EQUIP", kCharX + kCharW - 14, y + 22);
        } else {
            g.setColor(profile.money >= n.price ? RGBA(255, 255, 255) : RGBA(255, 110, 90));
            rightAligned(g, "BUY  " + money(n.price), kCharX + kCharW - 14, y + 22);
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
    g.drawString("FPS GAME", 52, 66);
    g.setColor(pal::White);
    g.drawString("FPS GAME", 50, 63);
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
    }

    // Tabs.
    const char* const tabs[4] = {"1  MAP", "2  LOADOUT", "3  CHARACTER", "4  GUNSMITH"};
    for (int i = 0; i < 4; i++) {
        const double x = kTabX0 + i * 184;
        const bool sel = tab_ == i;
        g.setColor(sel ? RGBA(255, 196, 60, 235) : RGBA(255, 255, 255, hoverTab_ == i ? 60 : 28));
        g.fillRoundRect(x, kTabY, 172, 38, 19, 19);
        g.setFont(15, true);
        g.setColor(sel ? RGBA(20, 18, 12) : pal::White);
        centered(g, tabs[i], x + 86, kTabY + 25);
    }

    switch (tab_) {
        case 0: drawMapTab(g, time); break;
        case 1: drawLoadoutTab(g, time, profile); break;
        case 2: drawCharacterTab(g, time, profile, game); break;
        default: drawGunsmithTab(g, time, profile, game); break;
    }

    button(g, mainButtonX(0), kButtonY, "DEPLOY", true, hoverButton_ == 0);
    button(g, mainButtonX(1), kButtonY, "SETTINGS", false, hoverButton_ == 1);
    button(g, mainButtonX(2), kButtonY, "QUIT", false, hoverButton_ == 2);

    g.setFont(12, false);
    g.setColor(RGBA(255, 255, 255, 110));
    centered(g, "TAB  next page      ENTER  deploy      ESC  quit", WIDTH / 2.0, HEIGHT - 12);
}

// ============================================================
// PAUSE MENU
// ============================================================

namespace {

constexpr int kPauseCount = 6;
const char* const kPauseItems[kPauseCount] = {"RESUME", "RESTART MAP", "LOADOUT", "SETTINGS", "MAIN MENU", "QUIT"};
constexpr int kPauseItemY = 270;
constexpr int kPauseStep = 56;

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

MenuAction PauseMenu::update() {
    static const MenuAction kActions[kPauseCount] = {MenuAction::Resume, MenuAction::Restart, MenuAction::Loadout,
                                                     MenuAction::Settings, MenuAction::MainMenu, MenuAction::Quit};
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
        hover_ = (hover_ + kPauseCount - 1) % kPauseCount;
    }
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) {
        hover_ = (hover_ + 1) % kPauseCount;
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
}

// ============================================================
// SETTINGS MENU
// ============================================================

namespace {

using settings::Settings;

enum class RowKind { Slider, Choice };

struct SettingsRow {
    const char* label;
    RowKind kind;
    int options;          // choices (sliders: 0)
    int section;
};

const char* const kSectionNames[3] = {"CONTROLS", "AUDIO", "COMFORT"};

enum Row { R_SENS, R_AIM, R_INVERT, R_MASTER, R_WEATHER, R_FLASH_COLOR, R_FLASH_STRENGTH, R_LIGHTNING, R_GORE, R_COUNT };

const SettingsRow kRows[R_COUNT] = {
    {"MOUSE SENSITIVITY", RowKind::Slider, 0, 0},
    {"AIM SENSITIVITY", RowKind::Slider, 0, 0},
    {"INVERT Y AXIS", RowKind::Choice, 2, 0},
    {"MASTER VOLUME", RowKind::Slider, 0, 1},
    {"RAIN AND THUNDER", RowKind::Slider, 0, 1},
    {"FLASHBANG COLOR", RowKind::Choice, settings::FLASH_COLOR_COUNT, 2},
    {"FLASHBANG STRENGTH", RowKind::Slider, 0, 2},
    {"LIGHTNING FLASHES", RowKind::Choice, settings::LIGHTNING_COUNT, 2},
    {"GORE", RowKind::Choice, 2, 2},
};

constexpr double kPanelW = 760;
constexpr double kPanelX = (WIDTH - kPanelW) / 2.0;
constexpr double kPanelY = 56;
constexpr double kSetRowH = 36;
constexpr double kControlX = kPanelX + 300;
constexpr double kControlW = kPanelW - 336;       // right edge sits 36 inside the panel
constexpr double kTrackW = kControlW - 84;        // room for the value text
constexpr double kSettingsButtonY = 650;

double rowY(int i) {
    return 166 + i * 42 + kRows[i].section * 32;
}

double sliderMin(int row) {
    return row == R_SENS || row == R_AIM ? Settings::kSensMin : row == R_FLASH_STRENGTH ? Settings::kFlashMin : 0.0;
}
double sliderMax(int row) {
    return row == R_SENS || row == R_AIM ? Settings::kSensMax : 1.0;
}
template <class S>
auto& sliderRef(S& s, int row) {
    switch (row) {
        case R_SENS: return s.mouseSens;
        case R_AIM: return s.aimSens;
        case R_MASTER: return s.masterVolume;
        case R_WEATHER: return s.weatherVolume;
        default: return s.flashStrength;
    }
}
double sliderNorm(const Settings& s, int row) {
    return (sliderRef(s, row) - sliderMin(row)) / (sliderMax(row) - sliderMin(row));
}
// Every slider snaps to steps of 0.05 (5 % for the volumes).
void setSliderNorm(Settings& s, int row, double t) {
    t = std::max(0.0, std::min(1.0, t));
    double v = sliderMin(row) + t * (sliderMax(row) - sliderMin(row));
    sliderRef(s, row) = std::round(v / 0.05) * 0.05;
    s.clamp();
}
std::string sliderText(const Settings& s, int row) {
    char buf[16];
    double v = sliderRef(s, row);
    if (row == R_SENS || row == R_AIM) {
        std::snprintf(buf, sizeof buf, "%.2fx", v);
    } else {
        std::snprintf(buf, sizeof buf, "%d%%", static_cast<int>(std::lround(v * 100)));
    }
    return buf;
}

int choiceValue(const Settings& s, int row) {
    switch (row) {
        case R_INVERT: return s.invertY ? 1 : 0;
        case R_GORE: return s.gore ? 1 : 0;
        case R_FLASH_COLOR: return s.flashColor;
        default: return s.lightning;
    }
}
void setChoice(Settings& s, int row, int v) {
    switch (row) {
        case R_INVERT: s.invertY = v != 0; break;
        case R_GORE: s.gore = v != 0; break;
        case R_FLASH_COLOR: s.flashColor = v; break;
        default: s.lightning = v; break;
    }
    s.clamp();
}
const char* choiceName(int row, int i) {
    if (row == R_INVERT || row == R_GORE) return i ? "ON" : "OFF";
    if (row == R_FLASH_COLOR) return settings::flashColorName(i);
    return settings::lightningName(i);
}

double pillX(int i, int n) {
    const double gap = 8;
    const double w = (kControlW - gap * (n - 1)) / n;
    return kControlX + i * (w + gap);
}
double pillW(int n) {
    return (kControlW - 8.0 * (n - 1)) / n;
}

// Three buttons on the settings page (BACK, KEYBINDS, RESET); two on the keybinds page (BACK, RESET).
double backX(bool keys) { return keys ? WIDTH / 2.0 - kButtonW - 10 : WIDTH / 2.0 - kButtonW * 1.5 - 20; }
double keysBtnX() { return WIDTH / 2.0 - kButtonW / 2.0; }
double resetX(bool keys) { return keys ? WIDTH / 2.0 + 10 : WIDTH / 2.0 + kButtonW * 0.5 + 20; }

constexpr int kKeyRows = 16;                      // actions per column on the keybinds page
constexpr double kKeyRowH = 31;
constexpr double kKeyColW = 330;
double keyColX(int a) { return kPanelX + 36 + (a / kKeyRows) * (kKeyColW + 24); }
double keyRowY(int a) { return 128 + (a % kKeyRows) * kKeyRowH; }
constexpr double kKeyBoxW = 120;

} // namespace

std::string keyName(int code) {
    if (code == settings::kKeyNone) {
        return "UNBOUND";
    }
    if (code >= settings::kMouseBase) {
        const int b = code - settings::kMouseBase;
        static const char* const names[] = {"LEFT CLICK", "RIGHT CLICK", "MIDDLE CLICK"};
        return b >= 0 && b < 3 ? names[b] : "MOUSE " + std::to_string(b + 1);
    }
    if ((code >= 'A' && code <= 'Z') || (code >= '0' && code <= '9')) {
        return std::string(1, static_cast<char>(code));
    }
    if (code >= KEY_F1 && code <= KEY_F12) {
        return "F" + std::to_string(code - KEY_F1 + 1);
    }
    switch (code) {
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
        if (inside(mx, my, kPanelX + 16, rowY(i) - 5, kPanelW - 32, kSetRowH + 10)) {
            return i;
        }
    }
    return -1;
}

MenuAction SettingsMenu::update(Settings& s) {
    if (keysPage_) {
        return updateKeys(s);
    }
    const Vector2 m = GetMousePosition();
    const Settings before = s;
    const bool moved = m.x != lastMx_ || m.y != lastMy_;
    lastMx_ = m.x;
    lastMy_ = m.y;

    hoverButton_ = inside(m.x, m.y, backX(false), kSettingsButtonY, kButtonW, kButtonH) ? 0
                 : inside(m.x, m.y, resetX(false), kSettingsButtonY, kButtonW, kButtonH) ? 1
                 : inside(m.x, m.y, keysBtnX(), kSettingsButtonY, kButtonW, kButtonH) ? 2 : -1;
    const int at = rowAt(m.x, m.y);
    if (moved && at >= 0 && drag_ < 0) {
        focus_ = at;
    }

    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_ENTER)) {
        drag_ = -1;
        return MenuAction::Back;
    }
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) {
        focus_ = (focus_ + R_COUNT - 1) % R_COUNT;
    }
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) {
        focus_ = (focus_ + 1) % R_COUNT;
    }
    const int dir = (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D) ? 1 : 0) -
                    (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A) ? 1 : 0);
    if (dir != 0) {
        if (kRows[focus_].kind == RowKind::Slider) {
            setSliderNorm(s, focus_, sliderNorm(s, focus_) + dir * 0.05);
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
            keysPage_ = true;
            keyFocus_ = 0;
            listening_ = -1;
            return MenuAction::None;
        }
        if (hoverButton_ == 1) {
            Settings fresh;
            std::copy(s.keys, s.keys + settings::ACTION_COUNT, fresh.keys);   // keybinds have their own reset
            s = fresh;
        } else if (at >= 0) {
            focus_ = at;
            if (kRows[at].kind == RowKind::Slider) {
                if (m.x >= kControlX - 12 && m.x <= kControlX + kTrackW + 12) {
                    drag_ = at;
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

    const bool changed = before.mouseSens != s.mouseSens || before.aimSens != s.aimSens ||
                         before.invertY != s.invertY || before.masterVolume != s.masterVolume ||
                         before.weatherVolume != s.weatherVolume || before.flashColor != s.flashColor ||
                         before.flashStrength != s.flashStrength || before.lightning != s.lightning || before.gore != s.gore;
    return changed || released ? MenuAction::SettingsChanged : MenuAction::None;
}

void SettingsMenu::draw(Canvas& g, const Settings& s) const {
    if (keysPage_) {
        drawKeys(g, s);
        return;
    }
    g.setColor(RGBA(0, 0, 0, 170));
    g.fillRect(0, 0, WIDTH, HEIGHT);
    panel(g, kPanelX, kPanelY, kPanelW, 664, 18, 215);

    g.setFont(32, true);
    g.setColor(pal::White);
    centered(g, "SETTINGS", WIDTH / 2.0, kPanelY + 50);

    for (int sec = 0; sec < 3; sec++) {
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
        const double y = rowY(i);
        const bool hot = i == focus_;
        if (hot) {
            g.setColor(RGBA(255, 255, 255, 16));
            g.fillRoundRect(kPanelX + 16, y - 5, kPanelW - 32, kSetRowH + 10, 12, 12);
        }
        g.setFont(15, true);
        g.setColor(hot ? pal::White : RGBA(255, 255, 255, 200));
        g.drawString(kRows[i].label, kPanelX + 36, y + 24);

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
            rightAligned(g, sliderText(s, i), kControlX + kControlW, y + 24);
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
                std::string name = choiceName(i, k);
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
                    g.drawString(name, sx + 20, y + 23);
                } else {
                    centered(g, name, tx, y + 23);
                }
            }
        }
    }

    // What the flash will look like at the chosen colour and strength.
    {
        const double y = rowY(R_GORE) + 50;
        g.setFont(12, false);
        g.setColor(RGBA(255, 255, 255, 120));
        g.drawString("Lower the strength or pick a darker color if flashbangs hurt your eyes.", kPanelX + 36, y);
        g.drawString("Lightning SOFT dims the flashes, OFF removes them (enemies still see by them).", kPanelX + 36,
                     y + 18);
    }

    button(g, backX(false), kSettingsButtonY, "BACK", true, hoverButton_ == 0);
    button(g, keysBtnX(), kSettingsButtonY, "KEYBINDS", false, hoverButton_ == 2);
    button(g, resetX(false), kSettingsButtonY, "RESET DEFAULTS", false, hoverButton_ == 1);

    g.setFont(12, false);
    g.setColor(RGBA(255, 255, 255, 110));
    centered(g, "UP / DOWN  pick      LEFT / RIGHT  change      ESC  back", WIDTH / 2.0, HEIGHT - 12);
}

MenuAction SettingsMenu::updateKeys(Settings& s) {
    using settings::ACTION_COUNT;
    const Vector2 m = GetMousePosition();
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
        if (code != settings::kKeyNone) {
            s.rebind(listening_, code);
            listening_ = -1;
            return MenuAction::SettingsChanged;
        }
        return MenuAction::None;
    }

    if (moved && at >= 0) {
        keyFocus_ = at;
    }
    if (IsKeyPressed(KEY_ESCAPE)) {
        keysPage_ = false;
        return MenuAction::None;
    }
    if (IsKeyPressed(KEY_UP)) {
        keyFocus_ = (keyFocus_ + ACTION_COUNT - 1) % ACTION_COUNT;
    }
    if (IsKeyPressed(KEY_DOWN)) {
        keyFocus_ = (keyFocus_ + 1) % ACTION_COUNT;
    }
    if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_RIGHT)) {
        const int other = keyFocus_ < kKeyRows ? keyFocus_ + kKeyRows : keyFocus_ - kKeyRows;
        keyFocus_ = std::min(other, ACTION_COUNT - 1);
    }
    if (IsKeyPressed(KEY_ENTER)) {
        listening_ = keyFocus_;
        return MenuAction::None;
    }
    if (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressed(KEY_DELETE)) {
        s.rebind(keyFocus_, settings::defaultKey(keyFocus_));   // (an unbound default clears the key)
        return MenuAction::SettingsChanged;
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (hoverButton_ == 0) {
            keysPage_ = false;
        } else if (hoverButton_ == 1) {
            s.resetKeys();
            return MenuAction::SettingsChanged;
        } else if (at >= 0) {
            keyFocus_ = at;
            listening_ = at;
        }
    }
    return MenuAction::None;
}

void SettingsMenu::drawKeys(Canvas& g, const Settings& s) const {
    g.setColor(RGBA(0, 0, 0, 170));
    g.fillRect(0, 0, WIDTH, HEIGHT);
    panel(g, kPanelX, kPanelY, kPanelW, 664, 18, 215);

    g.setFont(32, true);
    g.setColor(pal::White);
    centered(g, "KEYBINDS", WIDTH / 2.0, kPanelY + 50);

    for (int a = 0; a < settings::ACTION_COUNT; a++) {
        const double x = keyColX(a);
        const double y = keyRowY(a);
        const bool hot = a == keyFocus_;
        const bool waiting = a == listening_;
        if (hot) {
            g.setColor(RGBA(255, 255, 255, 16));
            g.fillRoundRect(x - 8, y, kKeyColW + 16, kKeyRowH - 2, 10, 10);
        }
        g.setFont(13, true);
        g.setColor(hot ? pal::White : RGBA(255, 255, 255, 200));
        g.drawString(settings::actionName(a), x, y + 22);

        const double bx = x + kKeyColW - kKeyBoxW;
        const bool changed = s.keys[a] != settings::defaultKey(a);
        g.setColor(waiting ? RGBA(255, 196, 60, 235) : RGBA(255, 255, 255, 28));
        g.fillRoundRect(bx, y + 3, kKeyBoxW, kKeyRowH - 8, 12, 12);
        g.setFont(12, true);
        g.setColor(waiting ? RGBA(20, 18, 12) : changed ? kGold : pal::White);
        centered(g, waiting ? "PRESS A KEY..." : keyName(s.keys[a]), bx + kKeyBoxW / 2.0, y + 21);
    }

    button(g, backX(true), kSettingsButtonY, "BACK", true, hoverButton_ == 0);
    button(g, resetX(true), kSettingsButtonY, "RESET KEYS", false, hoverButton_ == 1);

    g.setFont(12, false);
    g.setColor(RGBA(255, 255, 255, 110));
    centered(g, "Click a row (or ENTER) then press the new key or mouse button.   ESC cancels   BACKSPACE restores that default",
             WIDTH / 2.0, HEIGHT - 12);
}
