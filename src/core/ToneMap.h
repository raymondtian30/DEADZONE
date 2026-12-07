#pragma once

#include "core/Balance.h"

#include <algorithm>
#include <cmath>
#include <string>

// Tone mapping for the GPU world (#190). The world and sky shaders light in linear values that can pass 1.0 (sun
// plus sky light on a pale surface); written straight to the 8-bit target, every channel above 1.0 clipped to flat
// white. Now the colour is scaled by an exposure, kept as it is up to a knee (so the picture below it is unchanged)
// and rolled off above it along an exponential shoulder that meets the line with the same slope and approaches 1.0
// without reaching it. `apply` is the C++ copy of the shader's toneMap (`glsl()`), for tests and CPU paths; keep the
// two in step. Platform independent.
namespace tonemap {

inline float apply(float linear, float exposure = 1.0f, float knee = static_cast<float>(bal::TONE_KNEE)) {
    const float x = std::max(0.0f, linear * exposure);
    if (x <= knee) {
        return x;
    }
    const float w = 1.0f - knee;
    return knee + w * (1.0f - std::exp(-(x - knee) / w));
}

// The exposure for a time of day (env::Time: 0 day, 1 dusk, 2 night).
inline float exposureFor(int timeOfDay) {
    return static_cast<float>(timeOfDay == 2 ? bal::EXPOSURE_NIGHT
                              : timeOfDay == 1 ? bal::EXPOSURE_DUSK
                                               : bal::EXPOSURE_DAY);
}

// GLSL: `uniform float uExposure;` and `vec3 toneMap(vec3)`, the same curve per channel. Paste after #version.
inline std::string glsl() {
    return "#define TONE_KNEE " + std::to_string(static_cast<float>(bal::TONE_KNEE)) + R"(
uniform float uExposure;
vec3 toneMap(vec3 c) {
    c = max(c * uExposure, vec3(0.0));
    const float w = 1.0 - TONE_KNEE;
    vec3 s = TONE_KNEE + w * (1.0 - exp(-(c - TONE_KNEE) / w));
    return mix(c, s, step(TONE_KNEE, c));
}
)";
}

} // namespace tonemap
