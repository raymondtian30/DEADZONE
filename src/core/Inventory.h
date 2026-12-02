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

enum Calibre { C_556 = 0, C_545, C_9MM, C_357, C_12G, C_308, C_762X39, C_46X30, C_45ACP, C_57X28, C_762X54R, C_338, C_50BMG, C_50AE, CALIBRE_COUNT };   // new ones on the end

inline int calibreOf(int weaponId) {
    if (loadout::traits(weaponId).calibre >= 0) {
        return loadout::traits(weaponId).calibre;
    }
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
    static const char* const n[CALIBRE_COUNT] = {"5.56", "5.45", "9MM", ".357", "12GA", ".308", "7.62X39", "4.6X30", ".45", "5.7X28", "7.62X54R", ".338", ".50 BMG", ".50 AE"};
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

// One thing dropped out of the bag: what it was, so the world can lay it on the floor and the player can take it back.
struct Drop {
    int kind = 0;    // a Kind: Mag, Box, Medkit or Util (a belt item is dropped as a Util)
    int gun = 0;     // Mag / Box: the weapon id the ammo is for
    int rounds = 0;  // Mag / Box: rounds in it
    int util = 0;    // Util: loadout::UtilType
};

struct Bag {
    std::vector<Drop> dropped;   // filled by dropItem(); the Game takes these into the world (setBackpackBag)
    Stock s[2];
    int medkits = 0;
    int backpack = pack::SMALL;
    // Utilities: the ones carried in the bag by type, and the three on the belt (a type each, -1 when empty).
    int util[loadout::UTIL_COUNT] = {0, 0, 0, 0, 0};
    int equipped[bal::UTIL_EQUIP_SLOTS] = {-1, -1, -1};
};

inline int utilInBag(const Bag& b) {
    int n = 0;
    for (int u : b.util) n += u;
    return n;
}
// The type of the i-th utility in the bag (grenades first, then flashbangs, then decoys).
inline int utilTypeAt(const Bag& b, int i) {
    for (int t = 0; t < loadout::UTIL_COUNT; t++) {
        if (i < b.util[t]) return t;
        i -= b.util[t];
    }
    return -1;
}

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

enum class Kind { Mag, Box, Medkit, Util, Equip };   // Util: idx is the item's place in the bag; Equip: idx is the belt slot
struct Ref {
    Kind kind = Kind::Mag;
    int slot = 0;   // which gun (0 primary, 1 secondary); unused for a medkit
    int idx = 0;    // which magazine / box
};

inline bool valid(const Bag& b, const Ref& r) {
    if (r.kind == Kind::Util) return r.idx >= 0 && r.idx < utilInBag(b);
    if (r.kind == Kind::Equip) return r.idx >= 0 && r.idx < bal::UTIL_EQUIP_SLOTS && b.equipped[r.idx] >= 0;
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
    Drop d;
    d.kind = static_cast<int>(r.kind == Kind::Equip ? Kind::Util : r.kind);
    if (r.kind == Kind::Util) {
        d.util = utilTypeAt(b, r.idx);
        b.util[d.util]--;
        b.dropped.push_back(d);
        return true;
    }
    if (r.kind == Kind::Equip) {
        d.util = b.equipped[r.idx];
        b.equipped[r.idx] = -1;
        b.dropped.push_back(d);
        return true;
    }
    if (r.kind == Kind::Medkit) {
        b.medkits--;
        b.dropped.push_back(d);
        return true;
    }
    Stock& st = b.s[r.slot];
    d.gun = st.gun;
    if (r.kind == Kind::Mag) {
        d.rounds = st.mags[static_cast<size_t>(r.idx)];
        st.mags.erase(st.mags.begin() + r.idx);
    } else {
        d.rounds = st.boxContent(r.idx);
        st.loose -= d.rounds;
        st.fixBoxes();
    }
    b.dropped.push_back(d);
    return true;
}

// Which gun slot an item of weapon `gun`'s ammo goes to: the slot holding that gun, else one of the same calibre; -1 for none.
inline int ammoSlotFor(const Bag& b, int gun) {
    for (int i = 0; i < 2; i++) {
        if (b.s[i].gun == gun) return i;
    }
    for (int i = 0; i < 2; i++) {
        if (calibreOf(b.s[i].gun) == calibreOf(gun)) return i;
    }
    return -1;
}

// Puts a dropped item back in the bag. False (nothing changes) when no gun here takes that ammo, or the bag already
// holds bal::MAX_MAGS magazines, bal::MAX_MEDKITS medkits or bal::MAX_UTILS of that utility.
inline bool pickUp(Bag& b, const Drop& d) {
    const Kind k = static_cast<Kind>(d.kind);
    if (k == Kind::Medkit) {
        if (b.medkits >= bal::MAX_MEDKITS) return false;
        b.medkits++;
        return true;
    }
    if (k == Kind::Util) {
        if (d.util < 0 || d.util >= loadout::UTIL_COUNT) return false;
        if (b.util[d.util] >= bal::MAX_UTILS) return false;
        b.util[d.util]++;
        return true;
    }
    const int slot = ammoSlotFor(b, d.gun);
    if (slot < 0) return false;
    Stock& st = b.s[slot];
    if (k == Kind::Mag) {
        if (static_cast<int>(st.mags.size()) >= bal::MAX_MAGS) return false;
        st.mags.push_back(std::max(0, std::min(st.magSize, d.rounds)));
        return true;
    }
    if (k == Kind::Box) {
        st.loose += d.rounds;
        st.fixBoxes();
        return true;
    }
    return false;
}

// Puts a utility from the bag on belt slot `slot` (whatever was there goes back in the bag).
inline bool equipUtil(Bag& b, const Ref& item, int slot) {
    if (item.kind != Kind::Util || !valid(b, item) || slot < 0 || slot >= bal::UTIL_EQUIP_SLOTS) return false;
    const int type = utilTypeAt(b, item.idx);
    const int old = b.equipped[slot];
    b.util[type]--;
    if (old >= 0) b.util[old]++;
    b.equipped[slot] = type;
    return true;
}
// Shift-click: a utility from the bag goes onto the first empty belt slot. Returns that slot, or -1 (nothing moves)
// when the belt is full or the item is not a utility in the bag.
inline int quickEquipUtil(Bag& b, const Ref& item) {
    if (item.kind != Kind::Util || !valid(b, item)) return -1;
    for (int slot = 0; slot < bal::UTIL_EQUIP_SLOTS; slot++) {
        if (b.equipped[slot] < 0) {
            return equipUtil(b, item, slot) ? slot : -1;
        }
    }
    return -1;
}
// Takes the utility on a belt slot off the belt, into the bag.
inline bool unequipUtil(Bag& b, int slot) {
    if (slot < 0 || slot >= bal::UTIL_EQUIP_SLOTS || b.equipped[slot] < 0) return false;
    b.util[b.equipped[slot]]++;
    b.equipped[slot] = -1;
    return true;
}
// Swaps two belt slots.
inline bool swapEquip(Bag& b, int a, int c) {
    if (a < 0 || c < 0 || a >= bal::UTIL_EQUIP_SLOTS || c >= bal::UTIL_EQUIP_SLOTS || a == c) return false;
    std::swap(b.equipped[a], b.equipped[c]);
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
