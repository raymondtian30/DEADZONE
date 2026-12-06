#pragma once
// Easing for menu widgets and screen changes (#115): a hover highlight that eases in and out instead of snapping, and
// a fade that softens a change of screen or tab. Platform independent (the menus feed it their frame clock).

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace uiease {

// `v` moved toward `target` at a rate that covers the whole 0..1 range in `seconds`. It never passes the target, and
// it lands on it exactly (no creeping tail). seconds <= 0 jumps straight there.
inline double approach(double v, double target, double dt, double seconds) {
    if (seconds <= 0) {
        return target;
    }
    const double step = std::max(0.0, dt) / seconds;
    return v < target ? std::min(target, v + step) : std::max(target, v - step);
}

// Smoothstep of t clamped to 0..1: starts and ends gently.
inline double smooth(double t) {
    t = std::max(0.0, std::min(1.0, t));
    return t * t * (3.0 - 2.0 * t);
}

// How far a fade that began `since` seconds ago and lasts `seconds` still covers what is under it: 1 at its start,
// eased down to 0 at its end.
inline double fadeLeft(double since, double seconds) {
    return seconds <= 0 ? 0.0 : 1.0 - smooth(since / seconds);
}

// The hover state of every widget drawn this frame, keyed by its place on screen. A widget's value eases to 1 while it
// is hot (in `in` seconds) and back to 0 when it is not (in `out` seconds). frame() is called once per frame with the
// menu clock before anything is drawn. rose() says a widget became hot since the last frame (for a hover sound);
// anyHot() that one is hot now (a click there lands on something).
class HoverSet {
public:
    HoverSet(double in, double out) : in_(in), out_(out) {}
    void frame(double now) {
        dt_ = started_ ? std::max(0.0, std::min(0.1, now - now_)) : 0.0;
        now_ = now;
        started_ = true;
        anyHot_ = false;
        ++frame_;
    }
    // The eased value of widget `key`, hot or not this frame. A widget not drawn last frame starts from cold.
    double at(long long key, bool hot) {
        Entry& e = entries_[key];
        if (e.frame + 1 < frame_) {
            e.value = 0;          // was not on screen: no leftover glow, and coming back under the pointer counts as new
            e.hot = false;
        }
        if (e.frame != frame_) {
            if (hot && !e.hot) {
                rose_ = true;
            }
            e.value = approach(e.value, hot ? 1.0 : 0.0, dt_, hot ? in_ : out_);
            e.hot = hot;
            e.frame = frame_;
        }
        anyHot_ = anyHot_ || hot;
        return smooth(e.value);
    }
    static long long key(double x, double y) {
        return (static_cast<long long>(std::lround(x)) << 20) ^ static_cast<long long>(std::lround(y));
    }
    bool takeRose() {
        const bool r = rose_;
        rose_ = false;
        return r;
    }
    bool anyHot() const { return anyHot_; }

private:
    struct Entry {
        double value = 0;
        bool hot = false;
        long long frame = -2;
    };
    std::unordered_map<long long, Entry> entries_;
    double in_, out_;
    double now_ = 0, dt_ = 0;
    bool started_ = false, rose_ = false, anyHot_ = false;
    long long frame_ = 0;
};

} // namespace uiease
