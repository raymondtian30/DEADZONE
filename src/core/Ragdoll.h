#pragma once

// A dead soldier's body as a physics skeleton: point masses joined by bones (Verlet integration), falling under
// gravity, kept out of walls and on top of whatever is under them, until everything is still and the body freezes.
// The game supplies the world through World (floor height, solid test); the renderer reads the points as joints.
// Units are world units (43 per metre), z up. Platform independent: no raylib, no gfx.
namespace rag {

struct P3 {
    double x = 0, y = 0, z = 0;
};

enum Joint {
    HEAD, NECK, CHEST, PELVIS,
    L_SHOULDER, R_SHOULDER, L_ELBOW, R_ELBOW, L_HAND, R_HAND,
    L_HIP, R_HIP, L_KNEE, R_KNEE, L_FOOT, R_FOOT,
    GUN_BUTT, GUN_MUZZLE,   // the dropped rifle: two points of its own, not held
    POINT_COUNT
};

struct World {
    virtual double floorAt(double x, double y) const = 0;         // the height you would stand at over (x, y)
    virtual bool solid(double x, double y, double z) const = 0;   // (x, y) is inside something taller than z
    virtual ~World() = default;
};

struct Ragdoll {
    bool active = false;
    bool asleep = false;
    P3 p[POINT_COUNT];
    P3 prev[POINT_COUNT];
    double stillT = 0;   // seconds every point has been (nearly) still
    double awakeT = 0;   // seconds awake since the last push (a body never twitches for ever)
    double acc = 0;      // time not yet stepped
    double tall = 88.4;  // soles to helmet top (sets the bone lengths)
    bool fresh = false;  // just started: points that begin inside a wall are pulled out first

    // The standing (or crouched, 0..1) body at its feet (x, y) on a floor at height z, facing `facing` (radians,
    // world), `tall` from the soles to the top of the helmet. The legs start to buckle at once.
    void start(double x, double y, double z, double facing, double tall, double crouch);
    // A change of velocity (units a second) at one point, or at every point. Wakes the body.
    void push(int joint, double vx, double vy, double vz);
    void pushAll(double vx, double vy, double vz);
    // Advance by dt seconds, in fixed substeps.
    void step(double dt, const World& w);
    P3 pelvis() const { return p[PELVIS]; }

    static constexpr double kSubstep = 1.0 / 120.0;
    static constexpr double kGravity = 9.8 * 43.0;
};

} // namespace rag
