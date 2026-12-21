#pragma once

// Sound travel for what the player hears (#02): a shot 300 m away arrives about 0.9 s late, and far-off fire has lost
// its highs to the air. World units are 43 per metre (Balance.h). AI hearing (emitSound/perceivedDb) is untouched.
namespace soundtravel {

constexpr double kUnitsPerMetre = 43.0;
constexpr double SPEED_OF_SOUND_UNITS = 343.0 * kUnitsPerMetre;   // ~14749 world units per second

constexpr double kNearMetres = 20.0;       // closer than this a shot is never late (the delay would only smear it)
constexpr double kAirMuffleMetres = 150.0; // beyond this the air has taken the highs (a low-passed copy plays)

// Seconds the sound of something `dUnits` away takes to reach the listener. 0 up close.
inline double delaySeconds(double dUnits) {
    return dUnits <= kNearMetres * kUnitsPerMetre ? 0.0 : dUnits / SPEED_OF_SOUND_UNITS;
}

// Whether the air between here and there has absorbed enough of the highs to play the muffled copy.
inline bool airMuffled(double dUnits) {
    return dUnits > kAirMuffleMetres * kUnitsPerMetre;
}

} // namespace soundtravel
