#pragma once

// Spent cases thrown from the gun in hand (#152). Each gun has an ejection port on its model (gunmodel::Result::eject)
// and throws its cases its own way: right and up from an AR, right and a little forward from an AK, straight down from
// a P90, from behind the grip on a bullpup; a revolver keeps them in its cylinder. The cases live in view space
// (metres, x right, y up, z forward), fall under gravity, spin, and swing the other way when the camera turns, so they
// stay where they are in the world. A small pool: several are in the air at once in automatic fire.
// Platform independent.

#include "core/Balance.h"
#include "core/Weapons.h"
#include <array>
#include <cmath>

namespace brass {

enum class Kind { None, Pistol, Rifle, Long, Shell };

// The size of a case of each kind: length and diameter in metres.
inline double length(Kind k) {
    switch (k) {
        case Kind::Pistol: return 0.020;
        case Kind::Rifle: return 0.045;
        case Kind::Long: return 0.070;
        case Kind::Shell: return 0.065;
        default: return 0;
    }
}
inline double diameter(Kind k) { return k == Kind::Shell ? 0.020 : k == Kind::Long ? 0.012 : 0.0095; }

// How a gun throws its cases: which kind, the direction in the gun's model frame (x right, y up, z along the bore),
// how fast (m/s), and where its port sits along the bore when it is not the usual place ahead of the grip (cm; NAN
// keeps the model's).
struct Port {
    Kind kind = Kind::Rifle;
    double dx = 1, dy = 0.5, dz = -0.2;
    double speed = bal::BRASS_SPEED;
    double portZ = NAN, portY = NAN;
};

inline Port port(int weapon) {
    using namespace loadout;
    Port p;
    const WeaponDef& d = def(weapon);
    switch (d.style) {
        case GunStyle::Revolver: p.kind = Kind::None; return p;
        case GunStyle::Shotgun: p.kind = Kind::Shell; p.speed *= 0.6; break;
        case GunStyle::Pistol:
        case GunStyle::MachinePistol: p.kind = Kind::Pistol; p.dx = 0.8; p.dy = 0.9; p.dz = -0.15; p.speed *= 0.75; break;
        case GunStyle::Smg: p.kind = Kind::Pistol; p.speed *= 0.85; break;
        case GunStyle::Sniper:
        case GunStyle::Lmg: p.kind = Kind::Long; break;
        default: break;
    }
    const int cal = traits(weapon).calibre;
    if (cal == 5 || cal == 10 || cal == 11 || cal == 12) p.kind = Kind::Long;   // .308, 7.62x54R, .338, .50
    switch (weapon) {
        case AK: case AKM: case RPK: case SAIGA12: case SVD:
            p.dx = 1; p.dy = 0.3; p.dz = 0.3;   // the AK throws them right and forward
            break;
        case AUG:   // bullpup: the port is behind the grip, by the cheek
            p.dz = -0.05;
            p.portZ = -22;
            break;
        case P90:   // straight down through the stock, behind the grip
            p.dx = 0.05; p.dy = -1; p.dz = 0.05;
            p.speed *= 0.5;
            p.portZ = -18;
            p.portY = -4;
            break;
        default: break;
    }
    return p;
}

struct Case {
    double x = 0, y = 0, z = 0;      // view space, metres
    double vx = 0, vy = 0, vz = 0;   // metres per second
    double spin = 0, angle = 0;      // radians per second, radians (the case's turn in the picture)
    double age = 1e9;
    int bounces = 0;                 // floor contacts so far; 2 or more: resting on the ground
    Kind kind = Kind::None;
    bool live() const {
        const double life = bal::BRASS_LIFE + (bounces > 0 ? bal::BRASS_GROUND_LIFE : 0.0);
        return kind != Kind::None && age < life;
    }
};

class Pool {
  public:
    std::array<Case, bal::BRASS_POOL> cases{};

