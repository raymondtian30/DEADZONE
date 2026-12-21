#pragma once

#include <cstdint>

// #1147: under the pause menu and the backpack the world cannot change, so the offscreen frame the last scene passes
// drew (main.mm kLensFrame) is shown again: no world sync and no scene passes. The lens, Canvas and presentation stay
// live. Plain C++ so the headless suite checks it.
struct FrozenScene {
    static constexpr int kSettle = 3;   // unchanged frames still drawn first, so what a change uploads is in the frame

    // True: keep the resident frame. `screen` and `revision` name what the UI shows of the world, `width` x `height`
    // is the drawable, `busy` is texture streaming. Any change draws again.
    bool hold(bool freezable, int screen, unsigned width, unsigned height, uint64_t revision, bool busy) {
        const bool same = screen == screen_ && width == width_ && height == height_ && revision == revision_;
        screen_ = screen, width_ = width, height_ = height, revision_ = revision;
        if (!freezable || !same || busy) {
            drawn_ = 0;
            return false;
        }
        if (drawn_ < kSettle) {
            ++drawn_;
            return false;
        }
        return true;
    }

private:
    int screen_ = -1, drawn_ = 0;
    unsigned width_ = 0, height_ = 0;
    uint64_t revision_ = 0;
};
