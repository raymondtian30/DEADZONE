#pragma once

#include <string>

#include "core/Attachments.h"
#include "core/Cosmetics.h"

// Everything that persists between sessions: money and what the player
// owns and wears. Stored as a tiny text file.
struct Profile {
    int money = 0;
    int xp = 0;                   // experience: every point scored adds to it (never below zero)
    int uniform = 0;
    int helmet = 0;
    int nvg = 0;                  // equipped night vision (0 = none)
    // Appearance (all free): see core/Cosmetics.h
    int skin = 0;                 // skin tone
    int face = 0;                 // balaclava, scarf, sunglasses, face paint
    int vestStyle = 0;            // plate carrier colour (0 follows the uniform)
    int gloves = 0;               // glove colour (shown on your hands in first person)
    int pack = 0;                 // backpack style
    unsigned helmetsOwned = 1u;   // bit per helmet; the issue helmet is always owned
    unsigned nvgOwned = 1u;       // bit per nvg; "none" is always owned

    unsigned attOwned = 0;        // bit per attachment id (bought once, fits any gun it suits)
    attach::Fit fit[loadout::WEAPON_COUNT];   // what each gun is wearing (the suppressor is a muzzle part)
    loadout::Loadout kit;                     // the last loadout built: guns, utilities, backpack and its contents

    bool ownsAttachment(int id) const {
        return id == attach::IRON_SIGHTS || (id > 0 && id < attach::COUNT && ((attOwned >> id) & 1u));   // the open sights are free
    }
    // Buy (if affordable and not yet owned) and fit to the gun, replacing what was in that slot.
    // Fitting what is already fitted takes it off again. Returns false when the money is not there
    // or the part does not fit, or there is no room for it on the rails.
    bool buyOrFit(int weapon, int id);
    bool noRoom = false;    // set by buyOrFit: the laser, light or grip found no free place on the rails (not saved)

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
