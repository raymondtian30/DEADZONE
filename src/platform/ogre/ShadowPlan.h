#pragma once

// W09: the sun's shadow maps. Legacy draws one 2048 map over 3,800 units around a point ahead of the eye
// (kShadowHalf 1,900; about 1.9 units per texel) with 3x3 PCF. OGRE uses parallel-split shadow maps (PSSM) out to
// the same 1,900 units: the near split gets the 2048 map, the farther ones 1024 each, in one atlas (S12's
// layout). splits 0 turns sun shadows off, 1 is a single focused map, 2-4 are PSSM splits (OGRE's range). Plain
// C++ so the headless suite checks the layout.

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace shadowplan {

constexpr float kFarDistance = 1900;   // legacy kShadowHalf
// 0.95 (S12) with the game's near plane of 2 put the 2048 map on the first 50 units (about 1.2 m) and left
// everything past 250 to one 1024 map. 0.75 gives about 0..173 (2048), 173..462 and 462..1900 (1024 each).
constexpr float kLambda = 0.75f;
constexpr float kSplitPadding = 1.0f, kSplitBlend = 0.125f;   // OGRE's defaults
// The last split fades to lit over its far end (OGRE's default), so shadows do not stop at a hard line.
constexpr float kSplitFade = 0.313f;
// Every PSSM split uses OGRE's concentric camera: sized by the view slice's sphere and snapped to whole texels,
// so shadow edges do not crawl as the player turns or walks. It trades some texels for that.
constexpr int stableSplits(int splits) { return splits < 2 ? 0 : splits; }
constexpr float kConstantBiasScale = 3;   // x OGRE's per-material shadow bias: no acne on flat ground (W09)

struct Plan {
    int splits = 0;      // 0 off, 1 focused, 2-4 PSSM
    uint32_t start[4][2] = {}, size[4] = {};
    uint32_t atlasWidth = 0, atlasHeight = 0;
};

// Where split i of n begins (i == n: the far distance), as OGRE's PSSMShadowCameraSetup places it.
inline float splitPoint(int i, int n, float nearDist, float farDist = kFarDistance, float lambda = kLambda) {
    if (i <= 0) return nearDist;
    if (i >= n) return farDist;
    const float f = float(i) / float(n);
    return lambda * nearDist * std::pow(farDist / nearDist, f) + (1 - lambda) * (nearDist + f * (farDist - nearDist));
}

inline Plan plan(int splits) {
    Plan p;
    p.splits = std::clamp(splits, 0, 4);
    if (p.splits == 0) return p;
    p.size[0] = 2048;
    p.atlasWidth = 2048, p.atlasHeight = 2048;
    for (int i = 1; i < p.splits; ++i) {
        // 1024 squares under the 2048 one, two to a row.
        p.size[i] = 1024;
        p.start[i][0] = uint32_t((i - 1) % 2) * 1024;
        p.start[i][1] = 2048 + uint32_t((i - 1) / 2) * 1024;
        p.atlasHeight = std::max(p.atlasHeight, p.start[i][1] + 1024);
    }
    return p;
}

} // namespace shadowplan
