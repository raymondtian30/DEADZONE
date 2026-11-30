#pragma once

#include "world/MapLayout.h"

// What the stuff in the world is made of, as far as bullets care.
namespace materials {

// Penetration cost per world unit of thickness. A round carries a "power"
// (see loadout::penetration) and loses thickness x resist of it passing
// through; walls it cannot afford stop it. Reference thicknesses: outer
// walls 30, inner walls 22, crates 90.
inline constexpr double kCabinetResist = 1.2;   // a steel filing cabinet (WallMat::Desk with kTintCabinet)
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
        case WallMat::Cardboard: return 0.2;
        case WallMat::Cooler: return 0.5;
        case WallMat::Water: return 0.0;       // you can shoot over it
        case WallMat::Rock: return 4.0;        // solid stone: nothing goes through a boulder
        case WallMat::Tree: return 1.4;        // a trunk
    }
    return 1.0;
}

// Hit points of a prop; 0 means it cannot be destroyed. Shots, blasts and
// bursting neighbours wear it down, and at zero it is gone for the rest of the map.
inline float hitPoints(WallMat m) {
    switch (m) {
        case WallMat::Crate: return 70;
        case WallMat::Barrel: return 30;
        case WallMat::Desk: return 120;
        case WallMat::Cardboard: return 14;
        case WallMat::Cooler: return 25;
        case WallMat::Car: return 500;   // bullets wear a car down too; at zero it burns out and stays as a wreck
        default: return 0;
    }
}

// Red drums (wall tint 0) are full of something that burns.
inline bool explosive(WallMat m, uint8_t tint) {
    return m == WallMat::Barrel && tint == 0;
}

// Wooden door.
inline constexpr double kDoorResist = 0.8;

// A round that would have less than this fraction of its power left is stopped.
inline constexpr double kMinPowerLeft = 0.15;

} // namespace materials
