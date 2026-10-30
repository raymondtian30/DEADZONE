#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/MathUtil.h"
#include "world/Door.h"
#include "world/Geometry.h"

// Surface look of a wall block (raycaster material).
enum class WallMat : uint8_t {
    Concrete, Brick, Plaster, Rack, Container, Crate, Car, Sandbag, Desk, Planter, Barrier,
    Lamp, Barrel, Dumpster, Hedge, Cardboard, Cooler
};

// wallTint bit: exterior wall with a row of windows.
inline constexpr uint8_t kTintWindows = 0x10;

// Floor paint (decals) on a PAINT_CELL grid.
enum Paint : uint8_t {
    kPaintNone = 0,
    kPaintWhite,     // road / parking lines
    kPaintYellow,    // centre lines, warehouse lanes
    kPaintCarpetBlue,
    kPaintCarpetSand,
    kPaintStain,     // oil / water stain
    kPaintHazard,    // yellow-black stripes
};
inline constexpr int PAINT_CELL = 16;

// What a floor area is: decides floor / ceiling / sky and wall lighting.
enum class ZoneType : uint8_t { Interior, Warehouse, Street, Courtyard, Yard };

inline bool outdoor(ZoneType z) {
    return z == ZoneType::Street || z == ZoneType::Courtyard || z == ZoneType::Yard;
}

struct Zone {
    IRect r;
    ZoneType type;
};

// Everything a map generator produces.
struct MapLayout {
    std::string name;
    std::vector<IRect> walls;
    std::vector<WallMat> wallMat;   // parallel to walls
    std::vector<uint8_t> wallTint;   // per-wall colour variant / kTintWindows
    std::vector<float> wallHeight;   // 1 = floor to ceiling; less = low cover
    std::vector<Door> doors;
    ZoneType baseZone = ZoneType::Street;
    std::vector<Zone> zones;         // painted in order over baseZone
    std::vector<Vec2> chokepoints;   // doorways / gaps: ambush targets
    Vec2 spawn{0, 0};                // player insertion point
    std::vector<uint8_t> paint;      // Paint per PAINT_CELL cell (row-major)
};
