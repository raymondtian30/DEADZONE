#pragma once

#include <algorithm>
#include <cmath>

#include "core/Balance.h"
#include "core/Weapons.h"

// Weapon attachments you buy in the gunsmith. Each one fits a slot on a gun
// and changes its numbers. The suppressor is one of them: it goes in the muzzle
// slot alongside the compensator, the brake and the flash hider, so a gun wears
// one muzzle device or the other, never both.
namespace attach {

enum Slot { OPTIC = 0, MUZZLE, GRIP, MAG, LASER, RAIL, LIGHT, SLOT_COUNT };   // LIGHT: the flashlight, apart from the laser

enum Id {
    NONE = 0,
    RED_DOT, HOLO, ACOG, SCOPE6, SCOPE8,    // optics
    COMPENSATOR, FLASH_HIDER,               // muzzle
    VERTICAL_GRIP, ANGLED_GRIP,             // grips
    EXTENDED_MAG,                           // magazines
    // Added later (the ids above are in saved profiles, so new ones go on the end):
    SCOPE4, MUZZLE_BRAKE, BIPOD, LASER_RED, LASER_GREEN, LASER_IR,
    RAIL_KIT,                               // retired: every gun has rails now (kept so saved ids stay put)
    FLASHLIGHT,                             // a white light in its own slot (toggled with the laser key)
    SUPPRESSOR,                             // muzzle slot: quiet shots, softer flash, a little less punch
    IRON_SIGHTS,                            // optic slot, free: the open sights on a gun that comes with a red dot or scope
    COUNT
};

struct Def {
    const char* name;
    const char* blurb;
    Slot slot;
    int price;
    // Multipliers on the weapon's stock numbers (1 = unchanged).
    double adsFov = 1;        // < 1 zooms in
    double adsSpeed = 1;
    double spread = 1;
    double recoil = 1;        // kick of the viewmodel and the climb of the view
    double reload = 1;
    double mag = 1;
    double move = 1;
    double noiseDb = 0;       // added to the report
    double firingVis = 1;
    int scopeStyle = -1;      // >= 0: looks through a scope of that style
    double hipSpread = 1;     // spread multiplier when not aiming down the sights
    int laser = 0;            // 1 red, 2 green, 3 infrared, 4 flashlight
};

inline const Def& def(int id) {
    static const Def kDefs[COUNT] = {
        {"STOCK", "", OPTIC, 0},
        {"RED DOT", "Clean, fast sight picture. Raises quicker, a touch steadier.", OPTIC, 150,
         1.0, 1.10, 0.97, 1, 1, 1, 1, 0, 1, -1},
        {"HOLOGRAPHIC", "Wide window and a slight magnification. Quick and accurate.", OPTIC, 260,
         0.92, 1.05, 0.94, 1, 1, 1, 1, 0, 1, -1},
        {"ACOG 2.5X", "Short combat scope: real zoom, slower to bring up.", OPTIC, 420,
         0.52, 0.88, 0.92, 1, 1, 1, 1, 0, 1, 1},
        {"6X SCOPE", "Long-range scope for rifles. Slow to raise, heavy zoom.", OPTIC, 750,
         0.46, 0.76, 0.88, 1, 1, 1, 0.98, 0, 1, 0},
        {"8X SCOPE", "Stronger glass for the sniper rifle: reaches out further still.", OPTIC, 520,
         0.80, 0.9, 0.9, 1, 1, 1, 1, 0, 1, 0},
        {"COMPENSATOR", "Tames the muzzle climb. Slightly louder.", MUZZLE, 200,
         1, 1, 1, 0.74, 1, 1, 1, 2, 1, -1},
        {"FLASH HIDER", "Hides the muzzle flash: shooting gives you away less.", MUZZLE, 160,
         1, 1, 1, 0.94, 1, 1, 1, 0, 0.45, -1},
        {"VERTICAL GRIP", "Steadies the gun: less kick and sway while moving.", GRIP, 180,
         1, 0.96, 0.96, 0.86, 1, 1, 0.99, 0, 1, -1},
        {"ANGLED GRIP", "Quick to the shoulder and quicker to settle.", GRIP, 180,
         1, 1.2, 0.97, 0.96, 1, 1, 1.0, 0, 1, -1},
        {"EXTENDED MAG", "Half as many rounds again, a little slower to reload.", MAG, 220,
         1, 1, 1, 1, 1.12, 1.5, 0.99, 0, 1, -1},
        {"4X SCOPE", "Marksman scope: a good reach without losing your feet.", OPTIC, 580,
         0.62, 0.82, 0.9, 1, 1, 1, 0.99, 0, 1, 0},
        {"MUZZLE BRAKE", "Heavy recoil control, but loud and blasts the nearby air.", MUZZLE, 240,
         1, 1, 1, 0.64, 1, 1, 1, 4, 1.15, -1},
        {"BIPOD", "Folded legs and a steadier hold: better aim and recoil, heavier to carry.", GRIP, 210,
         1, 0.94, 0.9, 0.8, 1, 1, 0.96, 0, 1, -1},
        {"RED LASER", "A red dot where the gun points: tighter fire from the hip.", LASER, 140,
         1, 1, 1, 1, 1, 1, 1, 0, 1, -1, 0.80, 1},
        {"GREEN LASER", "Brighter and tighter than red: a better hip shot, bigger dot.", LASER, 210,
         1, 1, 1, 1, 1, 1, 1, 0, 1, -1, 0.72, 2},
        {"IR LASER", "Invisible without night vision; tight hip fire for the careful.", LASER, 260,
         1, 1, 1, 1, 1, 1, 1, 0, 1, -1, 0.76, 3},
        {"RAIL KIT", "Rails all round the handguard: slide the optic along the top and put the laser where you like it.",
         RAIL, 90},
        {"FLASHLIGHT", "A bright white beam for dark rooms and nights. It lights what you look at, and shows them where you are.",
         LIGHT, 120, 1, 1, 1, 1, 1, 1, 1, 0, 1, -1, 1.0, 4},
        // The can's own numbers: a touch slower to the shoulder and heavier up front. Its quiet report, tighter
        // groups, softer kick and lighter hit are handled where the shot is fired (suppressedDb).
        {"SUPPRESSOR", "A can over the muzzle: a quiet, flash-free report that hides where you are shooting from. "
                       "Slightly slower to raise and a little less punch downrange.",
         MUZZLE, 300, 1, 0.96, 1, 1, 1, 1, 0.99, 0, 1, -1},
        {"IRON SIGHTS", "Open sights in place of the stock red dot or scope: quick to raise, no magnification.", OPTIC, 0,
         1, 1.1, 1.05, 1, 1, 1, 1, 0, 1, -1},
    };
    return kDefs[std::max(0, std::min(id, COUNT - 1))];
}

// Does this attachment fit this gun? (Optics also depend on what the gun comes with.)
inline bool fits(int weapon, int id) {
    if (id <= NONE || id >= COUNT) {
        return false;
    }
    using loadout::GunStyle;
    const GunStyle st = loadout::def(weapon).style;
    const bool handgun = st == GunStyle::Pistol || st == GunStyle::Revolver || st == GunStyle::MachinePistol;
    switch (id) {
        case RED_DOT:
            return st != GunStyle::Carbine && st != GunStyle::Sniper;      // the M4 already wears one
        case HOLO:
            return !handgun && st != GunStyle::Sniper;
        case ACOG:
            return st == GunStyle::Carbine || st == GunStyle::Ak || st == GunStyle::Smg || st == GunStyle::Lmg;
        case SCOPE6:
            return st == GunStyle::Carbine || st == GunStyle::Ak || st == GunStyle::Lmg;
        case SCOPE4:
            return st == GunStyle::Carbine || st == GunStyle::Ak || st == GunStyle::Smg || st == GunStyle::Lmg;
        case SUPPRESSOR:
            return loadout::def(weapon).suppressedDb > 0;
        case MUZZLE_BRAKE:
            return st == GunStyle::Carbine || st == GunStyle::Ak || st == GunStyle::Lmg || st == GunStyle::Sniper
                    || st == GunStyle::MachinePistol;
        case BIPOD:
            return st == GunStyle::Carbine || st == GunStyle::Ak || st == GunStyle::Smg || st == GunStyle::Sniper
                    || st == GunStyle::Lmg;
        case LASER_RED:
        case LASER_GREEN:
        case LASER_IR:
            return st != GunStyle::Sniper;
        case RAIL_KIT:
            return false;   // the rails come on every gun now; the old kit is never offered or fitted
        case FLASHLIGHT:
            return true;
        case SCOPE8:
            return st == GunStyle::Sniper;
        case IRON_SIGHTS:
            return st == GunStyle::Carbine || st == GunStyle::Sniper;   // the guns that come with a red dot or a scope
        case COMPENSATOR:
            return st != GunStyle::Shotgun && st != GunStyle::Revolver && st != GunStyle::Pistol;
        case FLASH_HIDER:
            return !handgun && st != GunStyle::Shotgun;
        case VERTICAL_GRIP:
            return st == GunStyle::Carbine || st == GunStyle::Ak || st == GunStyle::Smg || st == GunStyle::Lmg;
        case ANGLED_GRIP:
            return st == GunStyle::Carbine || st == GunStyle::Ak || st == GunStyle::Smg;
        case EXTENDED_MAG:
            return st != GunStyle::Revolver && st != GunStyle::Shotgun && st != GunStyle::Lmg;
        default:
            return false;
    }
}

// Where the handguard rails run on each gun and where rail parts sit by default (model space, cm along the bore,
// as in gfx/GunModels). `partRef` is the back of a laser or flashlight at slide 0; `gripRef` the middle of a foregrip
// at slide 0. Every gun wears the rails: the top one carries the optic, the right, left and under rails of the
// handguard carry a laser and a flashlight, and the under rail also takes the foregrip.
struct RailGeom {
    double r0, r1;      // the handguard rails run from r0 to r1
    double partRef;     // laser / flashlight back at slide 0
    double gripRef;     // foregrip middle at slide 0
    double u1 = 0;      // the under rail ends here when a built-in folded bipod takes its front (0: at r1)
    double underEnd() const { return u1 > 0 ? u1 : r1; }
};

// A gun drawn from model files has its own handguard rail: gfx installs this hook (at start-up, before main) and it
// fills in that rail, so the rules place parts on it in real centimetres. Returns false for a built-in gun.
using RailHook = bool (*)(int weapon, RailGeom& out);
inline RailHook& railHook() {
    static RailHook hook = nullptr;
    return hook;
}

// The built-in gun's rail, whatever model is drawn.
inline RailGeom builtinRailGeom(int weapon) {
    using loadout::GunStyle;
    switch (loadout::def(weapon).style) {
        case GunStyle::Ak: return {23, 54, 43, 45.5};
        case GunStyle::Smg: return {15, 35, 24, 31.5};
        case GunStyle::Shotgun: return {39, 59, 48, 51.5};   // on the forend only, not over the bare barrel
        case GunStyle::Sniper: return {21, 55, 44, 45.5, 42};
        case GunStyle::Lmg: return {23, 57, 46, 47.5, 44};
        case GunStyle::Pistol:
        case GunStyle::MachinePistol: return {1.0, 12.5, 3.5, 6.0};
        case GunStyle::Revolver: return {4.0, 18.0, 6.0, 8.0};
        default: return {28, 51, 40, 43.5};   // carbine
    }
}

inline RailGeom railGeom(int weapon) {
    RailGeom g{0, 0, 0, 0};
    if (railHook() != nullptr && weapon >= 0 && weapon < loadout::WEAPON_COUNT && railHook()(weapon, g)) {
        return g;
    }
    return builtinRailGeom(weapon);
}

// The sides of the handguard. TOP is only read from old profiles (a laser could sit there once); handguard parts
// now go on the right, left or under rail.
enum Side { SIDE_RIGHT = 0, SIDE_LEFT = 1, SIDE_TOP = 2, SIDE_BOTTOM = 3 };

// The stretch of rail (cm along the bore) a part covers at a slide. Zero length for anything that is not a rail part.
struct Span {
    double z0 = 0, z1 = 0;
    bool overlaps(const Span& o) const { return z0 < o.z1 - 1e-9 && o.z0 < z1 - 1e-9; }
};
inline Span partSpan(int weapon, int id, double slide) {
    const RailGeom g = railGeom(weapon);
    if (id <= NONE || id >= COUNT) {
        return {};
    }
    const Slot slot = def(id).slot;
    if (slot == LASER) {
        return {g.partRef + slide, g.partRef + slide + 6.5};
    }
    if (slot == LIGHT) {
        return {g.partRef + slide, g.partRef + slide + 9.6};
    }
    if (slot == GRIP) {
        const double gz = g.gripRef + slide;
        if (id == BIPOD) {
            return {gz - 3.0, gz + 18.0};   // the folded legs lie along the under rail ahead of the clamp
        }
        if (id == ANGLED_GRIP) {
            return {gz - 2.0, gz + 3.6};
        }
        return {gz - 2.6, gz + 2.6};
    }
    return {};
}
// The part of a span that must sit on the rail (a bipod's legs may reach past its end).
inline Span clampSpan(int weapon, int id, double slide) {
    Span s = partSpan(weapon, id, slide);
    if (id == BIPOD) {
        s.z1 = s.z0 + 4.0;
    }
    return s;
}

// Finishes for a fitted part. Plain ones recolour it (the part's own light and dark is kept); camouflage ones paint
// blotches. Colours are 0xRRGGBB: `base`, and for camouflage the two blotch colours.
struct Skin {
    const char* name;
    bool camo;
    unsigned base, a, b;
};
inline constexpr int kSkinCount = 8;
inline const Skin& skinDef(int i) {
    static const Skin k[kSkinCount] = {
        {"AS MADE", false, 0, 0, 0},
        {"BLACK", false, 0x1c1d20, 0, 0},
        {"WOODLAND CAMO", true, 0x4f5a36, 0x2c3620, 0x7a7048},
        {"DESERT CAMO", true, 0xb39a68, 0x8a7448, 0xd2bf90},
        {"URBAN CAMO", true, 0x77797d, 0x4a4c50, 0xa4a6aa},
        {"ARCTIC CAMO", true, 0xe2e6ea, 0xa9b3bd, 0xf7f9fb},
        {"TAN", false, 0xb59b6a, 0, 0},
        {"OLIVE DRAB", false, 0x5a6240, 0, 0},
    };
    return k[std::max(0, std::min(i, kSkinCount - 1))];
}

// What is fitted to one gun: an attachment id per slot (NONE = stock), and where the rail parts sit.
struct Fit {
    int id[SLOT_COUNT] = {NONE, NONE, NONE, NONE, NONE, NONE, NONE};
    int skin[SLOT_COUNT] = {0, 0, 0, 0, 0, 0, 0};   // finish of the part in each slot (kSkins index, 0 = as made)
    double opticSlide = 0;  // cm along the top rail (any value in the travel: the part slides freely, not in notches)
    double laserSlide = 0;  // cm along the handguard
    int laserSide = SIDE_RIGHT;
    double gripSlide = 0;   // cm along the under rail
    double lightSlide = 0;  // cm along the handguard
    int lightSide = SIDE_LEFT;
    static constexpr double kSlideMin = -6, kSlideMax = 8;   // the optic's travel on the top rail
    static constexpr double kSearch = 40;                     // how far (cm) a rail part is looked for a free place
    static constexpr double kSlideEps = 0.01;                 // a drag settles to this precision (cm)

