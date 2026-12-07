#pragma once

#include <algorithm>
#include <cmath>

#include "core/Inventory.h"
#include "effects/Effects.h"
#include "entities/Entities.h"
#include "gfx/WorldBillboard.h"
#include "world/Door.h"

namespace worldsprites {
// Shared with the existing dynamic door submission.
void doors(w3d::MeshData& mesh, const std::vector<Door>& doors, float floorZ);

inline float fuseLight(const Grenade& g, double time) {
    if (g.kind == loadout::UTIL_SMOKE) return 0;
    if (g.kind == loadout::UTIL_FLASH) return g.fuse < 0.35 ? 0.8f : 0;
    if (g.kind == loadout::UTIL_DECOY) return g.fuse <= 0 && std::sin(time * 14) > 0 ? 1 : 0;
    return g.fuse < 0.8 ? (std::sin(time * 28) > 0 ? 1 : 0) : (std::sin(time * 8) > 0.6 ? 0.8f : 0);
}

// C08: a thrown utility tumbles end over end while airborne at the legacy sprite's rate (9 rad/s) about an axis fixed
// at the throw, and eases back upright over about 0.15 s once it rests (on the ground or on a prop's top: the
// trajectory preview's rest test). Advanced with the flight (Game::stepGrenadeBody).
inline bool resting(const Grenade& g, double ground) {
    return g.h <= ground + 0.01 && std::fabs(g.vh) < 0.2 && std::hypot(g.vx, g.vy) < 3;
}

inline void spinStep(Grenade& g, double ground, double dt) {
    if (!g.spinAxisSet) {
        g.spinHeading = std::atan2(g.vy, g.vx);
        g.spinAxisSet = true;
    }
    if (!resting(g, ground)) {
        g.spin += 9 * dt;
        return;
    }
    const double twoPi = 6.283185307179586;
    const double d = std::round(g.spin / twoPi) * twoPi - g.spin;
    const double step = 3.141592653589793 / 0.15 * dt;
    g.spin += std::max(-step, std::min(step, d));
}

inline double tumble(const Grenade& g) { return g.spin; }

// The body turned by `roll` about its middle, round the level axis across `heading` (the way it flies), so it
// tumbles forward. The fuse light stays a camera-facing card, placed on the turned top.
inline void utility(w3d::MeshData& m, float x, float y, float z, int kind, double yaw, float blink, double roll = 0,
                    double heading = 0) {
    if (kind == loadout::UTIL_BREACH) {   // a flat tan block, black strap, red cap; it sits still on its door
        m.box(x - 5, y - 3.5f, z, x + 5, y + 3.5f, z + 3, 0x8a7656, w3d::kPlastic);
        m.box(x - 1.2f, y - 3.7f, z - 0.1f, x + 0.6f, y + 3.7f, z + 3.1f, 0x1c1c1a, w3d::kPlastic);
        m.cylinder(x + 3, y, z + 3, z + 4.5f, 0.9f, 8, 0xaa1e1c, w3d::kPlastic);
        if (blink > 0) w3d::billboard(m, x + 3, y, z + 5, 2, 1.5f, yaw, 0xff4528, blink);
        return;
    }
    const bool frag = kind == loadout::UTIL_FRAG;
    const uint32_t colour = frag ? 0x4e5938 : kind == loadout::UTIL_FLASH ? 0xa7a8a2 :
                            kind == loadout::UTIL_DECOY ? 0x52583b : 0x747b72;
    const size_t first = m.v.size();
    if (frag) m.ellipsoid(x, y, z + 4, 3.8f, 3.8f, 4, 10, 6, colour, w3d::kPlastic);
    else m.cylinder(x, y, z, z + 8, 3, 10, colour, w3d::kPlastic);
    m.cylinder(x, y, z + 3, z + 4, frag ? 3.9f : 3.1f, 10,
               kind == loadout::UTIL_SMOKE ? 0xdee0da : 0x32362e, w3d::kPlastic);
    m.cylinder(x, y, z + 7.8f, z + 9.5f, 1.6f, 8, 0x45483d, w3d::kPlastic);
    // Rodrigues rotation about the axis (-sin h, cos h, 0) through the body's middle.
    const double ax = -std::sin(heading), ay = std::cos(heading), c = std::cos(roll), s = std::sin(roll);
    const float cz = z + 4.75f;
    auto turn = [&](float& px, float& py, float& pz) {
        const double vx = px, vy = py, vz = pz, d = ax * vx + ay * vy;
        const double kx = ay * vz, ky = -ax * vz, kz = ax * vy - ay * vx;   // axis x v
        px = float(vx * c + kx * s + ax * d * (1 - c));
        py = float(vy * c + ky * s + ay * d * (1 - c));
        pz = float(vz * c + kz * s);
    };
    float tx = 0, ty = 0, tz = 9.5f - 4.75f;
    if (roll != 0) {
        for (size_t i = first; i < m.v.size(); ++i) {
            w3d::Vert& v = m.v[i];
            float px = v.x - x, py = v.y - y, pz = v.z - cz;
            turn(px, py, pz);
            v.x = x + px;
            v.y = y + py;
            v.z = cz + pz;
            turn(v.nx, v.ny, v.nz);
        }
        turn(tx, ty, tz);
    }
    if (blink > 0)
        w3d::billboard(m, x + tx, y + ty, cz + tz, 2, 1.5f, yaw, kind == loadout::UTIL_FLASH ? 0xffffdd : 0xff4528, blink);
}

// Stage objectives: a briefcase (until taken) and a crate of weapons that blinks once a charge is set; a section's goal
// is a laptop or a radio relay (#97).
inline void objectives(w3d::MeshData& m, const std::vector<Objective>& list, double time) {
    for (const Objective& o : list) {
        if (o.done || o.carried) continue;
        const float x = float(o.x), y = float(o.y);
        if (o.kind == 3) {
            // A section's laptop (#97) on a field case: the base, the lid up, its screen lit.
            m.box(x-12, y-9, 0, x+12, y+9, 10, 0x3a3e34, w3d::kPlastic, 0, false);
            m.box(x-8, y-6, 10, x+8, y+6, 11, 0x24262a, w3d::kPlastic);
            m.box(x-8, y+5, 11, x+8, y+6, 22, 0x24262a, w3d::kPlastic);
            m.box(x-7, y+4.8f, 12, x+7, y+5, 21, 0x5adc82, w3d::kPlastic, 1.f);
        } else if (o.primary) {
            // A section's radio relay (#97): a cabinet with a mast; it blinks once a charge is set.
            m.box(x-10, y-8, 0, x+10, y+8, 26, 0x60646a, w3d::kPlastic, 0, false);
            m.box(x-1, y-1, 26, x+1, y+1, 70, 0x8a8e92, w3d::kPlastic);
            m.box(x-3, y-8.2f, 18, x+3, y-8, 20, 0xff3020, w3d::kPlastic, o.fuse >= 0 && std::sin(time * 20) > 0 ? 1.f : 0.2f);
        } else if (o.kind == 1) {
            m.box(x-7, y-5, 0, x+7, y+5, 5, 0x2a2c30, w3d::kPlastic, 0, false);
            m.box(x-1.5f, y-5.2f, 2.5f, x+1.5f, y+5.2f, 3.5f, 0xc8a040, w3d::kPlastic);
        } else {
            m.box(x-14, y-10, 0, x+14, y+10, 12, 0x4a5a34, w3d::kPlastic, 0, false);
            m.box(x-14.2f, y-10.2f, 6, x+14.2f, y+10.2f, 7.5f, 0xc8c060, w3d::kPlastic);
            if (o.fuse >= 0) m.box(x-3, y-3, 12, x+3, y+3, 15, 0xff3020, w3d::kPlastic, std::sin(time * 20) > 0 ? 1.f : 0.f);
        }
    }
}

inline void append(w3d::MeshData& m, const std::vector<ItemDrop>& drops, const std::vector<Grenade>& grenades,
                   float floorZ, double yaw, double time) {
    for (const ItemDrop& it : drops) {
        const float x = it.x, y = it.y, z = floorZ;
        switch (static_cast<inv::Kind>(it.kind)) {
        case inv::Kind::Mag:
            m.box(x-4, y-2, z, x+4, y+2, z+3, 0x303238, w3d::kPlastic, 0, false);
            m.box(x-3.6f, y-1.3f, z+3, x-1, y+1.3f, z+3.7f, 0xbea046, w3d::kPlastic);
            break;
        case inv::Kind::Box:
            m.box(x-5, y-4, z, x+5, y+4, z+5, 0x54603a, w3d::kPlastic, 0, false);
            m.box(x-5.1f, y-4.1f, z+3, x+5.1f, y+4.1f, z+4, 0xd2be5a, w3d::kPlastic);
            break;
        case inv::Kind::Medkit:
            m.box(x-5, y-4, z, x+5, y+4, z+4, 0xeeeeec, w3d::kPlastic, 0, false);
            m.box(x-1, y-3, z+4, x+1, y+3, z+4.2f, 0xc81e1e, w3d::kPlastic);
            m.box(x-3, y-1, z+4, x+3, y+1, z+4.25f, 0xc81e1e, w3d::kPlastic);
            break;
        default:
            utility(m, x, y, z, it.util, yaw, 0);
        }
    }
    for (const Grenade& g : grenades)
        utility(m, g.x, g.y, floorZ + float(g.h * cfg::WALL_WORLD_HEIGHT), g.kind, yaw, fuseLight(g, time),
                tumble(g), g.spinHeading);
}
}
