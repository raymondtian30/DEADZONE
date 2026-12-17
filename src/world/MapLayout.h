#pragma once

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "core/Config.h"
#include "core/MathUtil.h"
#include "core/Objectives.h"
#include "world/Door.h"
#include "world/Geometry.h"

// Surface look of a wall block (raycaster material).
enum class WallMat : uint8_t {
    Concrete, Brick, Plaster, Rack, Container, Crate, Car, Sandbag, Desk, Planter, Barrier,
    Lamp, Barrel, Dumpster, Hedge, Cardboard, Cooler, Water,
    Rock,   // boulders, outcrops and the mountain walls round the outside of a map
    Tree    // a tree trunk (the canopy is drawn over it; only the trunk blocks)
};

// wallTint bits 0..2 on a building's outer wall (brick, concrete or plaster): the building's look, 1..7, a colour of
// that material shared by the whole shell so each building reads as one, different from its neighbours (0: none).
inline constexpr uint8_t kTintLook = 0x07;
// What a building is used as: decides how its rooms are divided and what stands in them.
enum class BuildingKind : uint8_t { Office, House, Shop, Clinic, Bar, Workshop, Storehouse, Count };
inline const char* buildingKindName(BuildingKind k) {
    static const char* const kNames[] = {"office", "house", "shop", "clinic", "bar", "workshop", "storehouse"};
    return kNames[static_cast<int>(k) % static_cast<int>(BuildingKind::Count)];
}

// wallTint bit: exterior wall with a row of windows.
inline constexpr uint8_t kTintWindows = 0x10;
// wallTint bit: an exterior wall of a building that has an upper floor (drawn with a belt course and a plinth,
// so a building you can climb in looks as if it has a second storey).
inline constexpr uint8_t kTintStorey = 0x20;

// wallTint bit: a piece of a staircase (a step tread or its side stringer). These blocks are drawn like any
// other low cover, so a flight reads as real steps from across the room, but they never block a body, a path,
// a shot or a line of sight: walking the stair patch is what moves you between levels.
inline constexpr uint8_t kTintStep = 0x40;

// wallTint bit: the solid ground round an upper floor (the space outside its building, one storey up). It stops
// a body and a path, but it is not there for sight, shots or drawing: through a broken upper window you see,
// and shoot at, the ground level below (see Game::belowMesh and Game::groundTargetsVisible).
inline constexpr uint8_t kTintVoid = 0x80;
// A parked car (WallMat::Car) whose windows have been shot out. Bits 0..2 are its paint.
inline constexpr uint8_t kTintCarGlassOut = 0x08;
// WallMat::Car can also be a parked six-wheel military cargo truck.
inline constexpr uint8_t kTintTruck = 0x10;
// WallMat::Container can represent a prefabricated field office instead of a freight container.
inline constexpr uint8_t kTintSiteCabin = 0x08;
// The same bit on WallMat::Desk: a filing cabinet (a drawer unit against a wall), not a desk. Solid like a desk.
inline constexpr uint8_t kTintCabinet = 0x08;
// wallTint bits 0..2 on WallMat::Desk: what piece of furniture it is (a desk unless a building's use says otherwise).
// All are solid low furniture like a desk; only the look differs.
enum class Furniture : uint8_t { Desk = 0, Bed, Counter, Table, Bench };
inline constexpr uint8_t kTintFurniture = 0x07;
inline Furniture furnitureOf(uint8_t tint) {
    const uint8_t f = tint & kTintFurniture;
    return f <= static_cast<uint8_t>(Furniture::Bench) ? static_cast<Furniture>(f) : Furniture::Desk;
}
// On a low desk the chair is on the +Y side (+X for a north-south desk).
inline constexpr uint8_t kTintDeskPositive = 0x05;
// The same bit on WallMat::Rock: one ring of a hill, a step of a slope that soldiers walk up and down like the player
// (it is open to the nav grid and to their movement; it still blocks sight and rounds below its top). Bits 0..2 are
// the rock's look (6 ledge, 7 earth bank).
inline constexpr uint8_t kTintSlope = 0x08;

// How high a flight of steps climbs, in wall heights. It matches the eye rise of walking one (see
// Game::updateStairs), so the treads stay under the player's feet.
inline constexpr double kStairClimb = 1.0;   // a flight climbs a whole storey

// Floor paint (decals) on a PAINT_CELL grid.
enum Paint : uint8_t {
    kPaintNone = 0,
    kPaintWhite,     // road / parking lines
    kPaintYellow,    // centre lines, warehouse lanes
    kPaintCarpetBlue,
    kPaintCarpetSand,
    kPaintStain,     // oil / water stain
    kPaintHazard,    // yellow-black stripes
    kPaintStairUp,   // steps going up
    kPaintStairDown, // steps going down
    kPaintCrack,     // cracked concrete
    kPaintManhole,   // iron cover, aligned to 3x3 cells
    kPaintDrain,     // slotted floor drain
    kPaintScuff,     // tyre marks and scrapes
    kPaintBlood,     // blood on the ground (gore setting)
    kPaintGrass,     // a tuft of taller, greener grass out in the field
    kPaintGravel,    // a patch of loose stones
    kPaintPuddle,    // standing water after rain
    kPaintPath,      // a worn dirt track
    kPaintScorch,    // burnt ground left by an explosion
};
inline constexpr int PAINT_CELL = 16;

// What a floor area is: decides floor / ceiling / sky and wall lighting.
// Field: the open country round the outside of the compound (grass and dirt).
enum class ZoneType : uint8_t { Interior, Warehouse, Street, Courtyard, Yard, Basement, Field };

