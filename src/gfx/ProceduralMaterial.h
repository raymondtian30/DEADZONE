#pragma once

#include "gfx/World3D.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace w3d::procedural {

constexpr int kProc = 256;        // the procedural textures are drawn at this size (then scaled up)
constexpr int kTex = 512;         // material texture size (photo textures load at this size)

inline uint32_t hashU(int x, int y, int s) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + static_cast<uint32_t>(s) * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
inline float hashF(int x, int y, int s) { return (hashU(x, y, s) & 0xFFFFFF) / 16777216.0f; }

// Tileable value noise: `period` cells across the texture.
inline float vnoise(float x, float y, int period, int seed) {
    const float fx = x * period / kProc, fy = y * period / kProc;
    const int ix = static_cast<int>(std::floor(fx)), iy = static_cast<int>(std::floor(fy));
    float tx = fx - ix, ty = fy - iy;
    tx = tx * tx * (3 - 2 * tx);
    ty = ty * ty * (3 - 2 * ty);
    auto at = [&](int a, int b) { return hashF(((a % period) + period) % period, ((b % period) + period) % period, seed); };
    const float a = at(ix, iy) + (at(ix + 1, iy) - at(ix, iy)) * tx;
    const float b = at(ix, iy + 1) + (at(ix + 1, iy + 1) - at(ix, iy + 1)) * tx;
    return a + (b - a) * ty;
}
inline float fbm(float x, float y, int period, int seed, int oct = 4) {
    float s = 0, amp = 0.5f, norm = 0;
    for (int i = 0; i < oct; i++) {
        s += amp * vnoise(x, y, period << i, seed + i * 17);
        norm += amp;
        amp *= 0.5f;
    }
    return s / norm;
}
// Distance to the nearest of `cells` x `cells` jittered points (tileable), and that point's id.
inline float worley(float x, float y, int cells, int seed, int* id) {
    const float fx = x * cells / kProc, fy = y * cells / kProc;
    const int ix = static_cast<int>(std::floor(fx)), iy = static_cast<int>(std::floor(fy));
    float best = 9;
    for (int j = -1; j <= 1; j++) {
        for (int i = -1; i <= 1; i++) {
            const int cx = ix + i, cy = iy + j;
            const int wx = ((cx % cells) + cells) % cells, wy = ((cy % cells) + cells) % cells;
            const float px = cx + 0.15f + 0.7f * hashF(wx, wy, seed), py = cy + 0.15f + 0.7f * hashF(wx, wy, seed + 1);
            const float d = std::hypot(px - fx, py - fy);
            if (d < best) {
                best = d;
                if (id != nullptr) {
                    *id = wx * 131 + wy;
                }
            }
        }
    }
    return best;
}

inline float clamp01(float v) { return std::max(0.0f, std::min(1.0f, v)); }

// albedo: rgb in 0..1 and how much the vertex colour tints it; height 0..1; gloss 0..1.
struct Texel {
    float r = 1, g = 1, b = 1, tint = 1, height = 0.5f, gloss = 0.2f;
};

