#pragma once

#include <algorithm>
#include <memory>
#include <vector>

#include "core/Random.h"
#include "world/MapLayout.h"

// Builds one of several hand-shaped, randomised level layouts:
//
//   COMPOUND   walled base: 3x3 lots around a central parade ground, with
//              offices, barracks, a warehouse and motor pools on a ring road
//   WAREHOUSE  big racked warehouse hall, office annex, container yard
//   OFFICE     office floor: corridor grid, room blocks, open-plan areas,
//              and an open-air atrium in the middle
//   TOWN       street grid of brick buildings, alleys, plazas and car parks
//   COMPLEX    one indoor building: a hallway grid of mixed rooms (offices,
//              stores, a mess, barracks, a briefing hall, lockers)
//
// Every building has several entrances and its rooms are split by a BSP
// whose walls always keep an opening, so every room is reachable. Cover
// is only placed where it keeps clearance from walls and doorways.
class MapGenerator {
public:
    static constexpr int kLayoutCount = 9;
    // Doorway widths (#184). People in this game stand about 88 units tall (a soldier is 0.52 of a 170-unit storey),
    // so a single door of 64 is about 1.3 m to them and an exterior double door of 100 about 2 m; only
    // loading bays, garages and yard gates are wider. 64 is the least that still takes the player's 44-unit body
    // with room to spare and always holds one whole 40-unit nav cell (see snapGapPos).
    static constexpr int kDoorW = 64;
    static constexpr int kDoubleDoorW = 100;
    // The middle of a gap `width` wide moved (by at most 20) so the gap holds as many whole NavGrid cells as it can
    // (an equal margin each side of them): a narrow doorway then always has a walkable cell column through it.
    static int snapGapPos(int pos, int width);

    // layout < 0 picks one at random.
    static MapLayout generate(Rng& rand, int layout = -1);
    // Tests: false leaves every building's ground floor as an office (the map is otherwise the same).
    static inline bool refitUses = true;
    // Whether the landing where you step off flight `stair` on floor L (upHere: the flight goes up from L) opens onto
    // most of that floor (used to re-roll a floor's rooms; tests check it holds).
    static bool landingOpens(const MapLayout& L, const IRect& stair, bool upHere);
    // The share (0..1) of the open floor inside `area` on level L that can be walked to from the landing of flight
    // `stair` (upHere as above): a flood over a 20-unit grid, walls and the flight blocking, doors open. 0 when
    // the landing itself is blocked.
    // flightBlocks false: as if the flight were not there (how well the spot was connected before the stairs).
    static double reachShare(const MapLayout& L, const IRect& area, const IRect& stair, bool upHere, bool flightBlocks = true);
    // Share of the open floor inside building shell `shell` (its outer walls kOuterT thick) a body reaches from the
    // street through its entrances: the same flood, started from every open cell of a ring just outside the shell.
    static double reachFromOutside(const MapLayout& L, const IRect& shell);
    // How many doors and doorless openings on level L have flight `stair` (with its rails) standing in the 70 units
    // in front of or behind them.
    static int openingsCrowdedByStair(const MapLayout& L, const IRect& stair);

private:
    struct Gap {
        int pos;
        int width;
        bool door;
    };
    struct Opening {
        double x, y;
        bool alongX;  // the wall it is cut into runs along X
        int half;
    };
    enum Cover {
        kCrates = 1,
        kContainer = 2,
        kPillar = 4,
        kBarrier = 8,
        kCar = 16,
        kSandbags = 32,
        kPlanter = 64,
        kBarrel = 128,
        kDumpster = 256,
        kHedge = 512,
        kLamp = 1024,
        kBoxes = 2048,
        kCooler = 4096,
        kTall = 8192,    // blast wall, crate stack or stacked containers: well above a standing man
    };
    struct Room {
        IRect r;
        bool office;
        BuildingKind kind = BuildingKind::Office;
    };
    struct BuildingInfo {
        IRect r;
        WallMat outer;
        uint8_t look = 0;                          // kTintLook
        BuildingKind kind = BuildingKind::Office;  // its use (refitInteriors lays out its ground floor for it)
        IRect in{0, 0, 0, 0};                      // inside the shell
        WallMat inner = WallMat::Plaster;          // partition material
        int minRoom = 0;                           // the room size it was divided with (0: one open hall)
        bool wing = false;                         // a wing of the building before it (shapedBuilding)
    };

