#pragma once

#include <algorithm>
#include <vector>

#include "world/Geometry.h"

// The exposed roof structure of a warehouse hall (#192): steel trusses across the short span, purlins along the
// long one, and skylight strips between some trusses. Pure layout (world units in the hall's rectangle), so it can
// be checked headless; the world mesh draws it under the ceiling.
namespace roof {

constexpr int kTrussEvery = 300;     // centre to centre, along the hall's long side
constexpr int kTrussWidth = 8;       // a truss's chords seen from below
constexpr int kTrussDepth = 26;      // top chord at the ceiling to bottom chord
constexpr int kPurlinEvery = 120;    // across the trusses
constexpr int kPurlinWidth = 5;
constexpr int kSkylightWidth = 46;   // a strip of translucent sheeting across the hall
constexpr int kMinHall = 360;        // smaller rooms (a shed's office) get no exposed roof

struct Span {
    int a0, a1;   // along the hall's long axis
};

struct Layout {
    bool alongX = true;            // the hall's long side runs along x (trusses then run along y)
    std::vector<int> trusses;      // centre of each truss, on the long axis
    std::vector<int> purlins;      // centre of each purlin, on the short axis
    std::vector<Span> skylights;   // between every other pair of trusses
};

inline Layout layout(const IRect& hall) {
    Layout L;
    L.alongX = hall.width >= hall.height;
    const int longLen = L.alongX ? hall.width : hall.height, shortLen = L.alongX ? hall.height : hall.width;
    const int long0 = L.alongX ? hall.x : hall.y, short0 = L.alongX ? hall.y : hall.x;
    if (longLen < kMinHall || shortLen < kMinHall) {
        return L;
    }
    // Evenly spaced, never closer to an end wall than half a bay.
    const int bays = std::max(2, (longLen + kTrussEvery / 2) / kTrussEvery);
    for (int k = 1; k < bays; k++) {
        L.trusses.push_back(long0 + longLen * k / bays);
    }
    const int lines = std::max(2, (shortLen + kPurlinEvery / 2) / kPurlinEvery);
    for (int k = 1; k < lines; k++) {
        L.purlins.push_back(short0 + shortLen * k / lines);
    }
    for (size_t k = 1; k + 1 < L.trusses.size(); k += 2) {
        const int mid = (L.trusses[k] + L.trusses[k + 1]) / 2;
        L.skylights.push_back({mid - kSkylightWidth / 2, mid + kSkylightWidth / 2});
    }
    return L;
}

}  // namespace roof