inline Texel texelOf(Mat m, int x, int y) {
    Texel t;
    const float fx = static_cast<float>(x), fy = static_cast<float>(y);
    auto grey = [&](float v) { t.r = t.g = t.b = v; };
    switch (m) {
        case kPlastic: {
            const float n = fbm(fx, fy, 8, 1);
            grey(0.93f + 0.05f * n);
            t.height = 0.5f + 0.04f * n;
            t.gloss = 0.45f;
            break;
        }
        case kCarPaint: {
            // Lacquer: nearly flat, a faint orange peel, and a high gloss so the sun and sky catch the panels.
            const float n = fbm(fx, fy, 16, 7);
            grey(0.96f + 0.03f * n);
            t.height = 0.5f + 0.015f * n;
            t.gloss = 0.92f;
            break;
        }
        case kStuds: {
            const float u = std::fmod(fx, 32.0f) - 16, v = std::fmod(fy, 32.0f) - 16;
            const float d = std::hypot(u, v);
            grey(d < 10 ? 0.97f : 0.9f);
            t.height = d < 9 ? 1.0f : d < 11 ? 1.0f - (d - 9) / 2 : 0.3f;
            t.gloss = 0.5f;
            break;
        }
        case kBrick: {
            const int row = y / 32;
            const float off = (row & 1) ? 32.0f : 0.0f;
            const float u = std::fmod(fx + off, 64.0f), v = std::fmod(fy, 32.0f);
            const int col = static_cast<int>((fx + off) / 64.0f);
            const bool mortar = u < 4 || v < 4;
            const float n = fbm(fx, fy, 16, 3);
            if (mortar) {
                grey(0.66f + 0.1f * n);
                t.tint = 0;
                t.height = 0.15f;
            } else {
                const float var = 0.72f + 0.28f * hashF(col, row, 5);
                grey(var * (0.9f + 0.12f * n));
                t.height = 0.8f + 0.2f * n;
            }
            t.gloss = 0.08f;
            break;
        }
        case kConcrete: {
            const float n = fbm(fx, fy, 8, 7, 5);
            const float pore = vnoise(fx, fy, 128, 9) > 0.9f ? 0.9f : 1.0f;
            grey((0.8f + 0.2f * n) * pore);
            t.height = 0.5f + 0.3f * n - (pore < 1 ? 0.05f : 0);
            const float seam = std::fmod(fy, 128.0f);
            if (seam < 2) {
                grey(0.7f);
                t.height = 0.2f;
            }
            t.gloss = 0.1f;
            break;
        }
        case kPlanks: {
            const int plank = y / 64;
            const float v = std::fmod(fy, 64.0f);
            const float shift = hashF(plank, 0, 11) * kProc;
            const float u = std::fmod(fx + shift, static_cast<float>(kProc));
            const float grain = 0.5f + 0.5f * std::sin(fy * 0.35f + fbm(u, fy, 8, 13) * 9.0f);
            grey((0.78f + 0.14f * grain) * (0.85f + 0.15f * hashF(plank, 1, 12)));
            t.height = 0.75f + 0.1f * grain;
            if (v < 3 || std::fabs(u - 128) < 1.5f) {
                grey(0.45f);
                t.height = 0.1f;
            }
            t.gloss = 0.22f;
            break;
        }
        case kGrass: {
            const float n = fbm(fx, fy, 16, 15);
            const float blade = vnoise(fx, fy, 128, 17);
            grey(0.7f + 0.3f * blade * (0.7f + 0.3f * n));
            t.r *= 0.92f;
            t.b *= 0.85f;
            t.height = blade;
            t.gloss = 0.06f;
            break;
        }
        case kAsphalt: {
            const float speck = vnoise(fx, fy, 128, 19);
            const float n = fbm(fx, fy, 8, 21);
            grey(0.82f + 0.14f * n + (speck > 0.8f ? 0.15f : 0.0f));
            t.height = 0.5f + 0.4f * speck;
            t.gloss = 0.12f;
            break;
        }
        case kDiamond: {
            const float u = std::fmod(fx, 32.0f) - 16, v = std::fmod(fy, 32.0f) - 16;
            const float k = (x / 32 + y / 32) & 1 ? 1.0f : -1.0f;
            const float d = std::fabs(u * 0.6f + k * v * 0.6f) + std::fabs(u * 0.25f - k * v * 0.25f);
            grey(0.82f + 0.08f * fbm(fx, fy, 8, 23));
            t.height = d < 5 ? 1.0f : 0.4f;
            t.gloss = 0.75f;
            break;
        }
        case kCorrugated: {
            const float rib = 0.5f + 0.5f * std::sin(fx / kProc * 6.2831853f * 8);
            grey(0.82f + 0.12f * rib + 0.06f * fbm(fx, fy, 8, 25));
            t.height = rib;
            t.gloss = 0.4f;
            break;
        }
        case kFabric: {
            const bool warp = ((x / 4) + (y / 4)) & 1;
            const float n = fbm(fx, fy, 16, 27);
            grey(0.82f + 0.12f * n + (warp ? 0.04f : -0.04f));
            t.height = 0.5f + (warp ? 0.2f : -0.2f) * std::sin((warp ? fx : fy) * 0.785f);
            // Bags: bulge across each 128 x 64 tile.
            const float bu = std::fmod(fx + ((y / 64) & 1) * 64, 128.0f) / 128.0f, bv = std::fmod(fy, 64.0f) / 64.0f;
            t.height = 0.25f * t.height + 0.75f * std::sin(bu * 3.14159f) * std::sin(bv * 3.14159f);
            t.gloss = 0.03f;
            break;
        }
        case kTiles: {
            const float u = std::fmod(fx, 64.0f), v = std::fmod(fy, 64.0f);
            const bool grout = u < 3 || v < 3;
            if (grout) {
                grey(0.55f);
                t.tint = 0.3f;
                t.height = 0.2f;
            } else {
                grey((0.9f + 0.1f * hashF(x / 64, y / 64, 29)) * (0.95f + 0.05f * fbm(fx, fy, 8, 31)));
                t.height = 0.8f;
            }
            t.gloss = 0.6f;
            break;
        }
        case kCarpet: {
            const float n = vnoise(fx, fy, 128, 33), m2 = fbm(fx, fy, 8, 35);
            grey(0.8f + 0.12f * n + 0.08f * m2);
            t.height = 0.5f + 0.3f * n;
            t.gloss = 0.0f;
            break;
        }
        case kRockSoil:
        case kGravel: {
            int id = 0;
            const float d = worley(fx, fy, 24, 37, &id);
            const float v = hashF(id, 0, 39);
            grey(0.65f + 0.35f * v);
            t.r *= 1.0f + 0.06f * hashF(id, 1, 39);
            t.height = clamp01(1.0f - d * 1.6f);
            if (d > 0.5f) {
                grey(0.45f);
            }
            t.gloss = 0.1f;
            break;
        }
        case kLeaves: {
            // Soft overlapping multi-scale matte leaf cluster texture (no Worley bubbles).
            const float macro = fbm(fx, fy, 8, 41, 4);
            const float detailA = fbm(fx * 1.4f, fy * 0.85f, 24, 43, 3);
            const float detailB = fbm(fx * 0.8f, fy * 1.5f, 24, 59, 3);
            const float fine = vnoise(fx, fy, 64, 67);
            const float cluster = 0.5f * detailA + 0.5f * detailB;
            grey(0.76f + 0.14f * macro + 0.10f * cluster + 0.04f * (fine - 0.5f));
            t.r *= 0.94f + 0.06f * detailA;
            t.g *= 1.00f + 0.05f * cluster;
            t.b *= 0.90f;
            t.height = 0.44f + 0.12f * (macro - 0.5f) + 0.10f * (cluster - 0.5f) + 0.04f * (fine - 0.5f);
            t.gloss = 0.10f;
            break;
        }
        case kCeiling: {
            const float u = std::fmod(fx, 128.0f), v = std::fmod(fy, 128.0f);
            const bool grid = u < 4 || v < 4;
            const float speck = vnoise(fx, fy, 128, 45);
            const float pore = clamp01((speck - 0.64f) * 4.0f);
            const float grain = hashF(x, y, 46) - 0.5f;
            grey(grid ? 0.6f : 0.93f + 0.09f * grain - 0.24f * pore);
            t.tint = grid ? 0.0f : 1.0f;
            t.height = grid ? 0.2f : 0.6f + 0.06f * grain - 0.19f * pore;
            t.gloss = 0.05f;
            break;
        }
        case kGlass: {
            grey(1.0f);
            t.height = 0.5f;
            t.gloss = 1.0f;
            break;
        }
        case kPavers: {
            const int row = y / 64;
            const float off = (row & 1) ? 64.0f : 0.0f;
            const float u = std::fmod(fx + off, 128.0f), v = std::fmod(fy, 64.0f);
            const bool joint = u < 4 || v < 4;
            const int stone = static_cast<int>((fx + off) / 128.0f) * 7 + row;
            if (joint) {
                grey(0.5f);
                t.tint = 0.4f;
                t.height = 0.1f;
            } else {
                grey((0.82f + 0.18f * hashF(stone, 2, 47)) * (0.92f + 0.08f * fbm(fx, fy, 16, 49)));
                const float edge = std::min(std::min(u - 4, 124 - u), std::min(v - 4, 60 - v));
                t.height = 0.6f + 0.4f * clamp01(edge / 6.0f);
            }
            t.gloss = 0.12f;
            break;
        }
        case kWater: {
            const float n = fbm(fx, fy, 8, 51);
            grey(0.9f + 0.1f * n);
            t.height = n;
            t.gloss = 1.0f;
            break;
        }
        case kRubber: {
            grey(0.9f + 0.06f * fbm(fx, fy, 16, 53));
            t.height = 0.5f;
            t.gloss = 0.15f;
            break;
        }
        case kPlaster: {
            const float n = fbm(fx, fy, 16, 55, 5);
            const float stipple = vnoise(fx, fy, 128, 56) - 0.5f;
            grey(0.90f + 0.12f * n + 0.11f * stipple);
            t.height = 0.5f + 0.12f * n + 0.16f * stipple;
            t.gloss = 0.08f;
            break;
        }
        case kFoliage: {
            // A cluster of leaves on a clear card (alpha = leaf), denser toward the middle and clear at the edges so
            // the card's square never shows. Each leaf a pointed oval with a midrib, its own green.
            struct Leaf {
                float x, y, c, s, len, wid, r, g, b;
            };
            static const std::vector<Leaf> leaves = [] {
                std::vector<Leaf> out;
                uint32_t h = 0x1EAF5EEDu;
                auto rnd = [&h] {
                    h ^= h << 13;
                    h ^= h >> 17;
                    h ^= h << 5;
                    return (h >> 8) * (1.0f / 16777216.0f);
                };
                for (int i = 0; i < 150; i++) {
                    const float a = rnd() * 6.2831853f, rr = std::sqrt(rnd()) * kProc * 0.36f;
                    const float ang = rnd() * 6.2831853f;
                    const float tone = rnd();
                    out.push_back({kProc * 0.5f + std::cos(a) * rr, kProc * 0.5f + std::sin(a) * rr, std::cos(ang),
                                   std::sin(ang), 18 + rnd() * 16, 7 + rnd() * 5, 0.14f + 0.12f * tone,
                                   0.29f + 0.20f * tone + 0.06f * rnd(), 0.09f + 0.07f * tone});
                }
                return out;
            }();
            t.tint = 0;   // (alpha is coverage here: see the shader)
            t.r = 0.20f;   // the empty texels leaf-coloured, so mipmapping blends no grey fringe into the edges
            t.g = 0.33f;
            t.b = 0.14f;
            t.height = 0.35f;
            t.gloss = 0.14f;
            float best = -1;
            for (const Leaf& l : leaves) {
                const float dx = fx - l.x, dy = fy - l.y;
                const float u = dx * l.c + dy * l.s, v = -dx * l.s + dy * l.c;   // along, across the leaf
                const float k = u / l.len;
                if (k < -1 || k > 1) {
                    continue;
                }
                const float halfW = l.wid * std::sqrt(std::max(0.0f, 1 - k * k)) * (1 - 0.35f * k);   // pointed tip
                if (std::fabs(v) > halfW) {
                    continue;
                }
                const float rib = std::fabs(v) < 0.7f ? 0.8f : 1.0f;
                const float shade = 0.85f + 0.3f * (1 - std::fabs(v) / std::max(0.5f, halfW));
                if (l.y > best) {   // later (lower) leaves on top
                    best = l.y;
                    t.r = l.r * shade * rib;
                    t.g = l.g * shade * rib;
                    t.b = l.b * shade * rib;
                    t.tint = 1;   // covered
                    t.height = 0.5f + 0.3f * (1 - std::fabs(v) / std::max(0.5f, halfW));
                }
            }
            break;
        }
        case kBark: {
            const float n = fbm(fx * 0.5f, fy * 2.0f, 16, 71, 5);
            t.r = 0.30f + 0.12f * n;
            t.g = 0.24f + 0.09f * n;
            t.b = 0.18f + 0.06f * n;
            t.tint = 0;
            t.height = n;
            break;
        }
        default:
            break;
    }
    return t;
}

