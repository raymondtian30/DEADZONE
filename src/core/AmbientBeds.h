#pragma once

// The ambient beds (#169): quiet, continuous loops under everything else, so a clear day, a foggy morning and a night
// are not dead silence between shots. Which beds play, and how loud, follows the time of day, the weather, the kind
// of map and whether the player is indoors; Game::updateAmbient hands the levels to Audio::setBed, which ramps to
// them. Plain data: no raylib.

#include <algorithm>
#include <array>

#include "core/Balance.h"
#include "core/Environment.h"

namespace ambient {

enum Bed { WIND = 0, BIRDS, INSECTS, URBAN, ROOM, BED_COUNT };

struct Context {
    int time = env::DAY;
    int weather = env::CLEAR;
    bool urban = false;     // a town, office or complex map: traffic and city hum close by
    double indoors = 0;     // 0 outdoors .. 1 inside a building (smoothed as you step through a door)
    double gust = 0;        // 0..1: a gust of wind passing
};

// The town, office and complex maps are in a city; the rest are out of it.
inline bool urbanLayout(int layout) { return layout == 2 || layout == 3 || layout == 8; }

// Every bed's level, 0..1.
inline std::array<float, BED_COUNT> levels(const Context& c) {
    const bool wet = c.weather == env::RAIN || c.weather == env::STORM;
    const bool fog = c.weather == env::FOG;
    const double wind = bal::AMB_WIND * (c.weather == env::STORM ? 2.0 : wet || fog ? 0.5 : 1.0)
                      + bal::AMB_WIND_GUST * std::clamp(c.gust, 0.0, 1.0);
    const double birds = wet || c.time == env::NIGHT ? 0.0 : bal::AMB_BIRDS * (c.time == env::DUSK ? 0.45 : 1.0) * (fog ? 0.4 : 1.0);
    const double insects = c.weather == env::STORM || c.time == env::DAY
                               ? 0.0
                               : bal::AMB_INSECTS * (c.time == env::DUSK ? 0.45 : 1.0) * (c.weather == env::RAIN ? 0.25 : 1.0);
    const double urban = (c.urban ? bal::AMB_URBAN : bal::AMB_URBAN_RURAL) * (c.time == env::NIGHT ? 0.7 : 1.0) * (fog ? 0.7 : 1.0);
    const double in = std::clamp(c.indoors, 0.0, 1.0);
    const double outside = 1.0 - in * (1.0 - bal::AMB_INDOOR_OUTSIDE);
    std::array<float, BED_COUNT> out{};
    out[WIND] = static_cast<float>(wind * outside);
    out[BIRDS] = static_cast<float>(birds * outside);
    out[INSECTS] = static_cast<float>(insects * outside);
    out[URBAN] = static_cast<float>(urban * outside);
    out[ROOM] = static_cast<float>(bal::AMB_ROOM * in);
    for (float& v : out) v = std::clamp(v, 0.0f, 1.0f);
    return out;
}

} // namespace ambient
