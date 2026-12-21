#pragma once
// What the gunsmith shows about a gun and its parts: the stat bars, the list of what the parts change, and a preview
// of the gun with one more part fitted (or one taken off) before it is bought or fitted. Platform independent.

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "core/Attachments.h"
#include "core/Balance.h"
#include "core/Weapons.h"

namespace smith {

// The gun as its shots leave it: attach::effective, plus what a suppressor does where the shot is fired
// (GameCombat: the suppressed report, SUPPRESSOR_SPREAD / _RECOIL / _DAMAGE, VIS_FIRING_SUPPRESSED).
inline loadout::WeaponDef handled(int weapon, const attach::Fit& fit) {
    loadout::WeaponDef w = attach::effective(weapon, fit);
    if (attach::suppressorFitted(weapon, fit) && w.suppressedDb > 0) {
        w.damage = std::round(w.damage * bal::SUPPRESSOR_DAMAGE);
        w.spread *= bal::SUPPRESSOR_SPREAD;
        w.recoil *= bal::SUPPRESSOR_RECOIL;
        w.recoilPitch *= bal::SUPPRESSOR_RECOIL;
        w.noiseDb = w.suppressedDb;
        w.firingVis = std::min(w.firingVis, (bal::VIS_FIRING_SUPPRESSED - 1.0) / (bal::VIS_FIRING - 1.0));
    }
    return w;
}

// The fit with part `id` put on (id 0: what is in `slot` taken off), as the gunsmith fits it: a laser, light or grip
// goes on rail `side`, a magnifier wherever it has room. `room` (if given) is false when the part has no room there;
// the fit is then returned with the part set but not placed.
inline attach::Fit withPart(int weapon, const attach::Fit& fit, int slot, int id, int side, bool* room = nullptr) {
    attach::Fit next = fit;
    bool ok = true;
    if (id == attach::NONE) {
        next.clearPart(slot);
    } else {
        const attach::Def& d = attach::def(id);
        if (next[d.slot] != id) {
            next.skin[d.slot] = 0;   // a new part comes as made
        }
        next[d.slot] = id;
        ok = !attach::Fit::laneSlot(d.slot) || d.slot == attach::OPTIC
                || (attach::Fit::railSlot(d.slot) ? next.place(weapon, d.slot, side) : next.placeAnywhere(weapon, d.slot));
    }
    next.clampMounts(weapon);
    if (room) {
        *room = ok;
    }
    return next;
}

// The gunsmith's stat bars, 0..1 and longer is better (not clamped here: a part can push a bar past full). They start
// from the stock menu bars of loadout::WeaponDef and move by what the parts change.
enum Bar { DAMAGE, ACCURACY, CONTROL, HANDLING, MOBILITY, STEALTH, BAR_COUNT };
inline const char* barName(int b) {
    static const char* const kNames[BAR_COUNT] = {"DAMAGE", "ACCURACY", "CONTROL", "HANDLING", "MOBILITY", "STEALTH"};
    return kNames[std::max(0, std::min(BAR_COUNT - 1, b))];
}
struct Bars {
    double v[BAR_COUNT] = {};
};
inline Bars bars(int weapon, const loadout::WeaponDef& w) {
    const loadout::WeaponDef& b = loadout::def(weapon);
    Bars r;
    r.v[DAMAGE] = b.sDamage * w.damage / b.damage;
    r.v[ACCURACY] = b.sAccuracy * b.spread / w.spread;
    r.v[CONTROL] = b.sControl * b.recoil / w.recoil;
    r.v[HANDLING] = bal::SMITH_HANDLING_STOCK * w.adsSpeed / b.adsSpeed;
    r.v[MOBILITY] = (w.moveSpeed - bal::SMITH_MOBILITY_FLOOR) / (bal::SMITH_MOBILITY_FULL - bal::SMITH_MOBILITY_FLOOR);
    r.v[STEALTH] = b.sQuiet + (b.noiseDb - w.noiseDb) / bal::SMITH_STEALTH_DB_PER_BAR;
    return r;
}
inline Bars bars(int weapon, const attach::Fit& fit) { return bars(weapon, handled(weapon, fit)); }

// One line of "what changes": a label, the change in words, and whether it is better (+1) or worse (-1).
struct Change {
    std::string label, value;
    int good;
};
// What changes going from gun `was` to gun `now` (both as handled() gives them), in a fixed order.
inline std::vector<Change> changes(const loadout::WeaponDef& was, const loadout::WeaponDef& now) {
    std::vector<Change> out;
    auto pct = [](double ratio) {
        const int v = static_cast<int>(std::lround((ratio - 1.0) * 100));
        return (v > 0 ? "+" : "") + std::to_string(v) + "%";
    };
    auto add = [&](const char* label, double n, double w, bool lowerIsBetter) {
        if (w <= 0 || std::fabs(n / w - 1.0) < 0.005) {
            return;
        }
        out.push_back({label, pct(n / w), (n > w) != lowerIsBetter ? 1 : -1});
    };
    add("DAMAGE", now.damage, was.damage, false);
    add("RECOIL", now.recoil, was.recoil, true);
    add("ACCURACY", now.spread, was.spread, true);
    add("HIP ACCURACY", now.hipSpread, was.hipSpread, true);
    add("ZOOM", was.adsFov, now.adsFov, false);
    add("SIGHTS UP", now.adsSpeed, was.adsSpeed, false);
    add("RELOAD TIME", now.reloadTime, was.reloadTime, true);
    add("WALKING SPEED", now.moveSpeed, was.moveSpeed, false);
    if (now.magSize != was.magSize) {
        out.push_back({"MAGAZINE", std::to_string(was.magSize) + " -> " + std::to_string(now.magSize),
                       now.magSize > was.magSize ? 1 : -1});
    }
    const int db = static_cast<int>(std::lround(now.noiseDb - was.noiseDb));
    if (db != 0) {
        out.push_back({"REPORT", (db > 0 ? "+" : "") + std::to_string(db) + " dB", db > 0 ? -1 : 1});
    }
    if (std::fabs(now.firingVis - was.firingVis) > 1e-6) {
        const bool less = now.firingVis < was.firingVis;
        out.push_back({"MUZZLE FLASH", less ? (now.firingVis < 0.5 ? "HIDDEN" : "SOFTER") : "SHOWN", less ? 1 : -1});
    }
    return out;
}

} // namespace smith
