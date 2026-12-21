#pragma once

#include "core/Rgba.h"

#include <algorithm>
#include <cmath>

struct Impact {
    double x, y;
    double age = 0;
    double height01 = 0.52;

    Impact(double x_, double y_) : x(x_), y(y_) {}
};

enum class Fragment { None, Stone, Splinter, Spark, Fibre, Water };

struct Particle {
    Fragment fragment = Fragment::None;
    double x, y, vx, vy;
    double vz = 0;
    double height01 = 0.3;
    double life;
    double age = 0;
    RGBA color;
    int size;
    double gravity = 0;       // pulls height01 down (units per second squared)
    bool blood = false;       // a droplet: drawn as a streak, and it stains the floor where it lands
    bool dust = false;        // a soft puff of dust that swells and fades where a round struck (#121)
    double floorAt = 0;       // height of the ground under it: -1 on the street seen from an upper floor (no stain)
    bool solid = false;       // a chip, splinter, spark or shard: bounces off walls, falls, lands and rests
    bool spark = false;       // a solid spark: dies where it lands instead of resting
    bool bounced = false;     // has touched the ground once already
    bool rested = false;      // has come to rest on the ground

    Particle(double x_, double y_, double vx_, double vy_, double life_, RGBA color_, int size_)
        : x(x_), y(y_), vx(vx_), vy(vy_), life(life_), color(color_), size(size_) {}
};

// A solid particle meeting the ground at `ground`: a spark dies there; anything else bounces once with a quarter
// of its fall and comes to rest on the next contact. Returns true at the moment it comes to rest.
inline bool landSolid(Particle& p, double ground) {
    if (p.rested || p.vz > 0 || p.height01 > ground + 0.01) {
        return false;
    }
    if (p.spark) {
        p.height01 = ground;
        p.age = p.life;
        return false;
    }
    p.height01 = ground + 0.005;
    if (!p.bounced) {
        p.bounced = true;
        p.vz = -p.vz * 0.25;
        p.vx *= 0.4;
        p.vy *= 0.4;
        if (p.vz < 0.05) {   // too slow to lift off again: it just settles
            p.vz = 0;
            p.vx = p.vy = 0;
            p.gravity = 0;
            p.rested = true;
            return true;
        }
        return false;
    }
    p.vz = 0;
    p.vx = p.vy = 0;
    p.gravity = 0;
    p.rested = true;
    return true;
}

// The hurt cue's shape on screen (#852): a soft glow along the picture's edge on the side the hit came from.
namespace hurtcue {

// Where a bearing relative to the view (0 = ahead = up, + = right) meets the edge of a w by h screen, pulled
// `inset` back toward the middle.
inline void edgePoint(double rel, double w, double h, double inset, double& x, double& y) {
    const double dx = std::sin(rel), dy = -std::cos(rel);
    const double k = std::min(w * 0.5 / std::max(1e-9, std::fabs(dx)), h * 0.5 / std::max(1e-9, std::fabs(dy)));
    x = w * 0.5 + dx * (k - inset);
    y = h * 0.5 + dy * (k - inset);
}

// Strength across the glow: full on the bearing (t = 0), fading smoothly to nothing at its ends (t = -1 and 1).
inline double fade(double t) {
    const double c = std::cos(std::clamp(t, -1.0, 1.0) * 1.57079632679489661923);
    return c * c;
}

} // namespace hurtcue

// Enemy gunfire marker on the minimap.
struct Ping {
    double x, y;
    double age = 0;

    Ping(double x_, double y_) : x(x_), y(y_) {}
};

// The last stretch of a player round's streak, left in the world for a moment after the round has struck or
// run out (a round crosses a room in one frame, so without this a close shot would show no streak at all).
// `x, y, h` is where the round ended, `len` how far back along `angle` the streak reaches, `tailH` the height
// there; `fromGun` when the tail is the muzzle itself.
struct SpentStreak {
    double x = 0, y = 0, h = 0.5;
    double angle = 0, len = 0, tailH = 0.5;
    bool fromGun = false;
    float alpha = 1.0f;
    double age = 0;
    double life = 0.10;
};

// Thrown utility: slides along the floor with a little bounce, then goes
// off when the fuse runs out (frag blast, flashbang, or a noise decoy that
// keeps beeping for a while).
struct Grenade {
    double x, y, vx, vy;
    double h = 0.45;   // height as a fraction of wall height
    double vh = 0.9;
    double fuse;
    int kind = 0;      // loadout::UtilType
    double active = 0; // decoys: seconds of noise left
    double beepT = 0;
    bool warned = false;  // an enemy has shouted about it
    bool enemy = false;   // thrown by a soldier (#95): it kills you as an enemy grenade, and the men it kills are nobody's
    double stepAcc = 0;   // time not yet simulated (the flight runs in fixed bal::GRENADE_STEP steps)
    int door = -1;        // breach charge: the door it is stuck on (it does not fly)
    int toLevel = -1;     // in through an upper window from the street: the floor it goes on in (updateGrenades)
    double clunkT = 0;    // s until this grenade may clunk audibly again (updateGrenades)
    // C08a: the body's tumble for the OGRE world sprite (worldsprites::utility). The axis is fixed at the throw so a
    // bounce does not flip it; the turn runs at 9 rad/s while in the air and eases back to upright once at rest
    // (on the ground or on a prop's top). The legacy sprite keeps its own roll.
    double spin = 0;
    double spinHeading = 0;
    bool spinAxisSet = false;

    Grenade(double x_, double y_, double vx_, double vy_, double fuse_)
        : x(x_), y(y_), vx(vx_), vy(vy_), fuse(fuse_) {}
};
