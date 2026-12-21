#pragma once

#include "core/Config.h"
#include "effects/Blast.h"
#include "effects/Effects.h"
#include "gfx/Model3D.h"
#include "gfx/World3D.h"
#include <algorithm>

namespace worldeffects {

class Draw {
    w3d::MeshData& mesh;
    m3::V3 eye, right, up, normal;
    float behind = 0;   // E06a: carried in Vert::glow, which effects do not otherwise use (they never glow)

    uint32_t vertex(m3::V3 p, RGBA c, double opacity, w3d::Mat mat = w3d::kEffect) {
        const auto i = static_cast<uint32_t>(mesh.v.size());
        mesh.v.push_back({float(p.x), float(p.y), float(p.z), float(normal.x), float(normal.y), float(normal.z), c.r,
                          c.g, c.b, uint8_t(c.a * std::clamp(opacity, 0.0, 1.0)), float(mat), behind});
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

    void puff(m3::V3 p, double radius, RGBA c, double opacity, double aspect = 1,
              w3d::Mat mat = w3d::kEffect) {
        if (radius <= 0 || opacity <= 0) return;
        const uint32_t center = vertex(p, c, opacity, mat);
        constexpr unsigned sides = 16;
        for (unsigned i = 0; i < sides; ++i) {
            const double a = 2 * cfg::kPi * i / sides;
            vertex(p + right * (radius * std::cos(a)) + up * (radius * aspect * std::sin(a)), c, 0, mat);
            mesh.idx.insert(mesh.idx.end(), {center, center + 1 + i, center + 1 + (i + 1) % sides});
        }
    }

    // A puff with body (#851): full in the middle, still 70 % at 55 % of the radius, nothing at the rim (the canvas
    // renderer's profile). The plain puff's straight fall to the rim leaves a fireball a faint haze.
    void billow(m3::V3 p, double radius, RGBA c, double opacity, w3d::Mat mat) {
        if (radius <= 0 || opacity <= 0) return;
        const uint32_t center = vertex(p, c, opacity, mat);
        constexpr unsigned sides = 16;
        for (unsigned i = 0; i < sides; ++i) {
            const double a = 2 * cfg::kPi * i / sides;
            const auto dir = right * std::cos(a) + up * std::sin(a);
            vertex(p + dir * (radius * 0.55), c, opacity * 0.7, mat);
            vertex(p + dir * radius, c, 0, mat);
        }
        for (unsigned i = 0; i < sides; ++i) {
            const uint32_t in = center + 1 + 2 * i, next = center + 1 + 2 * ((i + 1) % sides);
            mesh.idx.insert(mesh.idx.end(), {center, in, next, in, in + 1, next + 1, in, next + 1, next});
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
            // Swelling and thinning out (#121).
            puff(head, radius, p.color, 0.38 * f * f, 1, w3d::kParticle);
            const double spread = radius * (0.65 - 0.42 * f);
            puff(head + right * spread + up * (0.55 * spread), radius * 0.68, p.color, 0.26 * f * f, 1, w3d::kParticle);
            puff(head - right * spread, radius * 0.55, p.color, 0.22 * f * f, 1, w3d::kParticle);
        } else if (p.fragment != Fragment::None) {
            const m3::V3 velocity{p.vx, p.vy, p.vz * cfg::WALL_WORLD_HEIGHT};
            if (p.fragment == Fragment::Spark) {
                const auto tail = head - velocity * std::min(p.age, 0.032);
                puff(head, radius * 2.8, {255, 112, 24}, 0.42 * f);
                line(tail, head, radius * 0.42, {255, int(80 + 130 * f), 40}, f);
                puff(head, radius, p.color, f);
            } else if (p.fragment == Fragment::Water) {
                line(head - velocity * 0.014, head, radius * 0.48, p.color, 0.68 * f);
            } else {
                const double a = p.vx + p.age * (p.vy < 0 ? -18 : 18);
                const auto axis = right * std::cos(a) + up * std::sin(a);
                const double length = p.fragment == Fragment::Splinter ? 2.4 : 1.1;
                const double width = p.fragment == Fragment::Stone ? 0.72 : 0.31;
                line(head - axis * (radius * length), head + axis * (radius * length), radius * width, p.color, f);
            }
        } else if (p.blood) {
            const m3::V3 velocity{p.vx, p.vy, p.vz * cfg::WALL_WORLD_HEIGHT};
            line(head - velocity * 0.035, head, radius * 0.7, p.color, f);
        } else
            puff(head, radius, p.color, f);
    }

    // A blast (#143): the soft puffs of effects/Blast.h, the same ones the canvas renderer draws.
    // `z0` lifts the whole blast (one that went off on another floor).
    void blast(double x, double y, double age, double size, uint32_t seed, double z0 = 0) {
        static thread_local std::vector<blastfx::Puff> puffs;
        blastfx::puffs(size, age, seed, puffs);
        for (const blastfx::Puff& p : puffs)
            billow({x + p.dx, y + p.dy, z0 + p.z}, p.radius, p.color, p.alpha,
                   p.airborneDebris ? w3d::kParticle : w3d::kEffect);
    }
};
} // namespace worldeffects
