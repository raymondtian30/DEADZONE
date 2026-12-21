#pragma once

#include <cstdio>
#include <string>

// Difficulty (#106): one set of multipliers the AI and combat read, chosen per mission on the Map tab.
namespace difficulty {

enum Level { RECRUIT = 0, REGULAR, VETERAN, REALISM, LEVEL_COUNT };

struct Scales {
    double enemyDamage;   // x a soldier's round
    double reaction;      // x the time a soldier takes to react to what he sees
    double aimSpread;     // x how wide a soldier's shots go
    double hearingDb;     // + to soldiers' hearing threshold (positive: they hear less)
    double garrison;
    double reward;        // x the money a mission pays
    double detect;        // x how long a soldier takes to make you out (#841)
    double sightRange;    // x how far he sees
};

inline const Scales& scales(int level) {
    static const Scales k[LEVEL_COUNT] = {
        {0.6, 1.4, 1.4, 6.0, 0.75, 0.75, 1.35, 0.85},   // RECRUIT: forgiving
        {1.0, 1.0, 1.0, 0.0, 1.0, 1.0, 1.0, 1.0},       // REGULAR: the game as tuned
        {1.3, 0.8, 0.85, -3.0, 1.25, 1.5, 0.85, 1.05},  // VETERAN
        {1.6, 0.65, 0.7, -6.0, 1.5, 2.0, 0.7, 1.1},     // REALISM: two or three rounds kill
    };
    return k[level < 0 || level >= LEVEL_COUNT ? REGULAR : level];
}

// Checkpoints in the staged operations (#77): every level but REALISM keeps one past each cleared section's gate.
inline bool checkpoints(int level) {
    return level != REALISM;
}

inline const char* name(int level) {
    static const char* const k[LEVEL_COUNT] = {"RECRUIT", "REGULAR", "VETERAN", "REALISM"};
    return k[level < 0 || level >= LEVEL_COUNT ? REGULAR : level];
}

// One line for the Map tab, beside the difficulty pills (#1150): what the level changes, read from scales().
inline std::string summary(int level) {
    const Scales& s = scales(level);
    auto x = [](double v) {
        char buf[16];
        std::snprintf(buf, sizeof buf, "x%.2g", v);
        return std::string(buf);
    };
    std::string out = "ENEMY DAMAGE " + x(s.enemyDamage) + "   REACTION " + x(s.reaction) + "   PAY " + x(s.reward);
    out += checkpoints(level) ? "   CHECKPOINTS" : "   NO CHECKPOINTS";
    return out;
}

}  // namespace difficulty