inline bool outdoor(ZoneType z) {
    return z == ZoneType::Street || z == ZoneType::Courtyard || z == ZoneType::Yard || z == ZoneType::Field;
}

struct Zone {
    IRect r;
    ZoneType type;
};

// A staircase: walk onto the patch of floor and you appear on the other level.
struct Stair {
    IRect rect;
    int toLevel = 0;     // 0 = the ground floor, i + 1 = floors[i] of the ground layout
    Vec2 arrive{0, 0};   // where you appear (the middle of the other level's patch)
    bool up = true;
};

// A straight stretch of road that cars drive along: the centre line from a to b, and half its width.
struct Road {
    Vec2 a, b;
    double half = 110;
};

// A section of a staged map. Its garrison has to be cleared to open the gate to the next section; when
// the last section is clear you go to the extraction point.
struct Stage {
    IRect area;
    std::string title;      // "CLEAR THE WAREHOUSES"
    int gate = -1;          // index of the door that opens when this stage is cleared (-1: none)
    uint8_t goal = 0;       // objective::Goal: what else opens the gate (set in play from MapLayout::objectiveKey)
    IRect garrisonArea(const IRect& compound) const {
        IRect a = area;
        if (compound.width > 0) {
            // The first section reaches out over the field to the start; its garrison stays inside the wall.
            const int x0 = std::max(a.x, compound.x), y0 = std::max(a.y, compound.y);
            const int x1 = std::min(a.x + a.width, compound.x + compound.width), y1 = std::min(a.y + a.height, compound.y + compound.height);
            if (x1 > x0 && y1 > y0) {
                a = {x0, y0, x1 - x0, y1 - y0};
            }
        }
        return a;
    }
    static int baseGarrison(const IRect& a) {
        return std::clamp(static_cast<int>(double(a.width) * a.height / 1300000.0), 4, 7);
    }

};

// Room dressing that never blocks anything: a body, a path, a shot, a throw or a line of sight passes through it.
// Drawn in the world mesh only (the classic CPU renderer leaves it out).
enum class DecorKind : uint8_t { Chair, Bin, Plant, Printer, Whiteboard, Clock };
struct Decor {
    IRect r;                    // its footprint (a wall piece: the strip it hangs on, a few units deep)
    DecorKind kind = DecorKind::Chair;
    uint8_t facing = 0;         // the way its front looks: 0 north (-y), 1 east, 2 south, 3 west
};

// Everything a map generator produces.
struct MapLayout {
    std::string name;
    int layout = 0;   // the MapGenerator layout index it was built from
    int width = cfg::MAP_W, height = cfg::MAP_H;   // size of the map
    std::vector<IRect> walls;
    std::vector<WallMat> wallMat;   // parallel to walls
    std::vector<uint8_t> wallTint;   // per-wall colour variant / kTintWindows
    std::vector<float> wallHeight;   // 1 = floor to ceiling; less = low cover
    std::vector<Door> doors;
    std::vector<IRect> arches;       // doorless openings cut into walls (the wall above one is drawn as a lintel)
    std::vector<Decor> decor;        // non-blocking room dressing (chairs, bins, plants, a whiteboard)
    ZoneType baseZone = ZoneType::Street;
    std::vector<Zone> zones;         // painted in order over baseZone
    std::vector<Vec2> chokepoints;   // doorways / gaps: ambush targets
    std::vector<Road> roads;         // where traffic drives (ground floor only)
    Vec2 spawn{0, 0};                // player insertion point
    // Ground floor: the walled compound (the layout proper) inside the open country round it. Everything outside
    // it is the outside: a field, ridges and mountains, where the player starts. Empty on a hand-built map.
    IRect compound{0, 0, 0, 0};
    int fieldSide = 0;               // which side the open field (and the start) is on: 0 north, 1 east, 2 south, 3 west
    std::vector<uint8_t> paint;      // Paint per PAINT_CELL cell (row-major)

    // ---- stages (the large maps) ----
    std::vector<Stage> stages;
    Vec2 extraction{0, 0};           // where to go when the last stage is clear (snapped to open floor in play)
    // The key the section goals and optional objectives are picked from: the same map always gives the same ones.
    uint64_t objectiveKey() const {
        uint64_t key = 0x5eed;
        auto fold = [&](double v) { key = objective::mix(key ^ static_cast<uint64_t>(static_cast<int64_t>(v))); };
        for (const Stage& s : stages) {
            fold(s.area.x);
            fold(s.area.y);
            fold(s.area.width);
            fold(s.area.height);
        }
        fold(extraction.x);
        fold(extraction.y);
        fold(spawn.x);
        fold(spawn.y);
        return key;
    }

    // ---- levels ----
    int level = 0;                   // 0 ground floor, +1 an upper floor, -1 a basement
    IRect footprint;                 // floors: the building they sit in or under
    std::vector<Stair> stairs;       // stairs on this level
    // Ground floor only: the extra levels (upper floors and basements), each over or under one building.
    std::vector<std::shared_ptr<MapLayout>> floors;
    std::vector<IRect> buildings;    // ground floor only: the footprint of every building shell
    std::vector<uint8_t> buildingLook;   // ...and its outside look (1..7, a colour of its wall material; see kTintLook)
    std::vector<uint8_t> buildingKind;   // ...and what it is used as (BuildingKind)
    std::vector<uint8_t> buildingWing;   // ...and 1 when it is a wing of the building before it (an L, T or U shape)
};
