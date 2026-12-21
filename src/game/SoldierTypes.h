#pragma once

// Plain data that describes how a soldier figure looks and is posed. Kept apart from Game.h so that the
// renderer (gfx/SoldierGpu) can use these types without depending on the Game class.

#include "core/Rgba.h"
#include "gfx/Model3D.h"

// How a soldier is drawn (enemies and the third-person player).
struct SoldierLook {
    RGBA uniform, uniformDark, pants, vest, helmet, gear, skin;
    int helmetStyle = 0;   // cosmetics::HelmetStyle
    int nvgType = 0;       // 0 none, otherwise a mounted night-vision set
    bool nvgDown = false;  // tubes flipped down over the eyes
    int face = 0;          // cosmetics::faceName: 0 bare .. 4 face paint
    int pack = 0;          // cosmetics::packName: 0 assault .. 3 none
    bool hostile = false;  // wears the enemy side's shoulder flag instead of yours
};

struct SoldierPose {
    bool armed = true;     // false: arms hang loose, no rifle
    bool handsUp = false;  // both hands raised (holding the fast rope)
    double x = 0;
    double feetY = 0;
    double height = 100;   // pixels, feet to helmet top
    int dir = 1;           // +1: the soldier faces screen-right
    double front = 1;      // cos(facing vs camera): 1 facing us, -1 facing away
    double walk = 0;       // gait phase: one cycle is two steps (see gaitRate)
    double speed01 = 0;
    double stepRight = 0, stepForward = 1;
    void strideDirection(double vx, double vy, double facing) {
        const double speed = std::hypot(vx, vy);
        if (speed < 1e-5) return;
        const double ahead = std::cos(facing) * vx + std::sin(facing) * vy;
        // Backpedalling already reverses the gait clock.
        const double signedSpeed = ahead < -.3 * speed ? -speed : speed;
        stepForward = ahead / signedSpeed;
        stepRight = (std::cos(facing) * vy - std::sin(facing) * vx) / signedSpeed;
    }
    double run = 0;        // 0 walking .. 1 running: longer, higher strides, leaning in, arms pumping
    double idle = 0;       // seconds, offset per soldier: breathing, sway and shifting weight off the rifle
    double raise = 0;      // 0 low ready, 1 shouldered
    bool muzzle = false;
    int brightness = 230;
    bool flash = false;
    double shadowDx = 0, shadowDy = 0;   // where the sun throws the shadow, in pixels from the feet
    int shadowA = 0;                     // its opacity (0: just the soft blob underfoot)
    double aimX = -1;      // screen point the weapon points at (back view)
    double aimY = -1;
    double crouch = 0;     // 0..1: hips down, knees bent, leaning into it
    double lean = 0;       // -1..1: the upper body tilts left / right
    double aimPitch = 0;   // radians up of the shouldered rifle
    int weapon = 0;        // 0 rifle, 1 machine gun, 2 scoped sniper rifle (EnemyType)
    double alpha = 1;      // 0..1 opacity of the figure (a body fading out before it is cleared)
    const m3::V3* rag = nullptr;   // a body: rag::POINT_COUNT joints in model space (ragdollToModel) instead of a pose
    int maxDetail = 2;     // the most detail it may be drawn with (close-up detail only for the nearest soldiers)
};