    // A case thrown from view point (x, y, z) along unit view direction (dx, dy, dz); r1..r3 are random 0..1.
    void spawn(Kind kind, double x, double y, double z, double dx, double dy, double dz, double speed, double r1,
               double r2, double r3) {
        if (kind == Kind::None) return;
        Case* slot = &cases[0];
        for (Case& c : cases) {   // a free slot, else the oldest
            if (!c.live()) { slot = &c; break; }
            if (c.age > slot->age) slot = &c;
        }
        const double s = speed * (0.85 + 0.3 * r1);
        *slot = Case{};
        slot->kind = kind;
        slot->x = x; slot->y = y; slot->z = z;
        slot->vx = dx * s + (r2 - 0.5) * 0.4;
        slot->vy = dy * s + (r3 - 0.5) * 0.4;
        slot->vz = dz * s + (r1 - 0.5) * 0.3;
        slot->spin = (14 + 10 * r2) * (r3 < 0.5 ? -1 : 1);
        slot->angle = r1 * 6.2831853;
        slot->age = 0;
    }

    // Moves them on: gravity (world down, seen from a view pitched up by `pitch`), and the view turning by dYaw
    // (to the right) and dPitch (up) since the last step, which swings the cases the other way. With `floorDrop`
    // (metres from the eye down to the floor; NAN for none) they bounce on the floor, lose spin and come to rest.
    void step(double dt, double pitch, double dYaw, double dPitch, double floorDrop = NAN) {
        const double cy = std::cos(dYaw), sy = std::sin(dYaw), cp = std::cos(dPitch), sp = std::sin(dPitch);
        const double cpitch = std::cos(pitch), spitch = std::sin(pitch);
        const bool hasFloor = !std::isnan(floorDrop);
        for (Case& c : cases) {
            if (!c.live()) continue;
            if (dYaw != 0) {
                const double x = c.x * cy - c.z * sy, z = c.x * sy + c.z * cy;
                const double vx = c.vx * cy - c.vz * sy, vz = c.vx * sy + c.vz * cy;
                c.x = x; c.z = z; c.vx = vx; c.vz = vz;
            }
            if (dPitch != 0) {
                const double y = c.y * cp - c.z * sp, z = c.y * sp + c.z * cp;
                const double vy = c.vy * cp - c.vz * sp, vz = c.vy * sp + c.vz * cp;
                c.y = y; c.z = z; c.vy = vy; c.vz = vz;
            }
            if (hasFloor && c.bounces >= 2) {
                // Resting on the floor: no more motion, just stay on the plane below the eye.
                c.age += dt;
                const double over = -(c.y * cpitch + c.z * spitch) - floorDrop;
                c.y -= over * cpitch;
                c.z -= over * spitch;
                continue;
            }
            c.vy -= bal::BRASS_GRAVITY * cpitch * dt;
            c.vz -= bal::BRASS_GRAVITY * spitch * dt;
            c.x += c.vx * dt;
            c.y += c.vy * dt;
            c.z += c.vz * dt;
            c.angle += c.spin * dt;
            c.age += dt;
            if (!hasFloor) continue;
            // World-vertical is (0, cos pitch, sin pitch) in view space; the floor is floorDrop below the eye.
            const double over = -(c.y * cpitch + c.z * spitch) - floorDrop;
            if (over <= 0) continue;
            c.y += over * cpitch;
            c.z += over * spitch;
            const double vn = c.vy * cpitch + c.vz * spitch;   // world-vertical speed, up positive
            if (vn >= 0) continue;
            c.bounces++;
            if (c.bounces >= 2) {
                c.vx = c.vy = c.vz = 0;
                c.spin = 0;
                continue;
            }
            const double hy = c.vy - vn * cpitch, hz = c.vz - vn * spitch;   // horizontal part of the velocity
            c.vx *= bal::BRASS_SKID;
            c.vy = -bal::BRASS_BOUNCE * vn * cpitch + hy * bal::BRASS_SKID;
            c.vz = -bal::BRASS_BOUNCE * vn * spitch + hz * bal::BRASS_SKID;
            c.spin *= 0.5;
        }
    }

    int alive() const {
        int n = 0;
        for (const Case& c : cases) n += c.live() ? 1 : 0;
        return n;
    }
    void clear() { cases.fill(Case{}); }
};

} // namespace brass
