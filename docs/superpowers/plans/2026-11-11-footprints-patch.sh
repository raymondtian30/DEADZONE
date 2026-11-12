set -e
cd ~/Downloads/FPS*/
S=/private/tmp/claude-502/-Users-raymond-Downloads-FPS-Game-10-23-45-AM/9c57f892-47ea-4395-aa7a-3873de3491b6/scratchpad
python3 $S/ed.py src/world/MapGenerator.h <<'EOF'
<<<<
    void subdivide(const IRect& a, WallMat m, int minRoom, int depth);
====
    // A generated building that may be an L, a T or a U instead of a plain rectangle (see the .cpp).
    void shapedBuilding(const IRect& b, WallMat outer, WallMat inner, int minRoom, int sidesMask, int minOpenings);
    void subdivide(const IRect& a, WallMat m, int minRoom, int depth);
>>>>
EOF
python3 $S/ed.py src/world/MapLayout.h <<'EOF'
<<<<
    std::vector<uint8_t> buildingKind;   // ...and what it is used as (BuildingKind)
====
    std::vector<uint8_t> buildingKind;   // ...and what it is used as (BuildingKind)
    std::vector<uint8_t> buildingWing;   // ...and 1 when it is a wing of the building before it (an L, T or U shape)
>>>>
EOF
python3 $S/ed.py src/world/MapGenerator.cpp <<'EOF'
<<<<
        gen.L.buildingKind.push_back(static_cast<uint8_t>(b.kind));
====
        gen.L.buildingKind.push_back(static_cast<uint8_t>(b.kind));
        gen.L.buildingWing.push_back(b.wing ? 1 : 0);
>>>>
<<<<
// BSP rooms. Every split wall gets one doorway, so the rooms form a
====
// A generated building with a footprint of its own: a plain rectangle, or an L, a T or a U. The shape is a main
// block with one or two wings on one long side, each wing a rectangle that shares the main block's wall and is
// joined to it by a wide opening. Every piece is an ordinary rectangular building to the rest of the game (rooms,
// roof, floors above, paths), so nothing else has to know about shapes; the wings wear the main block's look and
// use, and the space between or beside them is a yard open to the street.
void MapGenerator::shapedBuilding(const IRect& b, WallMat outer, WallMat inner, int minRoom, int sidesMask,
                                  int minOpenings) {
    uint32_t h = static_cast<uint32_t>(b.x) * 2654435761u ^ static_cast<uint32_t>(b.y) * 40503u
            ^ static_cast<uint32_t>(b.width) * 2246822519u ^ static_cast<uint32_t>(b.height) * 3266489917u;
    h ^= h >> 16;
    h *= 2246822519u;
    h ^= h >> 13;
    int shape = static_cast<int>(h % 4u);   // 0 rectangle, 1 L, 2 T, 3 U
    // Wings go on the top or the bottom side; a side that may have no doors backs onto something, so not there.
    bool below = (h >> 8) & 1u;
    if (!(sidesMask & (below ? kBottom : kTop))) {
        below = !below;
    }
    if (!(sidesMask & (below ? kBottom : kTop)) || b.height < 780 || b.width < 660) {
        shape = 0;
    }
    if (shape == 3 && b.width < 980) {
        shape = 1;
    }
    if (shape == 0) {
        building(b, outer, inner, ZoneType::Interior, minRoom, sidesMask, minOpenings);
        return;
    }
    const int mainH = std::max(420, b.height * 54 / 100);
    const int wingH = b.height - mainH;
    const IRect main{b.x, below ? b.y : b.y + wingH, b.width, mainH};
    building(main, outer, inner, ZoneType::Interior, minRoom, sidesMask, minOpenings);
    const BuildingInfo mainInfo = buildings_.back();

    std::vector<std::pair<int, int>> spans;   // x and width of each wing
    if (shape == 1) {
        const int w = std::max(320, b.width * 46 / 100);
        spans.push_back({((h >> 9) & 1u) ? b.x : b.x + b.width - w, w});
    } else if (shape == 2) {
        const int w = std::max(320, b.width * 42 / 100);
        spans.push_back({b.x + (b.width - w) / 2, w});
    } else {
        const int w = std::max(300, b.width * 30 / 100);
        spans.push_back({b.x, w});
        spans.push_back({b.x + b.width - w, w});
    }
    const int sharedY = below ? main.y + main.height - kOuterT : main.y;   // the main block's wall the wings meet
    for (const auto& span : spans) {
        // The wing overlaps the shared wall, which stands in for the wall it leaves out on that side.
        const IRect wing{span.first, below ? sharedY : b.y, span.second, wingH + kOuterT};
        forceLook_ = mainInfo.look;
        forceKind_ = mainInfo.kind;
        building(wing, outer, inner, ZoneType::Interior, minRoom, sidesMask & ~(below ? kTop : kBottom), 1, true,
                 below ? kTop : kBottom);
        forceLook_ = 0;
        buildings_.back().wing = true;
        // The way through: a wide doorless opening in the shared wall, where both sides are open floor.
        const int ow = 150;
        for (int x = wing.x + wing.width / 2 - ow / 2, tries = 0; tries < 12; tries++) {
            const int cx = wing.x + kOuterT + 40 + (tries * 97) % std::max(1, wing.width - 2 * kOuterT - 80 - ow);
            const int ox = tries == 0 ? x : cx;
            const IRect hole{ox, sharedY, ow, kOuterT};
            const IRect approach{ox - 20, sharedY - 90, ow + 40, kOuterT + 180};
            bool clear = true;
            for (size_t i = 0; i < L.walls.size() && clear; i++) {
                const IRect& w = L.walls[i];
                const bool sharedWall = w.y == sharedY && w.height == kOuterT;
                clear = sharedWall ? true : !w.intersects(approach);
            }
            for (const Door& d : L.doors) {
                clear = clear && !d.rect().intersects(approach);
            }
            for (const IRect& a : L.arches) {
                clear = clear && !a.intersects(approach);
            }
            if (!clear) {
                continue;
            }
            carve(hole);
            L.arches.push_back(hole);
            addOpening({ox + ow / 2, ow, false}, ox + ow / 2.0, sharedY + kOuterT / 2.0, true, kOuterT);
            break;
        }
    }
}

