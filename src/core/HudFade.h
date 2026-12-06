#pragma once
// A secondary HUD element (the slot bar, the score chip, the noise meter's words) that dims when nothing about it has
// changed for a while and comes back at once when something does (#127). Platform independent.

#include <algorithm>

#include "core/Balance.h"

class HudFade {
public:
    // `state` sums up what the element shows (any change of it counts); `now` is the game clock. Returns the opacity
    // to draw at: 1 for bal::HUD_IDLE_AFTER seconds after a change, then easing over bal::HUD_IDLE_FADE down to
    // bal::HUD_IDLE_ALPHA. `wake` (an alarm, a reload, an empty magazine...) holds it at 1.
    double alpha(long long state, double now, bool wake = false) {
        if (!seen_ || state != state_ || wake) {
            seen_ = true;
            state_ = state;
            since_ = now;
        }
        const double idle = now - since_ - bal::HUD_IDLE_AFTER;
        if (idle <= 0) {
            return 1.0;
        }
        const double t = std::min(1.0, idle / bal::HUD_IDLE_FADE);
        return 1.0 - (1.0 - bal::HUD_IDLE_ALPHA) * t;
    }

private:
    bool seen_ = false;
    long long state_ = 0;
    double since_ = 0;
};
