#pragma once

#include <algorithm>
#include <cmath>

// The game's mix (#175), platform independent: what stays quieter for a moment so the important sound is heard, and a
// soft limit on how many voices may start at full level together.
//   - Ambience (rain, wind) dips under your own gunfire and blasts near you.
//   - Gunfire dips a little under a soldier's callout, so his words carry.
//   - When many voices start within kWindow seconds, each new one is turned down so a firefight does not clip.
namespace audiomix {

// The volume channels of the settings menu (#98). Every one-shot sound plays on one, at master x that channel's level:
// EFFECTS gunfire, footsteps, impacts, doors and the player's body; AMBIENCE rain, thunder, wind and the other beds;
// VOICE enemy callouts, radio, pain and death cries; UI menu clicks, purchase chimes and the stage jingle; MUSIC the
// menu theme, the adaptive mission score and its stingers (#174).
enum Channel { CH_EFFECTS = 0, CH_AMBIENCE, CH_VOICE, CH_UI, CH_MUSIC, CH_COUNT };

struct Mixer {
    static constexpr double kWindow = 0.1;      // s: voices started this close together count as one burst
    static constexpr int kFreeVoices = 6;       // that many start at full level; more are scaled down
    static constexpr double kRelease = 1.6;     // 1/s: how fast a duck lets go

    double ambienceDuck = 0;   // 0..1 how far ambience is pushed down (gain 1 - 0.75 x this)
    double weaponsDuck = 0;    // 0..1 how far gunfire is pushed down (gain 1 - 0.45 x this)
    double windowStart = -1;
    int started = 0;

    void duckAmbience(double amount) { ambienceDuck = std::max(ambienceDuck, std::clamp(amount, 0.0, 1.0)); }
    void duckWeapons(double amount) { weaponsDuck = std::max(weaponsDuck, std::clamp(amount, 0.0, 1.0)); }
    double ambienceGain() const { return 1.0 - 0.75 * ambienceDuck; }
    double weaponsGain() const { return 1.0 - 0.45 * weaponsDuck; }

    void update(double dt) {
        ambienceDuck = std::max(0.0, ambienceDuck - kRelease * dt);
        weaponsDuck = std::max(0.0, weaponsDuck - kRelease * 1.5 * dt);
    }

    // A voice starts now: the level it may play at (1 normally; less as a burst of voices piles up).
    double admit(double now) {
        if (windowStart < 0 || now - windowStart > kWindow) {
            windowStart = now;
            started = 0;
        }
        ++started;
        return started <= kFreeVoices ? 1.0 : std::sqrt(static_cast<double>(kFreeVoices) / started);
    }
};

}  // namespace audiomix
