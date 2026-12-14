#pragma once

#include <string>

// The ammo check's report (T) in HUD REALISTIC: a word for the magazine in the gun and for the spares, never a
// number. CLASSIC keeps exact counts. Pure functions, platform independent and tested.
namespace magwords {

// The magazine in the gun, `rounds` left of `cap`. Boundaries on the fraction left: full at 100%, nearly full from
// 75%, about half from 40%, low from 15%, below that the last rounds, and none is empty.
inline const char* gun(int rounds, int cap) {
    if (rounds <= 0) {
        return "EMPTY";
    }
    if (cap < 1) {
        cap = 1;
    }
    if (rounds >= cap) {
        return "FULL";
    }
    const double f = static_cast<double>(rounds) / cap;
    return f >= 0.75 ? "NEARLY FULL" : f >= 0.40 ? "ABOUT HALF" : f >= 0.15 ? "LOW" : "LAST ROUNDS";
}

// The spare magazines on the rig.
inline const char* spares(int mags) {
    return mags <= 0 ? "NO SPARES" : mags == 1 ? "ONE SPARE" : mags <= 3 ? "A FEW SPARES" : "PLENTY OF SPARES";
}

// What feeds the gun: the check names it, and a shell-fed gun's spares are loose rounds, not magazines.
enum class Feed { Magazine, Drum, Box, Tube, Cylinder, Internal };

inline bool looseFed(Feed f) {
    return f == Feed::Tube || f == Feed::Cylinder;
}

// The word the check puts before the fill word ("TUBE LOW"); a plain magazine says only the fill word.
inline const char* feedName(Feed f) {
    switch (f) {
        case Feed::Drum: return "DRUM";
        case Feed::Box: return "BOX";
        case Feed::Tube: return "TUBE";
        case Feed::Cylinder: return "CYLINDER";
        case Feed::Internal: return "INTERNAL MAG";
        case Feed::Magazine: break;
    }
    return "MAG";
}

// Loose spare rounds for a tube or a cylinder, against one full load (`cap`): none, less than a reload, up to
// three reloads, more.
inline const char* looseSpares(int rounds, int cap, Feed f) {
    if (cap < 1) {
        cap = 1;
    }
    const bool shells = f == Feed::Tube;
    if (rounds <= 0) {
        return shells ? "NO SPARE SHELLS" : "NO SPARE ROUNDS";
    }
    if (rounds < cap) {
        return shells ? "A FEW SHELLS" : "A FEW ROUNDS";
    }
    if (rounds <= 3 * cap) {
        return shells ? "SOME SHELLS" : "SOME ROUNDS";
    }
    return shells ? "PLENTY OF SHELLS" : "PLENTY OF ROUNDS";
}

// What the check says. REALISTIC: words only. CLASSIC: exact numbers. `spare` is spare magazines (drums, boxes)
// or, for a tube or a cylinder, loose rounds.
inline std::string report(bool classic, int rounds, int cap, int spare, Feed feed = Feed::Magazine) {
    if (classic) {
        static const char* kSpare[] = {"SPARE MAGS ", "SPARE DRUMS ", "SPARE BOXES ", "SPARE SHELLS ", "SPARE ROUNDS ", "SPARE MAGS "};
        return std::string(feedName(feed)) + " " + std::to_string(rounds) + "/" + std::to_string(cap) + "  "
               + kSpare[static_cast<int>(feed)] + std::to_string(spare);
    }
    const std::string fill = feed == Feed::Magazine ? std::string(gun(rounds, cap))
                                                    : std::string(feedName(feed)) + " " + gun(rounds, cap);
    return fill + "  -  " + (looseFed(feed) ? looseSpares(spare, cap, feed) : spares(spare));
}

} // namespace magwords
