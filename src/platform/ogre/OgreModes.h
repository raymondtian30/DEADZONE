#pragma once

// V14a: the Metal build's fixed diagnostic modes (`fpsgame-ogre --MODE OUT`, or the three world checks alone). Only
// these flags select a mode; any other first argument is a game option, so `fpsgame-ogre --seed 5` or
// `--screenshot out.png` runs the game with its lens (V13: every two-argument launch used to become a "mode").
// Plain C++, tested headless. (`--gunview`, `--soldierview` and `--lensview` take their own arguments; main.mm.)

#include <algorithm>
#include <iterator>
#include <string>

namespace ogremodes {

inline bool isWorldCheck(const std::string& m) { return m == "--world-check" || m == "--rebuild-check" || m == "--walk-check"; }

inline bool isMode(const std::string& m) {
    static const char* const kModes[] = {
        "--axis-fixture", "--billboard-check", "--canvas-churn", "--canvas-fail", "--canvas-shapes", "--canvas-state",
        "--canvas-text", "--canvas-text-1x", "--effects-check", "--floor-sprite-check", "--fog-check",
        "--foliage-fixture", "--glass-check", "--glow-check", "--grenade-check", "--ground-mark-check", "--gun-check",
        "--heli-check", "--hud", "--hud-recovery", "--instance-light-check", "--lens-check", "--light-check",
        "--light-shadow-check", "--material-board", "--melee-check", "--other-floor-soldier-check", "--paint-check",
        "--ragdoll-check", "--rain-check", "--ramp-check", "--rebuild-check", "--sky-check", "--soldier-check",
        "--soldier-pose-check", "--soldier-prewarm-check", "--transparency-check", "--viewmodel-check", "--walk-check",
        "--wet-check", "--world-check"};
    return std::any_of(std::begin(kModes), std::end(kModes), [&](const char* k) { return m == k; });
}

// The mode a command line selects ("" for a game run): `--MODE OUT`, or a world check alone.
inline std::string select(int argc, const char* const* argv) {
    if (argc < 2) return "";
    const std::string first = argv[1];
    if (argc == 3 && isMode(first)) return first;
    if (argc == 2 && isWorldCheck(first)) return first;
    return "";
}

} // namespace ogremodes
