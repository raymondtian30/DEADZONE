#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include "core/MathUtil.h"
#include "world/Geometry.h"

// Walkability grid built once per map. A cell is walkable when an enemy
// body (40x40) centred on it touches no wall, so walking between adjacent
// cell centres never clips geometry. Door cells are walkable; whether a
// door is currently closed is asked at query time.
//
// Used for A* pathfinding, connectivity, cover spots and sound flooding.
class NavGrid {
public:
    static constexpr int CELL = 40;
    static constexpr float INF = 1e30f;

    // blocked(r): does a wall intersect this cell rectangle?
    void build(int mapW, int mapH, const std::function<bool(const IRect&)>& blocked,
               const std::vector<IRect>& doorRects);

    int width() const { return w_; }
    int height() const { return h_; }
    int cells() const { return w_ * h_; }
    int cellX(double x) const;
    int cellY(double y) const;
    int index(int cx, int cy) const { return cy * w_ + cx; }
    bool inBounds(int cx, int cy) const { return cx >= 0 && cy >= 0 && cx < w_ && cy < h_; }
    bool walkable(int cx, int cy) const { return inBounds(cx, cy) && walk_[index(cx, cy)] != 0; }
    bool walkableAt(double x, double y) const { return walkable(cellX(x), cellY(y)); }
    int doorAt(int cx, int cy) const { return inBounds(cx, cy) ? door_[index(cx, cy)] : -1; }
    Vec2 center(int cx, int cy) const;
    Vec2 centerOf(int idx) const { return center(idx % w_, idx / w_); }

    // Connected region id of a walkable cell (-1 otherwise), and the id of
    // the biggest region (where the player and enemies spawn).
    int component(int cx, int cy) const { return inBounds(cx, cy) ? comp_[index(cx, cy)] : -1; }
    int componentAt(double x, double y) const { return component(cellX(x), cellY(y)); }
    int largestComponent() const { return largest_; }

    // Closest walkable cell within maxRing rings of the point's cell.
    bool nearestWalkable(double x, double y, int maxRing, int& outX, int& outY) const;

    // Walkable cells touching a blocked cell: places to take cover.
    const std::vector<int>& coverCells() const { return cover_; }
    int blockedNeighbours(int cx, int cy) const;

    // A* over 8-connected cells (no corner cutting). extraCost(cx, cy)
    // adds to the cost of entering a cell, e.g. to avoid the player's view.
    // On success out holds cell centres after the start cell up to the goal.
    bool findPath(Vec2 from, Vec2 to, std::vector<Vec2>& out,
                  const std::function<double(int, int)>& extraCost = nullptr,
                  int maxExpand = 9000) const;

    // Shortest open-air travel distance from a point to every cell within
    // maxDist (Dijkstra). Closed doors add doorExtra to the distance.
    void flood(Vec2 from, double maxDist, const std::function<bool(int)>& doorClosed,
               double doorExtra, std::vector<float>& out) const;
    float fieldAt(const std::vector<float>& field, double x, double y) const;

private:
    // Calls step(ni, nx, ny, diagonal) for each cell one step from cell `cur` that a soldier can walk to: the four
    // sides, then the four corners that do not cut a blocked corner, always in that order.
    template <class Step> void forEachStep(int cur, Step step) const;
    int w_ = 0;
    int h_ = 0;
    std::vector<uint8_t> walk_;
    std::vector<int> door_;
    std::vector<int> comp_;
    std::vector<int> cover_;
    int largest_ = -1;

    // A* scratch, reused between searches (stamps avoid clearing).
    mutable std::vector<float> g_;
    mutable std::vector<int> parent_;
    mutable std::vector<uint32_t> stamp_;
    mutable std::vector<uint8_t> closed_;
    mutable uint32_t search_ = 0;
};
