// The ammo check (T, realistic UI system 4): no ammo numbers on the screen. The gun comes round and the support
// hand slides the magazine part way out (GameGunRender viewmodelPose / viewParams); the gun model itself shows
// what is left (GunModels magCheckMarks: witness holes, the top round or the follower, a revolver's open
// cylinder). Then a glance down at the rig, drawn here: the spare magazines in their pouches, the grenades on
// the belt, the medkits.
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

const RGBA kBrass(206, 166, 82), kPolymer(40, 40, 44);

} // namespace

// A glance down at the chest rig: one pouch per magazine you carry (a magazine top shows where it is full),
// then the grenades and the medkits clipped on. Lit like the scene, drawn behind the lens like everything you see.
void Game::drawGearCheck(Canvas& g) const {
    const double glance = ammoCheckGlance();
    if (glance < 0.02 || thirdPerson || player.health <= 0) {
        return;
    }
    const cosmetics::UniformDef& u = cosmetics::uniform(profile_.uniform);
    const RGBA vest = cosmetics::vestStyleColor(profile_.vestStyle, u.vest);
    const double k = std::max(0.25, std::min(1.0, 0.45 + 0.55 * lightAt(zoneAt(player.x, player.y))
                                                         * litFactor(player.x, player.y)));
    const double rise = 190 * glance;
    const double y0 = HEIGHT - rise;
    // The front of the carrier, filling the bottom of the view.
    g.setColor(lit(vest, k * 0.85));
    {
        const double xs[4] = {120, WIDTH - 120.0, WIDTH + 40.0, -40};
        const double ys[4] = {y0 + 18, y0 + 18, HEIGHT + 10.0, HEIGHT + 10.0};
        g.fillPolygon(xs, ys, 4);
    }
    const loadout::WeaponDef& wd = wdef();
    const int ms = std::max(1, wd.magSize);
    const int carried = player.magsHeld[player.weapon];
    const int full = std::min(carried, (player.reserve[player.weapon] + ms - 1) / ms);
    // The belt's utility slots (what the utility key cycles); what is in the backpack is not on the rig.
    const int items = carried + bal::UTIL_EQUIP_SLOTS + player.medkits;
    const double pw = std::min(64.0, (WIDTH - 300.0) / std::max(1, items));
    double x = WIDTH / 2.0 - pw * items / 2.0;
    auto pouch = [&](double px, double h) {
        g.setColor(lit(vest, k * 0.7));
        g.fillRoundRect(px + 3, y0 + 40, pw - 6, h, 8, 8);
        g.setColor(lit(vest, k * 0.55));
        g.fillRect(px + 3, y0 + 40, pw - 6, 6);   // the flap's edge
    };
    for (int i = 0; i < carried; i++, x += pw) {
        if (i < full) {
            g.setColor(lit(kPolymer, k));
            g.fillRect(x + pw * 0.22, y0 + 22, pw * 0.56, 26);
            g.setColor(lit(kBrass, k));
            g.fillOval(x + pw * 0.34, y0 + 16, pw * 0.32, 10);
        }
        pouch(x, 90);
    }
    static const RGBA kUtil[loadout::UTIL_COUNT] = {RGBA(74, 86, 54), RGBA(150, 150, 140), RGBA(36, 36, 36), RGBA(120, 128, 110),
                                              RGBA(150, 126, 88)};
    for (int slot = 0; slot < bal::UTIL_EQUIP_SLOTS; slot++, x += pw) {
        const int t = player.utilSlot[slot];
        if (t < 0 || t >= loadout::UTIL_COUNT || player.util[t] <= 0) {
            pouch(x, 70);   // an empty pouch
            continue;
        }
        {
            g.setColor(lit(kUtil[t], k));
            if (t == 0) {
                g.fillOval(x + pw * 0.2, y0 + 14, pw * 0.6, pw * 0.6);   // a frag's round body
            } else {
                g.fillRoundRect(x + pw * 0.26, y0 + 12, pw * 0.48, 40, 6, 6);   // a canister
            }
            g.setColor(lit(RGBA(160, 160, 150), k));
            g.fillRect(x + pw * 0.42, y0 + 8, pw * 0.16, 8);   // fuze / cap
            pouch(x, 70);
        }
    }
    for (int i = 0; i < player.medkits; i++, x += pw) {
        pouch(x, 80);
        g.setColor(lit(RGBA(190, 36, 32), k));
        g.fillRect(x + pw / 2 - 4, y0 + 60, 8, 26);
        g.fillRect(x + pw / 2 - 13, y0 + 69, 26, 8);
    }
}
