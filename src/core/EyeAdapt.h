#pragma once

#include <algorithm>
#include <cmath>

// Eye adaptation for the HDR world (MetalLens.mm): the scene's log-average luminance, measured before tone mapping,
// gives a small exposure gain that the eye eases toward. The clamp is tight on purpose: a dark room stays dark.
// Platform independent; night vision, flashes and the HUD are applied after it.
namespace eyeadapt {

inline constexpr float kDimLum = 0.06f;      // linear scene luminance: below it the eye opens up
inline constexpr float kBrightLum = 0.22f;   // above it the eye stops down (between the two: gain 1)
inline constexpr float kStrength = 0.4f;     // fraction of the difference (in stops) that is made up
inline constexpr float kMinGain = 0.8f;
inline constexpr float kMaxGain = 1.25f;
inline constexpr float kTauBright = 0.35f;   // seconds, adapting to a brighter place (gain falling)
inline constexpr float kTauDark = 2.5f;      // seconds, adapting to a darker place (gain rising)

inline float target(float averageLum) {
    if (!(averageLum >= 0)) return 1.0f;   // no reading (NaN)
    const float lum = std::max(averageLum, 1e-4f);
    const float edge = lum < kDimLum ? kDimLum : lum > kBrightLum ? kBrightLum : lum;
    return std::clamp(std::pow(edge / lum, kStrength), kMinGain, kMaxGain);
}

// The gain after dt seconds, eased in stops. A hitch counts as at most a tenth of a second.
inline float step(float gain, float goal, float dt) {
    if (!(dt > 0)) return gain;
    const float tau = goal < gain ? kTauBright : kTauDark;
    const float k = 1.0f - std::exp(-std::min(dt, 0.1f) / tau);
    return gain * std::pow(goal / gain, k);
}

} // namespace eyeadapt
