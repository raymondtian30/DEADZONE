#pragma once

#include <cstdint>

// Gameplay sound propagation: how loud an event is at a listener.
// Pure functions so they can be unit-tested without a map.

namespace sound {

enum class Category : uint8_t {
    Footstep,
    Reload,
    Gunfire,
    SuppressedFire,
    Explosion,
    Door,
    Voice,
    Impact,
    Decoy,
    DeathCry,
};

const char* label(Category c);

// Sounds that make a listener jump straight to alert when clearly heard.
bool alarming(Category c);

// Loudness after free-field distance falloff.
double freeFieldDb(double db, double distance);

// Distance at which an unobstructed sound drops to thresholdDb.
double audibleRadius(double db, double thresholdDb);

// Straight-line transmission through walls and closed doors.
double directDb(double db, double distance, int walls, int closedDoors);

} // namespace sound

// One noise in the world. Processed once by every enemy in range, then
// kept until it expires so the HUD and debug views can show it.
// A security camera's beep: not the player's noise (#863).
inline constexpr int SOURCE_CAMERA = -2;

struct SoundEvent {
    double x = 0;
    double y = 0;
    double db = 0;
    double radius = 0;   // free-field audible radius (spatial filter)
    sound::Category cat = sound::Category::Footstep;
    double age = 0;
    double life = 0.5;   // seconds the event stays "in the air"
    int source = -1;     // -1 = player, SOURCE_CAMERA, otherwise enemy id
    bool processed = false;
};
