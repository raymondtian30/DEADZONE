#pragma once

#include <cstdint>

enum class AwareState : uint8_t { Unaware, Suspicious, Alert, Combat };

const char* awareName(AwareState s);

// An enemy's alertness, driven only by what it hears and sees. Knows
// nothing about the map; the AI decides what to do in each state.
//
//   Unaware    --noise/glimpse-->  Suspicious  --more evidence-->  Alert
//   Alert/any  --player identified by sight-->  Combat
//   Combat --sight lost--> Alert --quiet--> Suspicious --quiet--> Unaware
struct Awareness {
    AwareState state = AwareState::Unaware;
    double suspicion = 0;       // 0..100, fed by noises and glimpses
    double sight = 0;           // 0..1 visual identification of the player
    double sinceStimulus = 0;   // seconds since anything noteworthy
    double sinceSeen = 1e9;     // seconds since the player was last in view
    double edge = 0;            // 0..1 lingering nerves after an alert
    bool fought = false;        // has been in a firefight: he never calms down fully, and stays alert longer (#129)
    AwareState floor = AwareState::Unaware;   // the lowest he may calm down to (set by the game: a raid keeps Alert)

    // A sound marginDb above this enemy's threshold. Returns true if the
    // state rose.
    bool hear(double marginDb, bool alarming, bool suspicionOnly = false);
    // Player in view this frame; rate = visibility / detection time.
    bool see(double rate, double dt);
    void notSeeing(double dt);
    // Credible second-hand evidence (radio report, shot at, ally down).
    bool alarm();
    void update(double dt);

    bool atLeast(AwareState s) const { return state >= s; }

private:
    bool raise(AwareState s);
};
