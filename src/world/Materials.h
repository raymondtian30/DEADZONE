#pragma once

#include "world/MapLayout.h"

// What the stuff in the world is made of, as far as bullets care.
namespace materials {

// Penetration cost per world unit of thickness. A round carries a "power"
// (see loadout::penetration) and loses thickness x resist of it passing
// through; walls it cannot afford stop it. Reference thicknesses: outer
// walls 30, inner walls 22, crates 90.
inline double resist(WallMat m) {
    switch (m) {
        case WallMat::Concrete: return 2.4;
        case WallMat::Brick: return 1.6;
        case WallMat::Plaster: return 0.8;     // drywall
        case WallMat::Rack: return 0.4;        // open steel shelving
        case WallMat::Container: return 1.2;   // thin steel plate, big hollow box
        case WallMat::Crate: return 0.5;
        case WallMat::Car: return 1.0;
        case WallMat::Sandbag: return 3.0;
        case WallMat::Desk: return 0.5;
        case WallMat::Planter: return 1.5;
        case WallMat::Barrier: return 2.4;
        case WallMat::Lamp: return 1.2;
        case WallMat::Barrel: return 1.0;
        case WallMat::Dumpster: return 1.4;
        case WallMat::Hedge: return 0.15;      // leaves: hides you, does not stop anything
    }
    return 1.0;
}

// Wooden door.
inline constexpr double kDoorResist = 0.8;

// A round that would have less than this fraction of its power left is stopped.
inline constexpr double kMinPowerLeft = 0.15;

} // namespace materials
