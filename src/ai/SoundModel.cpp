#include "ai/SoundModel.h"

#include <algorithm>
#include <cmath>

#include "core/Balance.h"

namespace sound {

const char* label(Category c) {
    switch (c) {
        case Category::Footstep: return "FOOTSTEPS";
        case Category::Reload: return "RELOADING";
        case Category::Gunfire: return "GUNFIRE";
        case Category::SuppressedFire: return "SUPPRESSED FIRE";
        case Category::Explosion: return "EXPLOSION";
        case Category::Door: return "DOOR";
        case Category::DeathCry: return "DEATH CRY";
        case Category::Voice: return "VOICE";
        case Category::Impact: return "IMPACT";
        case Category::Decoy: return "DECOY";
    }
    return "";
}

bool alarming(Category c) {
    return c == Category::Gunfire || c == Category::Explosion;
}

double freeFieldDb(double db, double distance) {
    double d = std::max(distance, bal::REF_DIST);
    return db - bal::FALLOFF_DB_PER_DECADE * std::log10(d / bal::REF_DIST);
}

double audibleRadius(double db, double thresholdDb) {
    if (db <= thresholdDb) {
        return bal::REF_DIST;
    }
    return bal::REF_DIST * std::pow(10.0, (db - thresholdDb) / bal::FALLOFF_DB_PER_DECADE);
}

double directDb(double db, double distance, int walls, int closedDoors) {
    double loss = std::min(bal::OCCLUSION_MAX_DB, walls * bal::WALL_LOSS_DB + closedDoors * bal::DOOR_LOSS_DB);
    return freeFieldDb(db, distance) - loss;
}

} // namespace sound