    explicit MapGenerator(Rng& rand) : rand_(rand) {}

    void dropStreetPropsIndoors();   // last steps of generate(): no car, lamp post, dumpster... inside a building
    void refitInteriors();           // ...and each building's ground floor laid out for its use
    bool inHall(const IRect& r) const;
    bool canPlaceLoose(const IRect& r, int clearance) const;   // furniture in a cramped room (placeFurniture)   // crosses keepClear_ or a stair hall in halls_

    void border();
    void buildCompound();
    void buildWarehouse();
    void buildOffice();
    void buildTown();
    void buildComplex();   // one building: hallways and mixed rooms (offices, stores, mess, barracks)
    // The larger maps (see MapGeneratorLarge.cpp).
    void buildHarbor();
    void buildEstate();
    void buildRefinery();
    void buildBorder();
    void hedgeMaze(const IRect& area);
    // The outside (see MapGeneratorOutside.cpp): moves the finished layout into the middle of a bigger map, walls
    // it in with a perimeter that has gaps to sneak through, and fills the open country round it with mountains,
    // vantage ledges, a field, bushes, trees, rocks and ditches. The player starts at the far edge of the field.
    void addOutside();
    void shiftLayout(int dx, int dy);
    void perimeter(int fieldSide, bool lowWall);
    void mountains();
    void vantageLedges(int fieldSide);
    void hills();
    void outsideDetail();
    void fieldCover();
    void ditch(int x0, int y0, int len, bool alongX);
    Vec2 outsideSpawn(int fieldSide);
    // Returns the index of the gate door. Pass it to addStage() for the section on its near side.
    int divider(int x0, int y0, int x1, int y1, int gatePos, WallMat m = WallMat::Concrete);
    void addStage(const IRect& area, const char* title, int gate) { L.stages.push_back({area, title, gate}); }

    // ---- lots / buildings ----
    void compoundLot(const IRect& lot, int type);
    // ---- extra floors ----
    void addFloors();
    std::shared_ptr<MapLayout> makeFloor(const BuildingInfo& b, bool basement, const IRect& stair, int groundIdx,
                                         Vec2 groundArrive);
    void carve(const IRect& hole);
    // Steps (an up flight) or a railed opening (a down flight) in a staircase patch.
    void stairGeometry(const IRect& stair, bool up);
    bool findStairSpot(const BuildingInfo& b, bool upHere, IRect& out);
    // A loose prop (crate, carton, drum, cooler, desk) that a stairwell may displace when nothing else fits (#412).
    bool looseProp(size_t wall) const;
    bool stairIgnoresProps_ = false;   // findStairSpot: loose props do not block (they are cleared afterwards)

    void building(const IRect& r, WallMat outer, WallMat inner, ZoneType zone, int minRoom,
                  int sidesMask, int minOpenings, bool rooms = true, int noWallMask = 0, bool wing = false);
    // A generated building that may be an L, a T or a U instead of a plain rectangle (see the .cpp).
    void shapedBuilding(const IRect& b, WallMat outer, WallMat inner, int minRoom, int sidesMask, int minOpenings);
    void subdivide(const IRect& a, WallMat m, int minRoom, int depth);
    void warehouseRacks(const IRect& inner);
    void cubicles(const IRect& inner);

