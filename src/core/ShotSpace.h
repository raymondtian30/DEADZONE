#pragma once

#include <algorithm>
#include <array>

// The space around the player when they fire (#78), judged from eight short rays: how far each runs before a wall.
// It picks the environment tail laid under the dry report: none in a closet (the indoor sample already has its slap),
// a short one in a room, a long one in a hall, a rolling one in the open, a hard echo in a street between buildings.
namespace shotspace {

enum class Space { Tight, Room, Hall, Open, Canyon };

constexpr double kReach = 1600;   // how far a ray looks (world units); farther counts as open

struct Tail {
    double volume = 0;   // share of the report's volume
    double delay = 0;    // seconds after the report
    double pitch = 1;    // a big space sounds a touch lower
};

inline Space classify(const std::array<double, 8>& reach, bool outdoors) {
    std::array<double, 8> r = reach;
    std::sort(r.begin(), r.end());
    const double nearest = r[0], median = (r[3] + r[4]) / 2;
    int open = 0;
    for (double d : r) open += d >= kReach * 0.95;
    if (outdoors) {
        // Walls close on two sides but open along the street: a canyon. Otherwise open ground.
        return open >= 2 && open <= 5 && nearest < 400 ? Space::Canyon : Space::Open;
    }
    if (median < 220) return Space::Tight;
    if (median < 600) return Space::Room;
    return Space::Hall;
}

inline Tail tail(Space s) {
    switch (s) {
        case Space::Tight: return {0.0, 0.0, 1.0};
        case Space::Room: return {0.14, 0.03, 1.0};
        case Space::Hall: return {0.34, 0.07, 0.94};
        case Space::Open: return {0.24, 0.09, 0.97};
        case Space::Canyon: return {0.38, 0.06, 0.96};
    }
    return {};
}

}  // namespace shotspace
