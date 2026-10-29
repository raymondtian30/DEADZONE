#pragma once

#include <string>
#include <vector>

#include "core/Random.h"
#include "world/Door.h"
#include "world/Geometry.h"

// Random map archetypes. Every call builds a different layout.
class MapGenerator {
public:
    // Human label of the last archetype built: ROOMS / MAZE / ARENA / OFFICE.
    static std::string generate(std::vector<IRect>& walls, std::vector<Door>& doors, Rng& rand);

private:
    MapGenerator(std::vector<IRect>& walls, std::vector<Door>& doors, Rng& rand)
        : walls_(walls), doors_(doors), rand_(rand) {}

    void build();
    void buildKillhouse();
    void addDoorX(int cx, int y, int thickness);
    void addDoorY(int x, int cy, int thickness);
    void wallRunXDoor(int x0, int x1, int y, int t);
    void wallRunYDoor(int y0, int y1, int x, int t);
    int singleCut(int a, int b);
    bool doorNear(int x, int y, bool horizontal) const;
    void wallRunX(int x0, int x1, int y, int thickness, int gap);
    void wallRunY(int y0, int y1, int x, int thickness, int gap);

    std::vector<IRect>& walls_;
    std::vector<Door>& doors_;
    Rng& rand_;
    int archetype_ = 0;
};
