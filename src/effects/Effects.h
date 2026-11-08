#pragma once

#include "core/Rgba.h"

struct Impact {
    double x, y;
    double age = 0;
    double vSpread = 0;
    double height01 = 0.52;
    bool fromPlayer = false;

    Impact(double x_, double y_) : x(x_), y(y_) {}
    Impact(double x_, double y_, double vSpread_)
        : x(x_), y(y_), vSpread(vSpread_), fromPlayer(true) {}
};

struct Particle {
    double x, y, vx, vy;
    double vz = 0;
    double height01 = 0.3;
    double life;
    double age = 0;
    RGBA color;
    int size;
    double gravity = 0;       // pulls height01 down (units per second squared)
    bool blood = false;       // a droplet: drawn as a streak, and it stains the floor where it lands
    double floorAt = 0;       // height of the ground under it: -1 on the street seen from an upper floor (no stain)

    Particle(double x_, double y_, double vx_, double vy_, double life_, RGBA color_, int size_)
        : x(x_), y(y_), vx(vx_), vy(vy_), life(life_), color(color_), size(size_) {}
};

// Enemy gunfire marker on the minimap.
struct Ping {
    double x, y;
    double age = 0;

    Ping(double x_, double y_) : x(x_), y(y_) {}
};

// Screen-space tracer (muzzle -> crosshair) spawned when the player fires.
// Endpoints are in scene space, i.e. inside the lean-roll transform.
struct Tracer {
    double s1x = 0, s1y = 0, s2x = 0, s2y = 0;
    double age = 0;
    double life = 0.12;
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
    double stepAcc = 0;   // time not yet simulated (the flight runs in fixed bal::GRENADE_STEP steps)
    int toLevel = -1;     // in through an upper window from the street: the floor it goes on in (updateGrenades)

    Grenade(double x_, double y_, double vx_, double vy_, double fuse_)
        : x(x_), y(y_), vx(vx_), vy(vy_), fuse(fuse_) {}
};
