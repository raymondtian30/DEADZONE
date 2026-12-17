#pragma once

#include "gfx/World3D.h"
#include <algorithm>
#include <cmath>

namespace classic {
// Project the shared mist and lamp dust triangles into the raycaster's level view. Clip at the
// eye before dividing, since walking through a bank puts some of its rim behind the camera.
inline void atmosphere(const w3d::MeshData& mesh, double x, double y, double z, double yaw,
                       double focal, double horizon, int width, int height, const float* depth, uint32_t* pixels) {
    struct Point { double u, v, d, a; };
    const double cs = std::cos(yaw), sn = std::sin(yaw);
    auto camera = [&](const w3d::Vert& p) {
        const double dx = p.x - x, dy = p.y - y;
        return Point{dy * cs - dx * sn, z - p.z, dx * cs + dy * sn, double(p.a)};
    };
    for (size_t i = 0; i < mesh.idx.size(); i += 3) {
        const auto& colour = mesh.v[mesh.idx[i]];
        auto blend = [&](int at, double alpha) {
            auto mix = [&](int shift, int tint) {
                const int old = (pixels[at] >> shift) & 255;
                return uint32_t(old + (tint - old) * alpha + 0.5) << shift;
            };
            pixels[at] = mix(16, colour.r) | mix(8, colour.g) | mix(0, colour.b);
        };
        Point poly[4];
        int count = 0;
        Point p = camera(mesh.v[mesh.idx[i + 2]]);
        for (int k = 0; k < 3; ++k) {
            const Point q = camera(mesh.v[mesh.idx[i + k]]);
            if ((p.d >= 1) != (q.d >= 1)) {
                const double t = (1 - p.d) / (q.d - p.d);
                poly[count++] = {p.u + t * (q.u - p.u), p.v + t * (q.v - p.v), 1, p.a + t * (q.a - p.a)};
            }
            if (q.d >= 1) poly[count++] = q;
            p = q;
        }
        for (int k = 0; k < count; ++k) {
            auto& v = poly[k];
            v.d = 1 / v.d;
            v.a *= v.d;
            v.u = width * 0.5 + v.u * focal * v.d;
            v.v = horizon + v.v * focal * v.d;
        }
        for (int k = 2; k < count; ++k) {
            const Point a = poly[0], b = poly[k - 1], c = poly[k];
            const double area = (b.u-a.u)*(c.v-a.v) - (b.v-a.v)*(c.u-a.u);
            if (std::abs(area) < 1e-7) continue;
            // A pixel on a shared edge belongs to exactly one triangle. Drawing both
            // doubles the mist or dust opacity along the spokes of the fan.
            auto ownsEdge = [area](Point from, Point to) {
                if (area < 0) std::swap(from, to);
                return from.v < to.v || (from.v == to.v && from.u > to.u);
            };
            const bool ab = ownsEdge(a, b), bc = ownsEdge(b, c), ca = ownsEdge(c, a);
            // A distant dust triangle can slide between pixel centres for several
            // frames. Distribute its integrated opacity over the nearest samples.
            // Horizontal mist banks keep their regular perspective rasterization.
            if (colour.nz == 0 && std::abs(area) < 2 &&
                std::max({a.u,b.u,c.u}) - std::min({a.u,b.u,c.u}) <= 1.5 &&
                std::max({a.v,b.v,c.v}) - std::min({a.v,b.v,c.v}) <= 1.5) {
                const double cx = (a.u + b.u + c.u) / 3 - 0.5, cy = (a.v + b.v + c.v) / 3 - 0.5;
                const int left = int(std::floor(cx)), top = int(std::floor(cy));
                const double inv = (a.d + b.d + c.d) / 3;
                const double cover = std::abs(area) * 0.5 * (a.a + b.a + c.a) / (3 * 255 * inv);
                for (int row = top; row <= top + 1; ++row) {
                    for (int col = left; col <= left + 1; ++col) {
                        if (col < 0 || col >= width || row < 0 || row >= height) continue;
                        const int at = row * width + col;
                        if (depth[at] * inv <= 1) continue;
                        const double alpha = cover * (1 - std::abs(cx - col)) * (1 - std::abs(cy - row));
                        blend(at, alpha);
                    }
                }
                continue;
            }
            const int x0 = std::max(0, int(std::min({a.u,b.u,c.u})));
            const int x1 = std::min(width, int(std::max({a.u,b.u,c.u})) + 1);
            const int y0 = std::max(0, int(std::min({a.v,b.v,c.v})));
            const int y1 = std::min(height, int(std::max({a.v,b.v,c.v})) + 1);
            for (int row = y0; row < y1; ++row) {
                for (int col = x0; col < x1; ++col) {
                    const double dx = col + 0.5 - a.u, dy = row + 0.5 - a.v;
                    const double v = (dx*(c.v-a.v) - dy*(c.u-a.u)) / area;
                    const double w = (dy*(b.u-a.u) - dx*(b.v-a.v)) / area;
                    const double u = 1-v-w;
                    constexpr double eps = 1e-10;
                    if (u < -eps || v < -eps || w < -eps) continue;
                    if ((u <= eps && !bc) || (v <= eps && !ca) || (w <= eps && !ab)) continue;
                    const int at = row * width + col;
                    const double inv = u*a.d + v*b.d + w*c.d;
                    if (depth[at] * inv <= 1) continue;
                    const double alpha = (u*a.a + v*b.a + w*c.a) / (255 * inv);
                    blend(at, alpha);
                }
            }
        }
    }
}
} // namespace classic
