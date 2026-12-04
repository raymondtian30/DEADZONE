#pragma once

#include "core/Config.h"
#include "effects/Effects.h"
#include "gfx/Model3D.h"
#include "gfx/World3D.h"
#include <algorithm>

namespace worldeffects {

class Draw {
    w3d::MeshData& mesh;
    m3::V3 eye, right, up, normal;
    float behind = 0;   // E06a: carried in Vert::glow, which effects do not otherwise use (they never glow)

    uint32_t vertex(m3::V3 p, RGBA c, double opacity) {
        const auto i = static_cast<uint32_t>(mesh.v.size());
        mesh.v.push_back({float(p.x), float(p.y), float(p.z), float(normal.x), float(normal.y), float(normal.z), c.r,
                          c.g, c.b, uint8_t(c.a * std::clamp(opacity, 0.0, 1.0)), float(w3d::kEffect), behind});
        return i;
    }

  public:
    // E06a: the effects drawn next are behind a window or car glass. OGRE draws them before the panes, so the glass
    // tints them; the others draw after the panes, untinted (legacy: tintBehindGlass on its CPU sprites).
    void setBehindGlass(bool b) { behind = b ? 1.0f : 0.0f; }
    static bool behindGlass(const w3d::Vert& v) { return v.glow > 0.5f; }

    Draw(w3d::MeshData& m, const w3d::View& v) : mesh(m), eye{v.ex, v.ey, v.ez} {
        right = {-std::sin(v.yaw), std::cos(v.yaw), 0};
        normal = {-std::cos(v.yaw) * std::cos(v.pitch), -std::sin(v.yaw) * std::cos(v.pitch), -std::sin(v.pitch)};
        up = m3::cross(right, normal);
    }

    void puff(m3::V3 p, double radius, RGBA c, double opacity, double aspect = 1) {
        if (radius <= 0 || opacity <= 0) return;
        const uint32_t center = vertex(p, c, opacity);
        constexpr unsigned sides = 16;
        for (unsigned i = 0; i < sides; ++i) {
            const double a = 2 * cfg::kPi * i / sides;
            vertex(p + right * (radius * std::cos(a)) + up * (radius * aspect * std::sin(a)), c, 0);
            mesh.idx.insert(mesh.idx.end(), {center, center + 1 + i, center + 1 + (i + 1) % sides});
        }
    }

    void line(m3::V3 a, m3::V3 b, double radius, RGBA c, double opacity) {
        if (opacity <= 0) return;
        const auto side = m3::normalized(m3::cross(b - a, eye - a)) * radius;
        if (m3::length(side) < 1e-6) {
            puff(b, radius, c, opacity);
            return;
        }
        const auto i = vertex(a - side, c, opacity);
        vertex(a + side, c, opacity);
        vertex(b + side, c, opacity);
        vertex(b - side, c, opacity);
        mesh.idx.insert(mesh.idx.end(), {i, i + 1, i + 2, i, i + 2, i + 3});
    }

    void ring(m3::V3 p, double radius, RGBA c, double opacity, bool horizontal) {
        const m3::V3 u = horizontal ? m3::V3{1, 0, 0} : right;
        const m3::V3 v = horizontal ? m3::V3{0, 1, 0} : up;
        auto prev = p + u * radius;
        for (int i = 1; i <= 20; ++i) {
            const double a = i * cfg::kPi / 10;
            const auto next = p + u * (radius * std::cos(a)) + v * (radius * std::sin(a));
            line(prev, next, 0.7, c, opacity);
            prev = next;
        }
    }

    void streak(double x, double y, double h, double angle, double len, double tailH, double opacity) {
        if (len < 4) return;
        const m3::V3 head{x, y, h * cfg::WALL_WORLD_HEIGHT};
        const m3::V3 tail{x - len * std::cos(angle), y - len * std::sin(angle), tailH * cfg::WALL_WORLD_HEIGHT};
        line(tail, head, 1.5, pal::TracerGlow, 0.45 * opacity);
        line(tail, head, 0.65, pal::TracerCore, opacity);
    }

    void particle(const Particle& p) {
        const double f = std::clamp(1 - p.age / std::max(0.01, p.life), 0.0, 1.0);
        const m3::V3 head{p.x, p.y, p.height01 * cfg::WALL_WORLD_HEIGHT};
        const double radius = p.dust ? p.size * (0.5 + 1.0 * (1 - f)) : p.size * (0.25 + 0.25 * f);
        if (p.dust) {
            puff(head, radius, p.color, 0.45 * f * f);   // swelling and thinning out (#121)
        } else if (p.blood) {
            const m3::V3 velocity{p.vx, p.vy, p.vz * cfg::WALL_WORLD_HEIGHT};
            line(head - velocity * 0.035, head, radius * 0.7, p.color, f);
        } else
            puff(head, radius, p.color, f);
    }

    void blast(double x, double y, double age, double size) {
        const double scale = cfg::WALL_WORLD_HEIGHT * size;
        const double rise = scale * 0.5 * std::min(1.0, age / 1.2);
        const double radius = scale * 0.62 * std::sqrt(std::min(1.0, age / 0.22)) * (1 + 0.25 * age);
        const m3::V3 center{x, y, 0.22 * cfg::WALL_WORLD_HEIGHT + rise * 0.5};
        for (int i = 0; i < 4; ++i) {
            const auto offset = right * (std::cos(i * 1.7 + age * 0.6) * radius * 0.45);
            puff(center + offset + m3::V3{0, 0, rise * (0.4 + 0.3 * i)}, radius * (0.55 + 0.1 * i), {70, 68, 66},
                 1 - age / 1.6);
        }
        const double fire = 1 - age / 0.9;
        puff(center, radius, {255, 99, 27}, fire);
        puff(center, radius * 0.55, {255, 240, 165}, fire);
    }
};
} // namespace worldeffects
