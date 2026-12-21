#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "core/Attachments.h"
#include "core/Balance.h"
#include "core/Cosmetics.h"
#include "core/Pack.h"
#include "core/Weapons.h"

// ============================================================
// RANKS, UNLOCKS AND MISSION STATS
// ============================================================
//
// Experience (Profile::xp) sets a rank from 1 to bal::RANK_COUNT. Every piece of gear and every look has the rank
// that unlocks it. Gear that costs money still costs money: the rank lets you buy it, it does not give it.
// Platform independent: the menus, the game and the tests all ask here.

namespace prog {

// What an unlock is. The id is the index in that kind's own table (a WeaponId, an attachment id, a helmet ...).
enum Kind { GUN = 0, MELEE, UTIL, BACKPACK, ATTACH, FINISH, HELMET, NVG, UNIFORM, FACE, VEST, GLOVES, PACK_STYLE, KIND_COUNT };

inline int kindCount(int k) {
    switch (k) {
        case GUN: return loadout::WEAPON_COUNT;
        case MELEE: return loadout::MELEE_COUNT;
        case UTIL: return loadout::UTIL_COUNT;
        case BACKPACK: return pack::COUNT;
        case ATTACH: return attach::COUNT;
        case FINISH: return attach::kSkinCount;
        case HELMET: return cosmetics::kHelmetCount;
        case NVG: return cosmetics::kNvgCount;
        case UNIFORM: return cosmetics::kUniformCount;
        case FACE: return cosmetics::kFaceCount;
        case VEST: return cosmetics::kVestStyleCount;
        case GLOVES: return cosmetics::kGloveCount;
        case PACK_STYLE: return cosmetics::kPackCount;
        default: return 0;
    }
}

inline const char* rankName(int rank) {
    static const char* const n[bal::RANK_COUNT] = {
        "PRIVATE", "PRIVATE II", "PRIVATE FIRST CLASS", "LANCE CORPORAL", "CORPORAL",
        "CORPORAL II", "SERGEANT", "SERGEANT II", "STAFF SERGEANT", "STAFF SERGEANT II",
        "GUNNERY SERGEANT", "MASTER SERGEANT", "FIRST SERGEANT", "SERGEANT MAJOR", "WARRANT OFFICER",
        "CHIEF WARRANT OFFICER", "SECOND LIEUTENANT", "FIRST LIEUTENANT", "CAPTAIN", "CAPTAIN II",
        "MAJOR", "MAJOR II", "LIEUTENANT COLONEL", "COLONEL", "COLONEL II",
        "BRIGADIER GENERAL", "MAJOR GENERAL", "LIEUTENANT GENERAL", "GENERAL", "COMMANDER",
    };
    return n[std::max(1, std::min(bal::RANK_COUNT, rank)) - 1];
}

// Experience needed to reach `rank` from nothing (rank 1 needs 0).
inline int xpForRank(int rank) {
    const int r = std::max(1, std::min(bal::RANK_COUNT, rank)) - 1;   // steps taken
    return r * bal::RANK_BASE_XP + bal::RANK_STEP_XP * r * (r - 1) / 2;
}

inline int rankForXp(int xp) {
    int r = 1;
    while (r < bal::RANK_COUNT && xp >= xpForRank(r + 1)) {
        r++;
    }
    return r;
}

// 0..1 of the way from this rank to the next (1 at the top rank).
inline double rankProgress(int xp) {
    const int r = rankForXp(xp);
    if (r >= bal::RANK_COUNT) {
        return 1.0;
    }
    const int lo = xpForRank(r), hi = xpForRank(r + 1);
    return std::max(0.0, std::min(1.0, static_cast<double>(xp - lo) / (hi - lo)));
}

// The rank that unlocks item `id` of kind `k`. Out-of-range ids answer 1 (nothing to lock).
inline int requiredRank(int k, int id) {
    using namespace loadout;
    // Guns, in WeaponId order. The starter kit (rank 1): M4A1, MP5A3, Remington 870, M24 and the M9.
    static const int kGun[WEAPON_COUNT] = {
        1,  3,  1,  1,  1,  7,      // M4A1, AK-74, MP5A3, Remington 870, M24, M249
        1,  5,  2,                  // M9, S&W 686, Glock 18
        12, 18, 6,  10, 15,         // HK416, SCAR-H, G36C, AKM, AUG
        9,  4,  14, 21,             // MP7, UMP45, P90, Vector
        13, 19, 24, 26, 28,         // M110, SVD, Mk 14, AWM, M82
        8,  20, 23, 16,             // M1014, Saiga-12, PKM, RPK
        22, 17, 11,                 // Desert Eagle, Five-seveN, USP45
    };
    static_assert(WEAPON_COUNT == 30, "a new gun needs its unlock rank in prog::requiredRank");
    // A table that grows without its ranks would fill with 0 (open at once, never listed as an unlock).
    static_assert(MELEE_COUNT == 4 && UTIL_COUNT == 5 && pack::COUNT == 3 && attach::kSkinCount == 8,
                  "a new melee weapon, utility, pack or finish needs its unlock rank in prog::requiredRank");
    static_assert(cosmetics::kHelmetCount == 6 && cosmetics::kNvgCount == 3 && cosmetics::kUniformCount == 6
                          && cosmetics::kFaceCount == 5 && cosmetics::kVestStyleCount == 5 && cosmetics::kGloveCount == 4
                          && cosmetics::kPackCount == 4,
                  "a new piece of gear or look needs its unlock rank in prog::requiredRank");
    static const int kMelee[MELEE_COUNT] = {1, 9, 4, 15};             // knife, machete, crowbar, tomahawk
    static const int kUtil[UTIL_COUNT] = {1, 1, 6, 3, 10};            // frag, flashbang, decoy, smoke, breach charge
    static const int kBackpack[pack::COUNT] = {1, 1, 8};              // none, small, large
    // Attachments, in attach::Id order.
    static const int kAttach[attach::COUNT] = {
        1,                          // NONE
        1, 3, 7, 17, 23,            // RED_DOT, HOLO, ACOG, SCOPE6, SCOPE8
        1, 2,                       // COMPENSATOR, FLASH_HIDER
        1, 4,                       // VERTICAL_GRIP, ANGLED_GRIP
        6,                          // EXTENDED_MAG
        11, 5, 13, 2, 8, 20,        // SCOPE4, MUZZLE_BRAKE, BIPOD, LASER_RED, LASER_GREEN, LASER_IR
        1, 1, 10, 1, 14, 1,         // RAIL_KIT, FLASHLIGHT, SUPPRESSOR, IRON_SIGHTS, MAGNIFIER_3X, OPTIC_MOUNT
        5, 25,                      // MICRO_DOT, LPVO
        18,                         // PEQ15
        9, 12,                      // HANDSTOP, STUBBY_GRIP
        15,                         // LINEAR_COMP
        21, 16,                     // DRUM_MAG, FAST_MAG
        3, 9,                       // REFLEX, PRISM_2X
        19, 22, 14, 7, 24,          // FOLDING_GRIP, TRIPLE_BRAKE, LIGHT_XL, POLYMER_MAG, LAM
    };
    static_assert(attach::COUNT == 38, "a new attachment needs its unlock rank in prog::requiredRank");
    static const int kFinish[attach::kSkinCount] = {1, 11, 16, 21, 25, 27, 29, 30};
    static const int kHelmet[cosmetics::kHelmetCount] = {1, 5, 10, 14, 19, 24};
    static const int kNvg[cosmetics::kNvgCount] = {1, 12, 22};
    static const int kUniform[cosmetics::kUniformCount] = {1, 1, 7, 13, 20, 27};
    static const int kFace[cosmetics::kFaceCount] = {1, 1, 4, 8, 18};
    static const int kVest[cosmetics::kVestStyleCount] = {1, 1, 6, 13, 26};
    static const int kGloves[cosmetics::kGloveCount] = {1, 1, 9, 17};
    static const int kPackStyle[cosmetics::kPackCount] = {1, 29, 3, 1};   // assault, radio, low profile, no pack
    if (id < 0 || id >= kindCount(k)) {
        return 1;
    }
    switch (k) {
        case GUN: return kGun[id];
        case MELEE: return kMelee[id];
        case UTIL: return kUtil[id];
        case BACKPACK: return kBackpack[id];
        case ATTACH: return kAttach[id];
        case FINISH: return kFinish[id];
        case HELMET: return kHelmet[id];
        case NVG: return kNvg[id];
        case UNIFORM: return kUniform[id];
        case FACE: return kFace[id];
        case VEST: return kVest[id];
        case GLOVES: return kGloves[id];
        case PACK_STYLE: return kPackStyle[id];
        default: return 1;
    }
}

inline std::string itemName(int k, int id) {
    switch (k) {
        case GUN: return loadout::def(id).name;
        case MELEE: return loadout::melee(id).name;
        case UTIL: return loadout::utilDef(id).name;
        case BACKPACK: return pack::name(id);
        case ATTACH: return attach::def(id).name;
        case FINISH: return std::string(attach::skinDef(id).name) + " FINISH";
        case HELMET: return cosmetics::helmet(id).name;
        case NVG: return cosmetics::nvg(id).name;
        case UNIFORM: return std::string(cosmetics::uniform(id).name) + " UNIFORM";
        case FACE: return cosmetics::faceName(id);
        case VEST: return std::string(cosmetics::vestStyleName(id)) + " VEST";
        case GLOVES: return std::string(cosmetics::gloveName(id)) + " GLOVES";
        case PACK_STYLE: return cosmetics::packName(id);
        default: return {};
    }
}

struct Unlock {
    int kind;
    int id;
};

// Everything that unlocks on reaching exactly `rank` (guns first).
inline std::vector<Unlock> unlocksAt(int rank) {
    std::vector<Unlock> out;
    if (rank <= 1) {
        return out;
    }
    for (int k = 0; k < KIND_COUNT; k++) {
        for (int id = 0; id < kindCount(k); id++) {
            if (requiredRank(k, id) == rank) {
                out.push_back({k, id});
            }
        }
    }
    return out;
}

// Where money and experience of one mission came from: reset when a level loads, read by the debrief.
enum MoneySource { MONEY_KILLS = 0, MONEY_STAGES, MONEY_EXTRACT, MONEY_HELI, MONEY_GRADE, MONEY_OBJECTIVE, MONEY_ARRESTS, MONEY_SOURCE_COUNT };

inline const char* moneySourceName(int s) {
    static const char* const n[MONEY_SOURCE_COUNT] = {"KILLS", "STAGES CLEARED", "EXTRACTION", "HELICOPTER DOWN", "GRADE BONUS", "OPTIONAL OBJECTIVES", "ARRESTS"};
    return n[std::max(0, std::min(MONEY_SOURCE_COUNT - 1, s))];
}

// The mission grade, S to D. A pure function of what the mission tracked: see gradeMission.
enum Grade { GRADE_S = 0, GRADE_A, GRADE_B, GRADE_C, GRADE_D, GRADE_COUNT };

inline const char* gradeName(int g) {
    static const char* const n[GRADE_COUNT] = {"S", "A", "B", "C", "D"};
    return n[std::max(0, std::min(GRADE_COUNT - 1, g))];
}

inline int gradeBonus(int g) {
    return g == GRADE_S ? bal::GRADE_BONUS_S : g == GRADE_A ? bal::GRADE_BONUS_A : 0;
}

// How a section was passed (#99): unseen (no soldier went to combat against you, no body found, no raid), with no
// alarm, or loud. Paid at the stage's completion: bal::STAGE_GHOST_BONUS, bal::STAGE_SILENT_BONUS, nothing.
enum StageStealth { STAGE_GHOST = 0, STAGE_SILENT, STAGE_LOUD };

inline StageStealth stageStealth(bool raid, int detections, int bodiesFound) {
    return raid ? STAGE_LOUD : detections == 0 && bodiesFound == 0 ? STAGE_GHOST : STAGE_SILENT;
}

inline const char* stageStealthName(StageStealth s) {
    return s == STAGE_GHOST ? "GHOST" : s == STAGE_SILENT ? "SILENT" : "LOUD";
}

inline int stageStealthBonus(StageStealth s) {
    return s == STAGE_GHOST ? bal::STAGE_GHOST_BONUS : s == STAGE_SILENT ? bal::STAGE_SILENT_BONUS : 0;
}

struct GradeInput {
    bool won = false;
    int detections = 0;
    bool raid = false;
    int kills = 0, headshots = 0, undetectedKills = 0;
    int shotsFired = 0, shotsHit = 0;
    double time = 0;          // seconds
    int executions = 0;       // surrendered soldiers shot
};

struct MissionGrade {
    int stealth = 0, accuracy = 0, precision = 0, speed = 0, base = 0;   // the points each part gave
    int penalty = 0;          // points taken off for shooting surrendered men
    int score = 0;            // out of 100
    int grade = GRADE_D;
};

// Complete: GRADE_BASE. Stealth: GRADE_STEALTH_MAX less GRADE_DETECTION_COST per detection, nothing once the raid alarm
// went off. Accuracy: hits per shot against GRADE_ACCURACY_GOOD. Precision: headshots and unseen kills as a share of
// kills. Speed: GRADE_PAR_TIME or quicker is full, three times that is nothing. Not complete (killed): always a D, the
// parts are still filled in for the report. Fewer than 10 shots, or no kills, count as full marks for that part.
inline MissionGrade gradeMission(const GradeInput& in) {
    auto frac = [](double v, double good) { return std::max(0.0, std::min(1.0, v / good)); };
    MissionGrade r;
    r.base = in.won ? bal::GRADE_BASE : 0;
    r.stealth = in.raid ? 0 : std::max(0, bal::GRADE_STEALTH_MAX - bal::GRADE_DETECTION_COST * in.detections);
    const double acc = in.shotsFired >= 10 ? static_cast<double>(in.shotsHit) / in.shotsFired : bal::GRADE_ACCURACY_GOOD;
    r.accuracy = static_cast<int>(std::lround(bal::GRADE_ACCURACY_MAX * frac(acc, bal::GRADE_ACCURACY_GOOD)));
    if (in.kills > 0) {
        const double hs = static_cast<double>(in.headshots) / in.kills, un = static_cast<double>(in.undetectedKills) / in.kills;
        r.precision = static_cast<int>(std::lround(bal::GRADE_HEADSHOT_MAX * frac(hs, bal::GRADE_HEADSHOT_GOOD)
                                                   + bal::GRADE_UNDETECTED_MAX * frac(un, 1.0)));
    } else {
        r.precision = bal::GRADE_HEADSHOT_MAX + bal::GRADE_UNDETECTED_MAX;
    }
    const double over = (in.time - bal::GRADE_PAR_TIME) / (2.0 * bal::GRADE_PAR_TIME);
    r.speed = static_cast<int>(std::lround(bal::GRADE_SPEED_MAX * (1.0 - std::max(0.0, std::min(1.0, over)))));
    r.penalty = bal::GRADE_EXECUTION_COST * std::max(0, in.executions);
    r.score = std::max(0, r.base + r.stealth + r.accuracy + r.precision + r.speed - r.penalty);
    r.grade = !in.won ? GRADE_D : r.score >= bal::GRADE_MIN_S ? GRADE_S : r.score >= bal::GRADE_MIN_A ? GRADE_A
            : r.score >= bal::GRADE_MIN_B ? GRADE_B : r.score >= bal::GRADE_MIN_C ? GRADE_C : GRADE_D;
    return r;
}

struct MissionStats {
    int xpStart = 0;          // the profile's experience when the mission began
    int xp = 0;               // experience earned this mission
    int money[MONEY_SOURCE_COUNT] = {};
    int objectives = 0;       // optional objectives completed (intel brought out, caches destroyed)
    int headshots = 0;
    int undetectedKills = 0;
    int detections = 0;       // engagements you were spotted in (#859)
    double lastCombatT = -1e9;   // when a soldier (or camera) last had you: within ENGAGEMENT_QUIET it is one fight
    int arrests = 0;          // soldiers restrained after surrendering
    int executions = 0;       // surrendered soldiers shot (nothing paid, costs grade points)
    bool raid = false;        // the raid alarm went off at some point
    bool ghost = false;       // mission complete with no raid (the bonus was paid)
    bool graded = false;      // the grade was fixed at extraction (and its bonus paid)
    MissionGrade grade;       // that grade, with its points
    int paid = -1;            // what went into the profile when the mission was settled (-1: not yet) (#103)
    bool kia = false;         // settled by death: only bal::KIA_PAYOUT_FRAC of the pot was paid
    bool firstClear = false, newBestTime = false, newBestGrade = false;   // what the win did to the map's record (#101)
    int moneyTotal() const {
        int t = 0;
        for (int m : money) t += m;
        return t;
    }
};

} // namespace prog
