#pragma once

#include <string>

#include "core/Cosmetics.h"

// Everything that persists between sessions: money and what the player
// owns and wears. Stored as a tiny text file.
struct Profile {
    int money = 0;
    int uniform = 0;
    int helmet = 0;
    int nvg = 0;                  // equipped night vision (0 = none)
    unsigned helmetsOwned = 1u;   // bit per helmet; the issue helmet is always owned
    unsigned nvgOwned = 1u;       // bit per nvg; "none" is always owned

    bool ownsHelmet(int i) const { return (helmetsOwned >> i) & 1u; }
    bool ownsNvg(int i) const { return (nvgOwned >> i) & 1u; }
    double armor() const { return cosmetics::helmet(helmet).armor; }

    // Buy (if affordable and not yet owned) and equip. Returns false when
    // the money is not there.
    bool buyOrEquipHelmet(int i);
    bool buyOrEquipNvg(int i);

    // Empty path = no persistence (tests).
    bool load(const std::string& path);
    bool save(const std::string& path) const;
};

// ~/.fpsgame_profile.txt (falls back to the working directory).
std::string defaultProfilePath();
