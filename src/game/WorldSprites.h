#pragma once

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

inline void utility(w3d::MeshData& m, float x, float y, float z, int kind, double yaw, float blink) {
    const bool frag = kind == loadout::UTIL_FRAG;
    const uint32_t colour = frag ? 0x4e5938 : kind == loadout::UTIL_FLASH ? 0xa7a8a2 :
                            kind == loadout::UTIL_DECOY ? 0x52583b : 0x747b72;
    if (frag) m.ellipsoid(x, y, z + 4, 3.8f, 3.8f, 4, 10, 6, colour, w3d::kPlastic);
    else m.cylinder(x, y, z, z + 8, 3, 10, colour, w3d::kPlastic);
    m.cylinder(x, y, z + 3, z + 4, frag ? 3.9f : 3.1f, 10,
               kind == loadout::UTIL_SMOKE ? 0xdee0da : 0x32362e, w3d::kPlastic);
    m.cylinder(x, y, z + 7.8f, z + 9.5f, 1.6f, 8, 0x45483d, w3d::kPlastic);
    if (blink > 0)
        w3d::billboard(m, x, y, z + 9.5f, 2, 1.5f, yaw, kind == loadout::UTIL_FLASH ? 0xffffdd : 0xff4528, blink);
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
        utility(m, g.x, g.y, floorZ + float(g.h * cfg::WALL_WORLD_HEIGHT), g.kind, yaw, fuseLight(g, time));
}
}