    // ---- walls ----
    void wall(const IRect& r, WallMat m, uint8_t tint = 0, float height = 1.0f);
    void paintRect(const IRect& r, uint8_t paint);
    void addGroundDetail();   // cracks, manholes, drains, scuffs and stains on bare floor
    void dashedLine(int x0, int y0, int x1, int y1, int dash, int gap, uint8_t paint);
    void parkingBays(const IRect& lot);
    void furnishRooms();
    void stains(const IRect& area, int count);
    void runX(int x0, int x1, int y, int t, WallMat m, std::vector<Gap> gaps);
    void runY(int y0, int y1, int x, int t, WallMat m, std::vector<Gap> gaps);
    void addOpening(const Gap& g, double cx, double cy, bool alongX, int t);
    bool splitConflicts(double along, double end0, double end1, bool wallAlongX, int t) const;
    Gap randomGap(int a, int b, int width = -1);

    // ---- cover ----
    bool canPlace(const IRect& r, int clearance) const;
    int scatter(const IRect& area, int count, int kinds, int clearance = 95);
    bool placeCover(int kind, int x, int y, int clearance);
    void tallCover();   // tall pieces across the open ground (never on a road)

    int range(int lo, int hi) { return lo + rand_.nextInt(std::max(1, hi - lo + 1)); }

    Rng& rand_;
    MapLayout L;
    std::vector<IRect> reserved_;
    std::vector<Opening> openings_;
    std::vector<Room> rooms_;
    std::vector<BuildingInfo> buildings_;   // every building shell put up (candidates for upper floors / basements)
    struct Shed {
        IRect r;
        bool cars = false;   // a garage: the cars parked in it stay
    };
    std::vector<Shed> sheds_;               // warehouse shells and halls (no street props inside: dropStreetPropsIndoors)
    int mapW_ = cfg::MAP_W, mapH_ = cfg::MAP_H;   // this map's size (most are the standard 4800 x 3600)
    IRect compound_{};                     // the layout proper, once the outside has been put round it
    int innerArea_ = cfg::MAP_W * cfg::MAP_H;   // the layout's own area (densities that should not grow with the outside)
    IRect featured_{};                     // the one building that gets an upper floor and a basement for sure
    // Where perimeter gaps should go, per side (0 top, 1 right, 2 bottom, 3 left), as a position along that side
    // measured from the layout's own origin. perimeter() tries these before random spots: a layout whose rooms
    // run up to its border (COMPLEX) has open floor behind the border only at its hallway ends.
    std::vector<int> gapHints_[4];
    bool everyBuildingHasUpper_ = false;   // town: all of the buildings are two storeys
    bool noWindows_ = false;               // floors above and below ground have no windows
    uint8_t runTint_ = 0;      // tint applied by runX / runY (exterior windows)
    bool officeRooms_ = false; // leaves of the current subdivide get furnished
    IRect keepClear_{0, 0, 0, 0};   // a floor's stair hall: no partition is built through it
    // The style of the building being built: its look and use. A floor above or below takes its building's
    // (forceLook_ > 0); otherwise building() picks one that differs from the building before it.
    BuildingKind kind_ = BuildingKind::Office;
    int maxDepth_ = 5;              // how many times its rooms may be split again
    int forceLook_ = 0;
    BuildingKind forceKind_ = BuildingKind::Office;
    std::vector<IRect> halls_;      // refitInteriors: the stair halls of the building being refitted
    int layout_ = 0;
    uint64_t dressSalt_ = 0;        // an upper floor or basement: the ground's salt, for its office dressing only
    uint64_t salt_ = 0;             // the map's own number for looks and uses (read off a copy of the stream)
    int lastLook_ = 0, lastKind_ = -1;
    void furnishRoom(const Room& room);
    void furnishOffice(const Room& room);
    static void pruneDecor(MapLayout& m);
    static IRect againstWall(const IRect& a, int side, int along, int out, int len, int depth);
    bool solidBehind(const IRect& behind) const;
    bool fitsAgainstWall(const IRect& r, int side, int front, int sides) const;
    bool addDecor(const IRect& r, DecorKind kind, int facing, bool keepOffDoors);
    bool workstation(const IRect& a);
    void dressOffice(const IRect& a);
    bool placeFurniture(const IRect& room, int w, int h, WallMat m, float height, int clearance, uint8_t tint = 0);
};
