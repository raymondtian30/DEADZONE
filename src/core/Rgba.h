#pragma once

#include <cstdint>

// 8-bit RGBA colour used by the simulation and renderer. Kept separate from
// raylib's Color so game code does not depend on the platform layer.
struct RGBA {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    uint8_t a = 255;

    constexpr RGBA() = default;

    // Out-of-range channels are clamped (java.awt.Color would throw).
    constexpr RGBA(int r_, int g_, int b_, int a_ = 255)
        : r(clampByte(r_)), g(clampByte(g_)), b(clampByte(b_)), a(clampByte(a_)) {}

    constexpr RGBA withAlpha(int alpha) const { return RGBA(r, g, b, alpha); }

    constexpr bool operator==(const RGBA& o) const {
        return r == o.r && g == o.g && b == o.b && a == o.a;
    }
    constexpr bool operator!=(const RGBA& o) const { return !(*this == o); }

    static constexpr uint8_t clampByte(int v) {
        return static_cast<uint8_t>(v < 0 ? 0 : (v > 255 ? 255 : v));
    }
};
