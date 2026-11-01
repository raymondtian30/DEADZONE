#pragma once

#include <algorithm>
#include <cmath>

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
    RAIL_KIT,                               // rails round the handguard: lets you slide optics and lasers about
    FLASHLIGHT,                             // a white light in its own slot (toggled with the laser key)
    SUPPRESSOR,                             // muzzle slot: quiet shots, softer flash, a little less punch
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
        case FLASHLIGHT:
            return true;
        case SCOPE8:
            return st == GunStyle::Sniper;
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

// What is fitted to one gun: an attachment id per slot (NONE = stock).
struct Fit {
    int id[SLOT_COUNT] = {NONE, NONE, NONE, NONE, NONE, NONE, NONE};
    // Where the optic and the laser sit on the rails (only with a rail kit fitted).
    int opticSlide = 0;     // cm along the top rail
    int laserSlide = 0;     // cm along the handguard
    int laserSide = 0;      // 0 right, 1 left, 2 top, 3 bottom
    int gripSlide = 0;      // cm along the handguard
    static constexpr int kSlideMin = -6, kSlideMax = 8;
    bool hasRails() const { return id[RAIL] == RAIL_KIT; }
    // Without rails everything sits where the gun puts it.
    void clampMounts() {
        if (!hasRails()) {
            opticSlide = laserSlide = laserSide = gripSlide = 0;
            return;
        }
        opticSlide = std::max(kSlideMin, std::min(kSlideMax, opticSlide));
        laserSlide = std::max(kSlideMin - 4, std::min(kSlideMax, laserSlide));
        laserSide = std::max(0, std::min(3, laserSide));
        gripSlide = std::max(kSlideMin, std::min(kSlideMax, gripSlide));
    }
    // Taking the rail kit off: a part that only sat where it does because of the rails (slid along them, or on
    // another side than the gun's own mount) comes off with it rather than snapping to a position it never had.
    // Returns how many parts came off.
    // A part taken off forgets where it sat, so it goes back on at the gun's own mount.
    void clearPart(int slot) {
        id[slot] = NONE;
        if (slot == OPTIC) {
            opticSlide = 0;
        } else if (slot == LASER) {
            laserSlide = laserSide = 0;
        } else if (slot == GRIP) {
            gripSlide = 0;
        }
    }
    int releaseRailParts() {
        if (hasRails()) {
            return 0;
        }
        int off = 0;
        if (opticSlide != 0 && id[OPTIC] != NONE) {
            id[OPTIC] = NONE;
            off++;
        }
        if ((laserSlide != 0 || laserSide != 0) && id[LASER] != NONE) {
            id[LASER] = NONE;
            off++;
        }
        if (gripSlide != 0 && id[GRIP] != NONE) {
            id[GRIP] = NONE;
            off++;
        }
        clampMounts();
        return off;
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
    return w;
}

} // namespace attach
