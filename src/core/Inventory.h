#pragma once

#include <algorithm>
#include <vector>

#include "core/Balance.h"
#include "core/Pack.h"
#include "core/Weapons.h"

// The backpack screen's rules: what is in the bag, which ammo box can fill which magazine, and what
// dropping an item does to the carried weight. Pure data and functions (no raylib, no Game), so the
// drag / load / drop behaviour is testable headlessly. The Game converts to and from its Player fields.
namespace inv {

enum Calibre { C_556 = 0, C_545, C_9MM, C_357, C_12G, C_308, CALIBRE_COUNT };

inline int calibreOf(int weaponId) {
    switch (loadout::def(weaponId).style) {
        case loadout::GunStyle::Carbine: return C_556;
        case loadout::GunStyle::Lmg: return C_556;
        case loadout::GunStyle::Ak: return C_545;
        case loadout::GunStyle::Smg: return C_9MM;
        case loadout::GunStyle::Pistol: return C_9MM;
        case loadout::GunStyle::MachinePistol: return C_9MM;
        case loadout::GunStyle::Revolver: return C_357;
        case loadout::GunStyle::Shotgun: return C_12G;
        case loadout::GunStyle::Sniper: return C_308;
    }
    return C_556;
}
inline const char* calibreName(int c) {
    static const char* const n[CALIBRE_COUNT] = {"5.56", "5.45", "9MM", ".357", "12GA", ".308"};
    return n[std::max(0, std::min(c, CALIBRE_COUNT - 1))];
}

// Spare magazines, loose rounds and ammo boxes for one gun.
struct Stock {
    int gun = 0;
    int magSize = 30;
    std::vector<int> mags;   // rounds in each spare magazine
    int loose = 0;           // rounds in the ammo boxes
    int boxes = 0;

    int perBox() const { return pack::boxRounds(magSize); }
    int reserve() const {
        int n = 0;
        for (int m : mags) n += m;
        return n;
    }
    // Rounds in box i: boxes fill one after another, so the last may be part-empty.
    int boxContent(int i) const {
        if (i < 0 || i >= boxes) return 0;
        return std::max(0, std::min(perBox(), loose - i * perBox()));
    }
    void fixBoxes() { boxes = loose <= 0 ? 0 : (loose + perBox() - 1) / perBox(); }
};

struct Bag {
    Stock s[2];
    int medkits = 0;
    int backpack = pack::SMALL;
};

// Spare magazines are filled one after another (full ones first), the way reloading uses them.
inline Stock makeStock(int gun, int magSize, int reserve, int magsHeld, int loose, int boxes) {
    Stock st;
    st.gun = gun;
    st.magSize = std::max(1, magSize);
    for (int i = 0; i < magsHeld; i++) {
        const int n = std::max(0, std::min(st.magSize, reserve));
        st.mags.push_back(n);
        reserve -= n;
    }
    st.loose = std::max(0, loose);
    st.boxes = std::max(0, boxes);
    st.fixBoxes();
    return st;
}

inline double weightKg(const Bag& b) {
    int magsHeld[2], rounds[2], boxes[2];
    for (int i = 0; i < 2; i++) {
        magsHeld[i] = static_cast<int>(b.s[i].mags.size());
        rounds[i] = b.s[i].reserve() + b.s[i].loose;
        boxes[i] = b.s[i].boxes;
    }
    return pack::weightKg(b.backpack, b.medkits, magsHeld, rounds, boxes);
}

enum class Kind { Mag, Box, Medkit };
struct Ref {
    Kind kind = Kind::Mag;
    int slot = 0;   // which gun (0 primary, 1 secondary); unused for a medkit
    int idx = 0;    // which magazine / box
};

inline bool valid(const Bag& b, const Ref& r) {
    if (r.kind == Kind::Medkit) return b.medkits > 0 && r.idx >= 0 && r.idx < b.medkits;
    if (r.slot < 0 || r.slot > 1) return false;
    const Stock& st = b.s[r.slot];
    return r.idx >= 0 && r.idx < (r.kind == Kind::Mag ? static_cast<int>(st.mags.size()) : st.boxes);
}

// Rounds a drag of `box` onto `mag` would move: 0 unless the calibres match and the box has rounds
// and the magazine has room.
inline int loadable(const Bag& b, const Ref& box, const Ref& mag) {
    if (box.kind != Kind::Box || mag.kind != Kind::Mag || !valid(b, box) || !valid(b, mag)) return 0;
    const Stock& from = b.s[box.slot];
    const Stock& to = b.s[mag.slot];
    if (calibreOf(from.gun) != calibreOf(to.gun)) return 0;
    const int room = to.magSize - to.mags[mag.idx];
    return std::max(0, std::min(room, from.boxContent(box.idx)));
}

// Moves the rounds. Returns how many moved.
inline int loadMag(Bag& b, const Ref& box, const Ref& mag) {
    const int n = loadable(b, box, mag);
    if (n <= 0) return 0;
    Stock& from = b.s[box.slot];
    from.loose -= n;
    b.s[mag.slot].mags[mag.idx] += n;
    from.fixBoxes();
    return n;
}

// Takes the item out of the bag for good (a magazine goes with its rounds, a box with what is in it).
inline bool dropItem(Bag& b, const Ref& r) {
    if (!valid(b, r)) return false;
    if (r.kind == Kind::Medkit) {
        b.medkits--;
        return true;
    }
    Stock& st = b.s[r.slot];
    if (r.kind == Kind::Mag) {
        st.mags.erase(st.mags.begin() + r.idx);
    } else {
        st.loose -= st.boxContent(r.idx);
        st.fixBoxes();
    }
    return true;
}

// Kilograms shed by dropping an item (what the screen shows next to the drop zone).
inline double dropSavesKg(const Bag& b, const Ref& r) {
    if (!valid(b, r)) return 0;
    Bag after = b;
    dropItem(after, r);
    return weightKg(b) - weightKg(after);
}

} // namespace inv
