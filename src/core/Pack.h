#pragma once

#include <algorithm>
#include <cmath>

#include "core/Balance.h"
#include "core/Weapons.h"

// Backpack capacity and carry weight. Pure functions of a Loadout (or of what is left mid-mission),
// so they are shared by the loadout screen, the game and the tests.
namespace pack {

enum Type { NONE = 0, SMALL, LARGE, COUNT };

inline const char* name(int t) {
    static const char* const n[COUNT] = {"NO PACK", "SMALL PACK", "LARGE PACK"};
    return n[std::max(0, std::min(t, COUNT - 1))];
}
inline int capacity(int t) {
    return t <= NONE ? bal::PACK_SLOTS_NONE : t == SMALL ? bal::PACK_SLOTS_SMALL : bal::PACK_SLOTS_LARGE;
}
inline double emptyKg(int t) {
    return t <= NONE ? 0.0 : t == SMALL ? bal::PACK_KG_SMALL : bal::PACK_KG_LARGE;
}

// Room one magazine takes: bigger magazines take more.
inline int magSlots(int magSize) {
    return magSize <= 20 ? 2 : magSize <= 45 ? 3 : 5;
}
// Room one ammo box takes: BOX_MAGS magazines of rounds in less space than the magazines themselves.
inline int boxSlots(int magSize) {
    return static_cast<int>(std::ceil(magSlots(magSize) * bal::BOX_MAGS * bal::BOX_SPACE));
}
inline int boxRounds(int magSize) {
    return magSize * bal::BOX_MAGS;
}

inline int slotsUsed(const loadout::Loadout& k) {
    int used = k.medkits * bal::MEDKIT_SLOTS;
    int utilTotal = 0;
    for (int n : k.utils) {
        utilTotal += n;
    }
    used += std::max(0, utilTotal - bal::UTIL_EQUIP_SLOTS);   // the first three are on the belt
    const int guns[2] = {k.primary, k.secondary};
    for (int s = 0; s < 2; s++) {
        const int ms = loadout::def(guns[s]).magSize;
        used += k.mags[s] * magSlots(ms) + k.boxes[s] * boxSlots(ms);
    }
    return used;
}
inline int slotsFree(const loadout::Loadout& k) {
    return capacity(k.backpack) - slotsUsed(k);
}
inline bool fits(const loadout::Loadout& k) {
    return slotsFree(k) >= 0;
}

enum class UtilityAdd { Available, AtLimit, PackFull };

inline UtilityAdd utilityAdd(loadout::Loadout kit, int type) {
    if (kit.utils[type] >= bal::MAX_UTILS) return UtilityAdd::AtLimit;
    ++kit.utils[type];
    return fits(kit) ? UtilityAdd::Available : UtilityAdd::PackFull;
}

inline int utilTotal(const loadout::Loadout& k) {
    int n = 0;
    for (int u : k.utils) n += u;
    return n;
}

inline bool sameKit(const loadout::Loadout& a, const loadout::Loadout& b) {
    return a.primary == b.primary && a.secondary == b.secondary && a.utils[0] == b.utils[0] && a.utils[1] == b.utils[1]
        && a.utils[2] == b.utils[2] && a.utils[3] == b.utils[3] && a.utils[4] == b.utils[4] && a.melee == b.melee && a.medkits == b.medkits && a.backpack == b.backpack && a.mags[0] == b.mags[0]
        && a.mags[1] == b.mags[1] && a.boxes[0] == b.boxes[0] && a.boxes[1] == b.boxes[1];
}

// Clamps every count into range, then drops things until the kit fits the pack: boxes first, then
// secondary magazines, primary magazines, medkits (so the guns keep their loaded magazines).
inline void sanitize(loadout::Loadout& k) {
    k.backpack = std::max(0, std::min(COUNT - 1, k.backpack));
    k.medkits = std::max(0, std::min(bal::MAX_MEDKITS, k.medkits));
    for (int s = 0; s < 2; s++) {
        k.mags[s] = std::max(0, std::min(bal::MAX_MAGS, k.mags[s]));
        k.boxes[s] = std::max(0, std::min(bal::MAX_BOXES, k.boxes[s]));
    }
    for (int& n : k.utils) {
        n = std::max(0, std::min(bal::MAX_UTILS, n));
    }
    int* order[] = {&k.boxes[1], &k.boxes[0], &k.mags[1], &k.mags[0], &k.medkits};
    for (int i = 0; i < 5; i++) {
        // Utilities go after the boxes, but only those in the backpack: the three on the belt take no room.
        if (i == 2) {
            for (int t = loadout::UTIL_COUNT - 1; t >= 0; t--) {
                while (k.utils[t] > 0 && !fits(k) && utilTotal(k) > bal::UTIL_EQUIP_SLOTS) {
                    k.utils[t]--;
                }
            }
        }
        while (*order[i] > 0 && !fits(k)) {
            (*order[i])--;
        }
    }
}

// Kilograms of what is carried now: the pack, medkits, magazines (rounds included), loose rounds and boxes.
// `magsHeld`/`rounds` per slot are spare magazines carried and rounds in spare + loose + boxes.
inline double weightKg(int backpack, int medkits, const int magsHeld[2], const int rounds[2], const int boxes[2]) {
    double kg = emptyKg(backpack) + medkits * bal::MEDKIT_KG;
    for (int s = 0; s < 2; s++) {
        kg += magsHeld[s] * bal::MAG_BODY_KG + boxes[s] * bal::BOX_BODY_KG + rounds[s] * bal::ROUND_KG;
    }
    return kg;
}
inline double weightKg(const loadout::Loadout& k) {
    const int guns[2] = {k.primary, k.secondary};
    int rounds[2];
    for (int s = 0; s < 2; s++) {
        const int ms = loadout::def(guns[s]).magSize;
        rounds[s] = k.mags[s] * ms + k.boxes[s] * boxRounds(ms);
    }
    return weightKg(k.backpack, k.medkits, k.mags, rounds, k.boxes);
}

// Movement multiplier for a carried weight (1 = unhindered).
inline double speedFactor(double kg, bool sprinting = false) {
    const double over = std::max(0.0, kg - bal::WEIGHT_FREE_KG);
    const double slow = over * bal::WEIGHT_SLOW_PER_KG * (sprinting ? bal::WEIGHT_SPRINT_EXTRA : 1.0);
    return std::max(bal::WEIGHT_MIN_SPEED, 1.0 - slow);
}

// Seconds a manual load of `rounds` rounds takes.
inline double loadTime(int rounds) {
    return bal::MAG_LOAD_BASE + rounds * bal::MAG_LOAD_PER_ROUND;
}

} // namespace pack
