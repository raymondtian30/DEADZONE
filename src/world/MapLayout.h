#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/MathUtil.h"
#include "world/Door.h"
#include "world/Geometry.h"

// Surface look of a wall block (raycaster material).
enum class WallMat : uint8_t { Concrete, Brick, Plaster, Rack, Container, Crate };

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
    std::vector<uint8_t> wallTint;   // per-wall colour variant (containers)
    std::vector<Door> doors;
    ZoneType baseZone = ZoneType::Street;
    std::vector<Zone> zones;         // painted in order over baseZone
    std::vector<Vec2> chokepoints;   // doorways / gaps: ambush targets
    Vec2 spawn{0, 0};                // player insertion point
};
