#pragma once

#include <cstdint>
#include <string>
#include <map>
#include <utility>

#include "core/Attachments.h"
#include "core/Cosmetics.h"
#include "core/Progression.h"

// A map's record at one difficulty (#101): how often it was won, the best grade, and the optional targets met
// (extracted with no raid alarm, at night, in a storm). The best time is Profile::bestSeconds.
struct MapRecord {
    int wins = 0;
    int bestGrade = prog::GRADE_COUNT;   // GRADE_COUNT: never won
    bool ghost = false, night = false, storm = false;
};
// What recordWin changed, for the debrief.
struct MapResult {
    bool firstClear = false;   // the first win on this map at this difficulty
    bool newBestTime = false, newBestGrade = false;   // a record there was beaten
};

// Everything that persists between sessions: money and what the player
// owns and wears. Stored as a tiny text file.
struct Profile {
    std::map<std::pair<std::string, int>, int> bestSeconds;
    std::map<std::pair<std::string, int>, MapRecord> mapRecords;   // keyed like bestSeconds: map name, difficulty
    // A mission won on `map` at difficulty `level`: updates bestSeconds and mapRecords.
    MapResult recordWin(const std::string& map, int level, int seconds, int grade, bool ghost, bool night, bool storm);
    int money = 0;
    int xp = 0;                   // experience: every point scored adds to it (never below zero)
    uint32_t hintsSeen = 0;       // first-run tips already shown, a bit per hints::Hint (#94)
    // Forget the tips already shown, so they come back in the next mission (#876: REPLAY TIPS).
    void replayTips() { hintsSeen = 0; }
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

    uint64_t attOwned = 0;        // bit per attachment id (bought once, fits any gun it suits)
    uint16_t skinsOwned[attach::COUNT] = {};   // per attachment type: bit per finish (attach::skinDef) bought for it
    attach::Fit fit[loadout::WEAPON_COUNT];   // what each gun is wearing (the suppressor is a muzzle part)
    loadout::Loadout kit;                     // the last loadout built: guns, utilities, backpack and its contents

    // ---- ranks and unlocks (core/Progression.h) ----
    // granted[kind]: bit per item kept from before ranks existed (a saved kit or look above the rank it now needs).
    uint64_t granted[prog::KIND_COUNT] = {};
    // Whether rank locks apply. Not saved: the game launcher turns them on for real play (GameOptions::locks);
    // --unlock-all, screenshot runs and tests leave everything open.
    bool locks = false;

    int rank() const { return prog::rankForXp(xp); }
    // May this item be chosen (or bought, if it costs money)? Owned gear stays usable whatever the rank.
    bool unlocked(int kind, int id) const;
    // Swap anything locked in a loadout for the starter of its slot (or none, for a utility).
    void sanitizeKit(loadout::Loadout& k) const;
    // Take off any locked look (and any locked helmet or night vision that is not owned).
    void sanitizeLooks();

    bool ownsAttachment(int id) const {
        return id == attach::IRON_SIGHTS || (id > 0 && id < attach::COUNT && ((attOwned >> id) & 1u));   // the open sights are free
    }
    // A finish for one attachment type: "as made" is free; the others cost bal::SKIN_PRICE each, once.
    bool ownsSkin(int id, int skin) const {
        return skin == 0 || (id > 0 && id < attach::COUNT && skin > 0 && skin < attach::kSkinCount && ((skinsOwned[id] >> skin) & 1u));
    }
    bool buySkin(int id, int skin);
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

    // The format this build writes (#519). fileVersion is what the last load read: 0 for a file from before the
    // version line, above kVersion for one written by a newer build (keys it does not know are skipped, so it must
    // not be written back over: that would drop them).
    static constexpr int kVersion = 2;   // 1: version line only; 2: plus a checksum footer
    int fileVersion = 0;
    bool fromNewerBuild() const { return fileVersion > kVersion; }

    // Empty path = no persistence (tests).
    bool load(const std::string& path);
    bool save(const std::string& path) const;
};

// ~/.fpsgame_profile.txt (falls back to the working directory).
std::string defaultProfilePath();
