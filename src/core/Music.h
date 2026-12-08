#pragma once

#include <array>

#include "core/Balance.h"

// The adaptive score (#174), platform independent. The game counts the soldiers hunting and fighting the player each
// frame; Intensity turns that into a music level with hold times (so it does not flicker), and layerGains into the
// level of each synthesised layer (audio/Audio.cpp), which cross-fade over bal::MUSIC_FADE_S.
//   CALM       nobody is looking for you: a quiet ambient bed
//   SEARCHING  a soldier is on alert (searching, or heard something): a low pulse and a dissonant drone
//   FIGHTING   a soldier is in combat with you, or shots were fired while they hunt you: drums and a driving bass
// Stingers play once on top: SPOTTED when a fight starts after a quiet spell, CLEAR when a section is cleared, DEATH
// when the player dies.
namespace music {

enum Layer { MENU = 0, EXPLORE, TENSION, COMBAT, LAYER_COUNT };
enum Stinger { STING_SPOTTED = 0, STING_CLEAR, STING_DEATH, STING_COUNT };
enum Level { CALM = 0, SEARCHING, FIGHTING };
// What the screen wants: nothing, the menu theme, the mission score, or the mission score held down under a pause menu.
enum Mode { MODE_SILENT = 0, MODE_MENU, MODE_PLAY, MODE_PAUSED };

struct Intensity {
    int level = CALM;
    double below = 0;           // s the situation has been calmer than `level`
    double sinceFight = 1e9;    // s since the level was last FIGHTING

    // One step: `searching` soldiers on alert, `engaging` in combat with the player, `sinceShot` s since the player
    // last fired. Rises at once; falls one level at a time after the situation has stayed calmer for the hold time.
    // Returns true when a fight starts after at least bal::MUSIC_STING_GAP s without one (the SPOTTED stinger).
    bool update(int searching, int engaging, double sinceShot, double dt) {
        const int target = engaging > 0 || (searching > 0 && sinceShot < bal::MUSIC_SHOT_WINDOW) ? FIGHTING
                         : searching > 0 ? SEARCHING : CALM;
        bool spotted = false;
        if (target > level) {
            spotted = target == FIGHTING && sinceFight >= bal::MUSIC_STING_GAP;
            level = target;
            below = 0;
        } else if (target < level) {
            below += dt;
            if (below >= (level == FIGHTING ? bal::MUSIC_FIGHT_HOLD : bal::MUSIC_SEARCH_HOLD)) {
                level--;
                below = 0;
            }
        } else {
            below = 0;
        }
        sinceFight = level == FIGHTING ? 0 : sinceFight + dt;
        return spotted;
    }
    // A section cleared or a new round: straight back to calm (a fight right after still counts as a fresh one).
    void calm() {
        level = CALM;
        below = 0;
        sinceFight = 1e9;
    }
};

// The level of each layer (0..1, before the MUSIC volume) for a screen and a music level. `dead`: the mission
// score falls silent once the player is down (the DEATH stinger says it).
inline std::array<float, LAYER_COUNT> layerGains(Mode mode, int level, bool dead) {
    std::array<float, LAYER_COUNT> g{};
    if (mode == MODE_MENU) {
        g[MENU] = static_cast<float>(bal::MUSIC_MENU_VOL);
    } else if ((mode == MODE_PLAY || mode == MODE_PAUSED) && !dead) {
        const double duck = mode == MODE_PAUSED ? bal::MUSIC_PAUSE_DUCK : 1.0;
        const int l = level < CALM ? CALM : level > FIGHTING ? FIGHTING : level;
        static constexpr double kVol[3] = {bal::MUSIC_EXPLORE_VOL, bal::MUSIC_TENSION_VOL, bal::MUSIC_COMBAT_VOL};
        g[EXPLORE + l] = static_cast<float>(kVol[l] * duck);
    }
    return g;
}

} // namespace music
