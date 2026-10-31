#pragma once

#include <algorithm>
#include <vector>

// Caps how many enemy voice lines (callouts, radio chatter, pain and death
// cries) are audible at once so a firefight does not turn into a jumble.
// Platform independent: lines are tracked by their remaining duration.
class VoiceLimiter {
public:
    enum Priority { Chatter = 0, Callout = 1, Urgent = 2 };

    explicit VoiceLimiter(int maxVoices = 3) : max_(maxVoices) {}

    void setMax(int n) { max_ = n; }
    int active() const { return static_cast<int>(slots_.size()); }

    void update(double dt) {
        for (Slot& s : slots_) {
            s.left -= dt;
        }
        slots_.erase(std::remove_if(slots_.begin(), slots_.end(), [](const Slot& s) { return s.left <= 0; }),
                     slots_.end());
    }

    // Asks to start a line. Returns true if it may play (and books it).
    // owner: speaking enemy id. dist: distance to the player.
    // A speaker never overlaps itself unless the new line outranks its current one.
    bool request(int owner, Priority prio, double dist, double duration) {
        for (Slot& s : slots_) {
            if (s.owner == owner) {
                if (prio > s.prio) {
                    s = {owner, prio, dist, duration};
                    return true;
                }
                return false;
            }
        }
        if (active() < max_) {
            slots_.push_back({owner, prio, dist, duration});
            return true;
        }
        // Full: a new line may displace the least important playing one
        // (lowest priority, then farthest) if it outranks it, or is the same
        // priority and clearly closer.
        Slot* victim = &slots_[0];
        for (Slot& s : slots_) {
            if (s.prio < victim->prio || (s.prio == victim->prio && s.dist > victim->dist)) {
                victim = &s;
            }
        }
        if (prio > victim->prio || (prio == victim->prio && dist < victim->dist * 0.6)) {
            *victim = {owner, prio, dist, duration};
            return true;
        }
        return false;
    }

private:
    struct Slot {
        int owner;
        Priority prio;
        double dist;
        double left;
    };
    int max_;
    std::vector<Slot> slots_;
};