    static bool railSlot(int slot) { return slot == LASER || slot == LIGHT || slot == GRIP; }
    int sideOf(int slot) const { return slot == LASER ? laserSide : slot == LIGHT ? lightSide : SIDE_BOTTOM; }
    double slideOf(int slot) const { return slot == LASER ? laserSlide : slot == LIGHT ? lightSlide : gripSlide; }
    void setMount(int slot, int side, double slide) {
        if (slot == LASER) {
            laserSide = side;
            laserSlide = slide;
        } else if (slot == LIGHT) {
            lightSide = side;
            lightSlide = slide;
        } else if (slot == GRIP) {
            gripSlide = slide;
        }
    }
    // Two parts share a lane when they would be in each other's way: on the same rail, or on the right and left rails,
    // which look like one rail from the side (the gunsmith's view), so a laser and a light there must not be level.
    static bool sameLane(int a, int b) {
        const bool sides = (a == SIDE_RIGHT || a == SIDE_LEFT) && (b == SIDE_RIGHT || b == SIDE_LEFT);
        return a == b || sides;
    }
    // Can the part in `slot` sit on this side at this slide: on the rail, on a side it may use, and clear of the
    // other rail parts on that side? (The part must be fitted and fit the gun.)
    // `lanes`: also keep clear of parts on the other side rail that would look level with it from the side.
    bool spotFree(int weapon, int slot, int side, double slide, bool lanes = false) const {
        const int part = id[slot];
        if (!railSlot(slot) || part == NONE || !fits(weapon, part)) {
            return false;
        }
        if (slot == GRIP ? side != SIDE_BOTTOM : side != SIDE_RIGHT && side != SIDE_LEFT && side != SIDE_BOTTOM) {
            return false;
        }
        const RailGeom g = railGeom(weapon);
        const Span c = clampSpan(weapon, part, slide);
        if (c.z0 < g.r0 - 1e-9 || c.z1 > (side == SIDE_BOTTOM ? g.underEnd() : g.r1) + 1e-9) {
            return false;
        }
        const Span body = partSpan(weapon, part, slide);
        for (int other : {LASER, LIGHT, GRIP}) {
            if (other == slot || id[other] == NONE || !fits(weapon, id[other]) || (lanes ? !sameLane(sideOf(other), side) : sideOf(other) != side)) {
                continue;
            }
            if (body.overlaps(partSpan(weapon, id[other], slideOf(other)))) {
                return false;
            }
        }
        return true;
    }
    // Put the part in `slot` on one rail, as near its present slide as there is room (or the default place when it
    // is new to that rail). False, and nothing moved, when that rail is full.
    bool place(int weapon, int slot, int side) {
        const double from = sideOf(slot) == side ? slideOf(slot) : 0;
        for (bool lanes : {true, false}) {   // clear of the other side rail first, then (if that is full) only of its own
            for (double d = 0; d <= kSearch; d += 0.5) {
                for (double s : {from + d, from - d}) {
                    if (spotFree(weapon, slot, side, s, lanes)) {
                        setMount(slot, side, s);
                        return true;
                    }
                }
            }
        }
        return false;
    }
    // Wherever there is room: its present rail first, then the others (a laser prefers the right, a light the left).
    bool placeAnywhere(int weapon, int slot) {
        if (slot == GRIP) {
            return placeOn(weapon, slot, SIDE_BOTTOM, true) || placeOn(weapon, slot, SIDE_BOTTOM, false);
        }
        // The side rails first (the present one, then the other), clear of the other side's parts and then not; the
        // under rail last, because that is where the foregrip lives.
        const int cur = sideOf(slot);
        const int first = cur == SIDE_LEFT || cur == SIDE_RIGHT ? cur : slot == LIGHT ? SIDE_LEFT : SIDE_RIGHT;
        const int second = first == SIDE_LEFT ? SIDE_RIGHT : SIDE_LEFT;
        if (cur == SIDE_BOTTOM && (placeOn(weapon, slot, SIDE_BOTTOM, true) || placeOn(weapon, slot, SIDE_BOTTOM, false))) {
            return true;
        }
        if (placeOn(weapon, slot, first, true) || placeOn(weapon, slot, second, true)) {
            return true;
        }
        // No room beside the other side-rail part where it is: slide that one along to make room.
        const int other = slot == LASER ? LIGHT : LASER;
        if (id[other] != NONE && fits(weapon, id[other]) && (sideOf(other) == SIDE_LEFT || sideOf(other) == SIDE_RIGHT)) {
            for (double d = 0.5; d <= kSearch; d += 0.5) {
                for (double s : {slideOf(other) + d, slideOf(other) - d}) {
                    Fit trial = *this;
                    trial.setMount(other, sideOf(other), s);
                    if (trial.spotFree(weapon, other, sideOf(other), s, true)
                        && (trial.placeOn(weapon, slot, first, true) || trial.placeOn(weapon, slot, second, true))) {
                        *this = trial;
                        return true;
                    }
                }
            }
        }
        if (placeOn(weapon, slot, first, false) || placeOn(weapon, slot, second, false)) {
            return true;
        }
        return placeOn(weapon, slot, SIDE_BOTTOM, true) || placeOn(weapon, slot, SIDE_BOTTOM, false);
    }
    bool placeOn(int weapon, int slot, int side, bool lanes) {
        const double from = sideOf(slot) == side ? slideOf(slot) : 0;
        for (double d = 0; d <= kSearch; d += 0.5) {
            for (double s : {from + d, from - d}) {
                if (spotFree(weapon, slot, side, s, lanes)) {
                    setMount(slot, side, s);
                    return true;
                }
            }
        }
        return false;
    }
    // Slide a rail part toward `want` (cm, any fraction), stopping exactly where the rail ends or another part is in
    // the way: the free stretch is walked in coarse steps, then the edge is found to kSlideEps.
    // Only parts on the same rail are in the way. (Treating the right and left rails as one lane here, as placing a
    // new part does, packed a laser and a light end to end across the two side rails, so neither could be dragged
    // at all: the gunsmith's "cannot slide" bug.)
    void slideTo(int weapon, int slot, double want) {
        double s = slideOf(slot);
        const int side = sideOf(slot);
        if (!spotFree(weapon, slot, side, s)) {
            return;
        }
        const bool lanes = false;
        const double dir = want > s ? 1.0 : -1.0;
        double step = 0.5;
        while (std::fabs(want - s) > 1e-9) {
            const double next = dir > 0 ? std::min(want, s + step) : std::max(want, s - step);
            if (spotFree(weapon, slot, side, next, lanes)) {
                s = next;
            } else if (step > kSlideEps) {
                step *= 0.5;   // blocked inside this step: close in on the edge
            } else {
                break;
            }
        }
        setMount(slot, side, s);
    }
    // Make the mounts valid for this gun: the optic within its travel, every rail part on the rail and clear of
    // the others (moved to the nearest free place, or taken off if the rails are full), parts that are off back
    // at their default places. The old rail-kit slot is emptied: the rails are part of every gun now.
    void clampMounts(int weapon) {
        opticSlide = std::max(kSlideMin, std::min(kSlideMax, opticSlide));
        id[RAIL] = NONE;
        laserSide = std::max(0, std::min(3, laserSide));
        lightSide = std::max(0, std::min(3, lightSide));
        // A wild saved slide is brought near the rail first, so the search for a free place can reach it.
        for (double* sl : {&laserSlide, &lightSlide, &gripSlide}) {
            *sl = std::max(-kSearch / 2, std::min(kSearch / 2, *sl));
        }
        const int order[3] = {GRIP, LASER, LIGHT};
        int held[3];
        for (int k = 0; k < 3; k++) {
            held[k] = id[order[k]];
            id[order[k]] = NONE;
        }
        for (int k = 0; k < 3; k++) {
            const int slot = order[k];
            id[slot] = held[k];
            if (held[k] == NONE || !fits(weapon, held[k])) {
                if (held[k] == NONE) {
                    setMount(slot, slot == LIGHT ? SIDE_LEFT : SIDE_RIGHT, 0);
                }
                continue;
            }
            int side = sideOf(slot);
            if (side == SIDE_TOP) {
                side = SIDE_RIGHT;
            }
            // Clear of the parts on its own rail is enough to stay put: a part dragged level with one on the other
            // side rail keeps the place it was dragged to (on the next load and after any other change too).
            if (spotFree(weapon, slot, side, slideOf(slot))) {
                setMount(slot, side, slideOf(slot));
            } else if (!placeAnywhere(weapon, slot)) {
                clearPart(slot);
            }
        }
    }
    // A part taken off forgets where it sat, so it goes back on at the default place.
    void clearPart(int slot) {
        id[slot] = NONE;
        skin[slot] = 0;
        if (slot == OPTIC) {
            opticSlide = 0;
        } else if (slot == LASER) {
            laserSlide = 0;
            laserSide = SIDE_RIGHT;
        } else if (slot == LIGHT) {
            lightSlide = 0;
            lightSide = SIDE_LEFT;
        } else if (slot == GRIP) {
            gripSlide = 0;
        }
    }
    int& operator[](int slot) { return id[slot]; }
    int operator[](int slot) const { return id[slot]; }
};

// Is a suppressor fitted to this gun (and can the gun take one)?
inline bool suppressorFitted(int weapon, const Fit& fit) {
    return fit[MUZZLE] == SUPPRESSOR && fits(weapon, SUPPRESSOR);
}

// The gun as it handles with these attachments.
inline loadout::WeaponDef effective(int weapon, const Fit& fit) {
    loadout::WeaponDef w = loadout::def(weapon);
    w.scoped = w.style == loadout::GunStyle::Sniper;
    for (int slot = 0; slot < SLOT_COUNT; slot++) {
        const int id = fit[slot];
        if (id == NONE || !fits(weapon, id) || def(id).slot != slot) {
            continue;
        }
        const Def& a = def(id);
        w.adsFov = std::max(0.05, w.adsFov * a.adsFov);
        w.adsSpeed *= a.adsSpeed;
        w.spread *= a.spread;
        w.recoil *= a.recoil;
        w.recoilPitch *= a.recoil;
        w.reloadTime *= a.reload;
        w.magSize = std::max(1, static_cast<int>(std::lround(w.magSize * a.mag)));
        w.moveSpeed *= a.move;
        w.noiseDb += a.noiseDb;
        w.firingVis = std::min(w.firingVis, a.firingVis);
        w.hipSpread *= a.hipSpread;
        if (a.laser == 4) {
            w.light = true;
        } else if (a.laser > 0) {
            w.laser = a.laser;
        }
        if (a.scopeStyle >= 0) {
            w.scoped = true;
            w.scopeStyle = a.scopeStyle;
        }
    }
    // Where the parts sit on their rails matters a little. An optic slid forward is further from the eye (a narrower
    // view, a slower sight picture), and one slid either way from where the eye lines up is slower to find. A foregrip
    // further forward gives more leverage on recoil but is slower to bring round, and a laser or light out at the
    // front adds weight at the end of the gun.
    auto usable = [&](int slot) { return fit[slot] != NONE && fits(weapon, fit[slot]) && def(fit[slot]).slot == slot; };
    if (usable(OPTIC) && fit[OPTIC] == IRON_SIGHTS) {
        // Open sights on the sniper rifle: no scope to look through, and the view of an ordinary rifle.
        if (w.style == loadout::GunStyle::Sniper) {
            w.scoped = false;
            w.adsFov = std::max(w.adsFov, cfg::kPi / 3.2);
        }
    } else if (usable(OPTIC)) {
        const double o = std::max(Fit::kSlideMin, std::min(Fit::kSlideMax, fit.opticSlide));
        w.adsFov = std::max(0.05, w.adsFov * (1.0 + bal::OPTIC_RELIEF_FOV_PER_CM * o));
        w.adsSpeed /= 1.0 + bal::OPTIC_ALIGN_SLOW_PER_CM * std::fabs(o);
    }
    if (usable(GRIP)) {
        const double g = std::max(-bal::MOUNT_EFFECT_REACH, std::min(bal::MOUNT_EFFECT_REACH, fit.gripSlide));
        w.recoil *= 1.0 - bal::GRIP_RECOIL_PER_CM * g;
        w.recoilPitch *= 1.0 - bal::GRIP_RECOIL_PER_CM * g;
        w.adsSpeed *= 1.0 - bal::GRIP_ADS_SLOW_PER_CM * g;
    }
    for (int slot : {LASER, LIGHT}) {
        if (usable(slot)) {
            const double z = std::max(-bal::MOUNT_EFFECT_REACH, std::min(bal::MOUNT_EFFECT_REACH, fit.slideOf(slot)));
            w.adsSpeed *= 1.0 - bal::FRONT_MASS_ADS_PER_CM * z;
        }
    }
    return w;
}

} // namespace attach