constexpr float kBump[kMatCount] = {0.5f, 6, 5, 1.6f, 4, 4, 2.5f, 5, 7, 3, 4, 2, 6, 1.8f, 3, 0, 5, 1.5f, 1, 1.5f, 3, 6, 6, 0.2f};

// Fill two kTex-square RGBA images: albedo/tint and tangent-space normal/gloss.
inline void generate(Mat m, uint8_t* a, uint8_t* n) {
    std::vector<uint8_t> pa(static_cast<size_t>(kProc) * kProc * 4), pn(pa.size());
    std::vector<float> height(static_cast<size_t>(kProc) * kProc);
    // No photo: the procedural texture.
    std::vector<float> gloss(static_cast<size_t>(kProc) * kProc);
    for (int y = 0; y < kProc; y++) {
        for (int x = 0; x < kProc; x++) {
            const Texel t = texelOf(m, x, y);
            const size_t i = static_cast<size_t>(y) * kProc + x;
            pa[i * 4 + 0] = static_cast<uint8_t>(clamp01(t.r) * 255);
            pa[i * 4 + 1] = static_cast<uint8_t>(clamp01(t.g) * 255);
            pa[i * 4 + 2] = static_cast<uint8_t>(clamp01(t.b) * 255);
            pa[i * 4 + 3] = static_cast<uint8_t>(clamp01(t.tint) * 255);
            height[i] = t.height;
            gloss[i] = t.gloss;
        }
    }
    const float k = kBump[m];
    for (int y = 0; y < kProc; y++) {
        for (int x = 0; x < kProc; x++) {
            auto h = [&](int xx, int yy) {
                return height[static_cast<size_t>((yy + kProc) % kProc) * kProc + (xx + kProc) % kProc];
            };
            const float dx = (h(x + 1, y) - h(x - 1, y)) * k;
            const float dy = (h(x, y + 1) - h(x, y - 1)) * k;
            const float len = std::sqrt(dx * dx + dy * dy + 1);
            const size_t i = static_cast<size_t>(y) * kProc + x;
            pn[i * 4 + 0] = static_cast<uint8_t>((-dx / len * 0.5f + 0.5f) * 255);
            pn[i * 4 + 1] = static_cast<uint8_t>((-dy / len * 0.5f + 0.5f) * 255);
            pn[i * 4 + 2] = static_cast<uint8_t>((1 / len * 0.5f + 0.5f) * 255);
            pn[i * 4 + 3] = static_cast<uint8_t>(clamp01(gloss[i]) * 255);
        }
    }
    // No photo: the procedural one, scaled up (wrapping, bilinear).
    for (int pass = 0; pass < 2; pass++) {
        const uint8_t* src = pass == 0 ? pa.data() : pn.data();
        uint8_t* dst = pass == 0 ? a : n;
        for (int y = 0; y < kTex; y++) {
            for (int x = 0; x < kTex; x++) {
                const float sx = (x + 0.5f) * kProc / kTex - 0.5f, sy = (y + 0.5f) * kProc / kTex - 0.5f;
                const int x0 = static_cast<int>(std::floor(sx)), y0 = static_cast<int>(std::floor(sy));
                const float fx = sx - x0, fy = sy - y0;
                for (int c = 0; c < 4; c++) {
                    auto at = [&](int xx, int yy) {
                        return static_cast<float>(src[(static_cast<size_t>((yy + kProc) % kProc) * kProc + (xx + kProc) % kProc) * 4 + c]);
                    };
                    const float v = (at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx) * (1 - fy)
                                  + (at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx) * fy;
                    dst[(static_cast<size_t>(y) * kTex + x) * 4 + c] = static_cast<uint8_t>(std::lround(v));
                }
            }
        }
    }
}

} // namespace w3d::procedural
