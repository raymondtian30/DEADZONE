#pragma once

#include "gfx/World3D.h"
#include <algorithm>
#include <cmath>

namespace cover {
enum Kind { Grass, Weed, Leaves, Stones, Chips, Count };
struct Placement {
    Kind kind;
    float x, y, size, yaw, lean;
};

inline float fade(float distance) {
    const float u = std::clamp((640.f - distance) / 220.f, 0.f, 1.f);
    return u * u * (3 - 2 * u);
}

// One independent stream per cell. Moving the search window never reseeds a neighbour.
template<class Terrain, class Wall>
void scatter(std::vector<Placement>& out, float ex, float ey, float time, int width, int height,
             uint32_t seed, Terrain terrain, Wall wall) {
    out.clear();
    constexpr int step = 48;
    for (int j = std::max(0, int(ey - 640) / step); j <= int(ey + 640) / step; ++j) {
        for (int i = std::max(0, int(ex - 640) / step); i <= int(ex + 640) / step; ++i) {
            uint32_t h = seed ^ (i * 0x9e3779b1u) ^ (j * 0x85ebca77u);
            h ^= h >> 16;
            h *= 0x7feb352du;
            h ^= h >> 15;
            auto rand01 = [&] {
                h = h * 1664525u + 1013904223u;
                return float(h >> 8) / 16777216.f;
            };
            const float x = (i + rand01()) * step, y = (j + rand01()) * step;
            const float dx = x - ex, dy = y - ey;
            if (x < 12 || y < 12 || x >= width - 12 || y >= height - 12 || dx*dx + dy*dy >= 640*640) continue;
            const auto mat = terrain(x, y);
            if (mat != w3d::kGrass && mat != w3d::kGravel && mat != w3d::kRockSoil &&
                mat != w3d::kPavers && mat != w3d::kAsphalt) continue;
            if (wall(x, y)) continue;
            const bool edge = wall(x - 12, y) || wall(x + 12, y) || wall(x, y - 12) || wall(x, y + 12);
            const float r = rand01();
            Kind kind;
            if (edge && r < .72f) kind = Weed;
            else if (mat == w3d::kGrass) kind = r < .82f ? Grass : Leaves;
            else if (mat == w3d::kRockSoil) {
                if (r > .72f) continue;
                kind = r < .38f ? Grass : r < .58f ? Stones : Leaves;
            } else if (mat == w3d::kGravel) {
                if (r > .62f) continue;
                kind = r < .46f ? Stones : r < .55f ? Chips : Weed;
            } else {
                if (!edge && r > (mat == w3d::kPavers ? .19f : .07f)) continue;
                kind = r < .1f && mat == w3d::kPavers ? Leaves : Chips;
            }
            const float size = (.65f + .65f * rand01()) * fade(std::sqrt(dx*dx + dy*dy));
            if (size < .01f) continue;
            const float lean = kind == Grass || kind == Weed
                ? .075f * std::sin(time * 1.8f + x * .018f + y * .009f) + .026f * std::sin(time * 3.1f + y * .05f)
                : 0.f;
            out.push_back({kind, x, y, size, 6.283185f * rand01(), lean});
        }
    }
}

// Small shared clusters, each a single material so OGRE can instance the entire cluster.
inline w3d::MeshData mesh(Kind kind) {
    w3d::MeshData m;
    if (kind == Stones || kind == Chips) {
        for (int i = 0; i < 6; ++i) {
            const float x = std::sin(i * 4.f) * i * 1.7f, y = std::cos(i * 4.f) * i * 1.7f;
            const float s = 2.3f - .31f * i;
            if (kind == Stones)
                m.rock(x-s, y-s*.7f, -.3f, x+s, y+s*.7f, s*.72f, i%2 ? 0x958776 : 0x756f63, w3d::kGravel, i+73);
            else
                m.box(x-s, y-s*.46f, 0, x+s, y+s*.46f, s*.31f, i%2 ? 0xa19988 : 0x675f54, w3d::kConcrete);
        }
        return m;
    }
    const bool litter = kind == Leaves;
    for (int i = 0; i < (litter ? 5 : 19); ++i) {
        const float a = 2.4f * i, c = std::cos(a), s = std::sin(a);
        const float radius = litter ? i * 2.f : (i % 6) * .85f;
        const float x = radius*c, y = radius*s;
        const float length = litter ? 5.f : 3.f + i%5;
        const float height = litter ? .5f : (kind == Weed ? 18.f : 11.f) * (.55f + .07f * (i%8));
        const float w = litter ? 1.45f : kind == Weed ? .88f : .48f;
        const float base = litter ? .14f : -.35f;
        const float root[3] = {x,y,base}, tip[3] = {x+c*length,y+s*length,height};
        const float l[3] = {x+c*length*.35f-s*w,y+s*length*.35f+c*w,height*.68f};
        const float r[3] = {x+c*length*.35f+s*w,y+s*length*.35f-c*w,height*.68f};
        const float n[3] = {-.6f*c,-.6f*s,.8f};
        const uint32_t tint = litter ? (i%2 ? 0x996839 : 0x806033) :
                              (i%4 == 0 ? 0x9a904e : i%2 ? 0x647533 : 0x485e29);
        m.quad(root,r,tip,l,n,tint,w3d::kLeaves);
        auto& v = m.v[m.v.size()-4];
        v.r /= 2;
        v.g /= 2;
        v.b /= 2;
    }
    return m;
}
} // namespace cover