// BSP rooms. Every split wall gets one doorway, so the rooms form a
>>>>
<<<<
        case 0:  // office block
            building(b, WallMat::Concrete, WallMat::Plaster, ZoneType::Interior, range(280, 340),
                     kTop | kBottom | kLeft | kRight, 3);
            break;
        case 1:  // barracks: smaller rooms
            building(b, WallMat::Brick, WallMat::Plaster, ZoneType::Interior, range(240, 280),
                     kTop | kBottom | kLeft | kRight, 3);
            break;
====
        case 0:  // office block
            shapedBuilding(b, WallMat::Concrete, WallMat::Plaster, range(280, 340), kTop | kBottom | kLeft | kRight, 3);
            break;
        case 1:  // barracks: smaller rooms
            shapedBuilding(b, WallMat::Brick, WallMat::Plaster, range(240, 280), kTop | kBottom | kLeft | kRight, 3);
            break;
>>>>
<<<<
                building(b, WallMat::Brick, WallMat::Plaster, ZoneType::Interior, range(270, 320),
                         kTop | kBottom | kLeft | kRight, 3);
====
                shapedBuilding(b, WallMat::Brick, WallMat::Plaster, range(270, 320), kTop | kBottom | kLeft | kRight, 3);
>>>>
EOF
python3 $S/ed.py src/world/MapGenerator.h <<'EOF'
<<<<
        uint8_t look = 0;                          // kTintLook
====
        uint8_t look = 0;                          // kTintLook
        bool wing = false;                         // a wing of the building before it (shapedBuilding)
>>>>
EOF
python3 $S/ed.py src/world/MapGeneratorLarge.cpp <<'EOF'
<<<<
            building(b, WallMat::Brick, WallMat::Plaster, ZoneType::Interior, range(250, 300),
                     row == 0 ? (kBottom | kLeft | kRight) : (kTop | kLeft | kRight), 3);
====
            shapedBuilding(b, WallMat::Brick, WallMat::Plaster, range(250, 300),
                           row == 0 ? (kBottom | kLeft | kRight) : (kTop | kLeft | kRight), 3);
>>>>
EOF
