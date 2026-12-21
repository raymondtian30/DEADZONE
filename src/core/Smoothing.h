#pragma once

#include <algorithm>

#include "core/Settings.h"

// Edge smoothing for the 3D world: the GPU draws the frame twice as large each way and averages it down (HIGH), or
// draws it at screen size (OFF). AUTO starts high and drops to screen size when frames run long (the GPU pass is the
// biggest single cost on a slow graphics chip), then tries high again now and then, and gives up trying for a while
// if that makes frames long again.
struct SmoothGovernor {
    int scale = 2;            // samples per pixel each way this frame: 2 or 1
    double avg = 1.0 / 60;    // running average frame time (s)
    double slowFor = 0;       // how long frames have been long
    double lowFor = 0;        // how long it has been at 1
    double sinceUp = 1e9;     // how long since it last went back up to 2
    double holdLow = 0;       // seconds left before it may try 2 again

    static constexpr double kSlow = 1.0 / 52;      // longer than this: frames are missing the display's refresh
    static constexpr double kSlowHold = 1.0;       // ... for this long: drop to 1
    static constexpr double kRetryAfter = 20;      // at 1 for this long with frames to spare: try 2 again
    static constexpr double kSpare = 1.0 / 90;     // "frames to spare"
    static constexpr double kBackoff = 120;        // tried 2 and it was slow again within 4 s: stay at 1 this long

    int step(double dt, int mode, double retryThreshold = kSpare) {
        if (mode == settings::SMOOTH_HIGH) {
            return scale = 2;
        }
        if (mode == settings::SMOOTH_OFF) {
            return scale = 1;
        }
        dt = std::clamp(dt, 0.0, 0.25);
        avg += (dt - avg) * std::min(1.0, dt * 4);   // about a quarter-second average
        sinceUp += dt;
        holdLow = std::max(0.0, holdLow - dt);
        if (scale == 2) {
            slowFor = avg > kSlow ? slowFor + dt : 0;
            if (slowFor >= kSlowHold) {
                if (sinceUp < 4) {
                    holdLow = kBackoff;   // going back up did not pay
                }
                scale = 1;
                slowFor = 0;
                lowFor = 0;
            }
        } else {
            lowFor = avg < retryThreshold ? lowFor + dt : 0;
            if (lowFor >= kRetryAfter && holdLow <= 0) {
                scale = 2;
                sinceUp = 0;
                lowFor = 0;
            }
        }
        return scale;
    }
};
