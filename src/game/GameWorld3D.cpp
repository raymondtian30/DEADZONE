#include <algorithm>
#include <array>
#include <map>
#include <functional>
#include <cmath>
#include <cstdint>

#include "core/PerfStats.h"
#include "effects/Blast.h"
#include "world/WarehouseRoof.h"
#include "game/Game.h"
#include "game/WorldMeshParts.h"
#include "game/WorldSprites.h"
#include "game/WorldEffects.h"
#include "core/DustMotes.h"
#include "core/ToneMap.h"
#include "gfx/FloorPaint.h"
#include "gfx/SoldierGpu.h"
#include "gfx/WorldProjection.h"
#include "gfx/WorldModel.h"
#include "gfx/GroundCover.h"
#include "platform/ogre/WorldWet.h"
#include "world/Materials.h"

using namespace cfg;

// The level as solid, textured 3D geometry for the GPU renderer: floors and ceilings from the zones, every wall
// and prop as a real box (windows cut through, broken panes open), lamps, light panels and doors.

namespace worldmesh {

uint32_t mix32(uint32_t h) {
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    return h ^ (h >> 16);
}
uint32_t hash2(int a, int b) { return mix32(static_cast<uint32_t>(a) * 0x9E3779B1u ^ mix32(static_cast<uint32_t>(b) + 0x632BE5ABu)); }

void floorQuad(w3d::MeshData& m, float x0, float y0, float x1, float y1, float z, bool up, uint32_t rgb, w3d::Mat mat,
               float glow = 0) {
    const float a[3] = {x0, y0, z}, b[3] = {x1, y0, z}, c[3] = {x1, y1, z}, d[3] = {x0, y1, z};
    const float n[3] = {0, 0, up ? 1.0f : -1.0f};
    m.quad(a, b, c, d, n, rgb, mat, glow);
}

w3d::Mat floorMat(ZoneType z, bool patch) {
    switch (z) {
        case ZoneType::Street: return w3d::kAsphalt;
        case ZoneType::Courtyard: return patch ? w3d::kGrass : w3d::kPavers;
        case ZoneType::Yard: return w3d::kGravel;
        case ZoneType::Field: return w3d::kRockSoil;
        case ZoneType::Interior: return w3d::kTiles;
        case ZoneType::Warehouse: return w3d::kConcrete;
        case ZoneType::Basement: return w3d::kConcrete;
    }
    return w3d::kConcrete;
}

uint32_t floorRgb(ZoneType z, bool patch) {
    switch (z) {
        case ZoneType::Street: return 0x56585e;
        case ZoneType::Courtyard: return patch ? 0x5f9a3c : 0xc2b49a;
        case ZoneType::Yard: return 0x9a8c74;
        case ZoneType::Field: return patch ? 0x8a7a5c : 0x5e8a3a;
        case ZoneType::Interior: return 0xc9c3b6;
        case ZoneType::Warehouse: return 0x9a9890;
        case ZoneType::Basement: return 0x7a7a74;
    }
    return 0x808080;
}

// A six-sided solid from its eight corners (bottom four then top four, both counter-clockwise from above).
void hexa(w3d::MeshData& m, const float c[8][3], uint32_t rgb, w3d::Mat mat, float glow) {
    static const int faces[6][4] = {{0, 3, 7, 4}, {1, 2, 6, 5}, {0, 1, 5, 4}, {3, 2, 6, 7}, {4, 5, 6, 7}, {0, 1, 2, 3}};
    float mid[3] = {0, 0, 0};
    for (int i = 0; i < 8; i++) {
        for (int k = 0; k < 3; k++) {
            mid[k] += c[i][k] / 8;
        }
    }
    for (const auto& f : faces) {
        const float* a = c[f[0]];
        const float* b = c[f[1]];
        const float* d = c[f[3]];
        float n[3] = {(b[1] - a[1]) * (d[2] - a[2]) - (b[2] - a[2]) * (d[1] - a[1]),
                      (b[2] - a[2]) * (d[0] - a[0]) - (b[0] - a[0]) * (d[2] - a[2]),
                      (b[0] - a[0]) * (d[1] - a[1]) - (b[1] - a[1]) * (d[0] - a[0])};
        const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (len < 1e-6f) {
            continue;
        }
        float fc[3] = {0, 0, 0};
        for (int k = 0; k < 4; k++) {
            for (int j = 0; j < 3; j++) {
                fc[j] += c[f[k]][j] / 4;
            }
        }
        const float out = (fc[0] - mid[0]) * n[0] + (fc[1] - mid[1]) * n[1] + (fc[2] - mid[2]) * n[2];
        for (float& v : n) {
            v /= (out < 0 ? -len : len);
        }
        m.quad(c[f[0]], c[f[1]], c[f[2]], c[f[3]], n, rgb, mat, glow);
    }
}

// A colour scaled toward black (k < 1) or white-ish (k > 1), channels clamped.
uint32_t shade32(uint32_t c, float k) {
    auto ch = [&](int sh) { return std::min(255u, static_cast<uint32_t>(std::max(0.0f, static_cast<float>((c >> sh) & 255) * k))); };
    return (ch(16) << 16) | (ch(8) << 8) | ch(0);
}

// A compact pleated/ribbed columnar cactus with two curved arms (for planters and office pots).
void ribbedCactus(w3d::MeshData& m, float cx, float cy, float z0, float radius, float height, uint32_t seed) {
    using namespace w3d;
    auto flutedTube = [&](const std::vector<std::array<float, 3>>& pts, const std::vector<float>& rads,
                          int ribs, uint32_t ridgeRgb, uint32_t troughRgb) {
        const int nSeg = ribs * 2;
        const size_t nR = pts.size();
        if (nR < 2) return;
        std::vector<std::array<float, 3>> e1(nR), e2(nR), tang(nR);
        for (size_t i = 0; i < nR; ++i) {
            const auto& a = pts[i > 0 ? i - 1 : 0];
            const auto& b = pts[i + 1 < nR ? i + 1 : nR - 1];
            float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2];
            const float l = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (l > 1e-6f) { dx /= l; dy /= l; dz /= l; } else { dx = 0; dy = 0; dz = 1; }
            tang[i] = {dx, dy, dz};
            const float rx = std::fabs(dx) < 0.85f ? 1.0f : 0.0f, ry = std::fabs(dx) < 0.85f ? 0.0f : 1.0f;
            float u1 = dy * 0 - dz * ry, u2 = dz * rx - dx * 0, u3 = dx * ry - dy * rx;
            const float ul = std::sqrt(u1 * u1 + u2 * u2 + u3 * u3);
            u1 /= ul; u2 /= ul; u3 /= ul;
            e1[i] = {u1, u2, u3};
            e2[i] = {dy * u3 - dz * u2, dz * u1 - dx * u3, dx * u2 - dy * u1};
        }
        auto emitTri = [&](const float* p0, const float* p1, const float* p2, uint32_t col) {
            const float ux = p1[0] - p0[0], uy = p1[1] - p0[1], uz = p1[2] - p0[2];
            const float vx = p2[0] - p0[0], vy = p2[1] - p0[1], vz = p2[2] - p0[2];
            float n[3] = {uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx};
            const float nl = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            if (nl < 1e-6f) return;
            for (float& c : n) c /= nl;
            m.quad(p0, p1, p2, p2, n, col, kPlastic);
        };
        std::vector<std::vector<std::array<float, 3>>> ring(nR, std::vector<std::array<float, 3>>(static_cast<size_t>(nSeg)));
        for (size_t i = 0; i < nR; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(nR - 1);
            const float fade = t < 0.85f ? 1.0f : std::max(0.15f, (1.0f - t) / 0.15f);
            for (int s = 0; s < nSeg; ++s) {
                const float th = 6.2831853f * s / nSeg;
                const float flute = 1.0f + fade * ((s & 1) ? -0.17f : 0.17f);
                const float r = std::max(0.1f, rads[i] * flute);
                const float c = std::cos(th), sn = std::sin(th);
                ring[i][static_cast<size_t>(s)] = {
                    pts[i][0] + (e1[i][0] * c + e2[i][0] * sn) * r,
                    pts[i][1] + (e1[i][1] * c + e2[i][1] * sn) * r,
                    pts[i][2] + (e1[i][2] * c + e2[i][2] * sn) * r,
                };
            }
        }
        for (size_t i = 0; i + 1 < nR; ++i) {
            for (int s = 0; s < nSeg; ++s) {
                const int s2 = (s + 1) % nSeg;
                const uint32_t col = (s & 1) ? troughRgb : ridgeRgb;
                emitTri(ring[i][static_cast<size_t>(s)].data(), ring[i][static_cast<size_t>(s2)].data(),
                        ring[i + 1][static_cast<size_t>(s2)].data(), col);
                emitTri(ring[i][static_cast<size_t>(s)].data(), ring[i + 1][static_cast<size_t>(s2)].data(),
                        ring[i + 1][static_cast<size_t>(s)].data(), col);
            }
        }
        const float tip[3] = {pts.back()[0] + tang.back()[0] * rads.back() * 0.4f,
                              pts.back()[1] + tang.back()[1] * rads.back() * 0.4f,
                              pts.back()[2] + tang.back()[2] * rads.back() * 0.4f};
        for (int s = 0; s < nSeg; ++s) {
            emitTri(ring.back()[static_cast<size_t>(s)].data(),
                    ring.back()[static_cast<size_t>((s + 1) % nSeg)].data(), tip, ridgeRgb);
        }
    };
    const uint32_t ridge = 0x4c7442, trough = 0x2f4c2a;
    // Main column
    std::vector<std::array<float, 3>> stem;
    std::vector<float> stemR;
    for (int i = 0; i < 6; ++i) {
        const float t = i / 5.0f;
        const float r = t < 0.8f ? radius * (0.86f + 0.16f * std::sin(t * 2.5f)) : radius * 0.55f;
        stem.push_back({cx, cy, z0 + t * height});
        stemR.push_back(r);
    }
    flutedTube(stem, stemR, 8, ridge, trough);
    // Two asymmetric curved ribbed arms
    const float baseAz = ((seed & 255) / 255.0f) * 6.2831853f;
    for (int a = 0; a < 2; ++a) {
        const float az = baseAz + (a == 0 ? 0.0f : 3.05f);
        const float ax = std::cos(az), ay = std::sin(az);
        const float az0 = z0 + height * (a == 0 ? 0.34f : 0.46f);
        const float outL = radius * (a == 0 ? 2.1f : 1.85f);
        const float rise = height * (a == 0 ? 0.38f : 0.28f);
        const float ar = radius * 0.68f;
        std::vector<std::array<float, 3>> arm = {
            {cx, cy, az0},
            {cx + ax * outL * 0.65f, cy + ay * outL * 0.65f, az0 + outL * 0.12f},
            {cx + ax * outL, cy + ay * outL, az0 + outL * 0.68f},
            {cx + ax * outL, cy + ay * outL, az0 + outL * 0.68f + rise * 0.72f},
            {cx + ax * outL, cy + ay * outL, az0 + outL * 0.68f + rise},
        };
        std::vector<float> armR = {ar * 0.65f, ar, ar * 0.98f, ar * 0.92f, ar * 0.42f};
        flutedTube(arm, armR, 6, ridge, trough);
    }
}

// A car in its own frame: x along its length (front at +x), y across, centred on the origin, z up from the road.
// A car's lower body as one rounded, smoothly shaded shell (#194): cross-sections along its length with rounded
// shoulders and a slight tumblehome, the corners rounded in plan, the bonnet sloping to a rounded nose and the boot
// deck to a rounded tail, the cabin's waist flat between c0 and c1, and the sill rising over each axle into a wheel
// arch; the bonnet and boot lid are crowned across. About 550 triangles.
void carShell(w3d::MeshData& m, float L, float W, float sill, float belt, float c0, float c1, float wheelR,
              const float (&axles)[2], float archR, uint32_t paint) {
    using namespace w3d;
    constexpr float kRound = 6.0f, kPlan = 9.0f;
    auto topAt = [&](float x) {
        if (x >= c1) {   // bonnet: down from the windscreen's foot, then round over the nose
            const float k = L - kRound;
            if (x <= k) return belt - 1 - 5 * (x - c1) / std::max(1.0f, k - c1);
            const float d = std::min(kRound, x - k);
            return belt - 6 - kRound + std::sqrt(kRound * kRound - d * d);
        }
        if (x <= c0) {   // boot deck, rounded over the tail
            const float k = -L + kRound;
            if (x >= k) return belt - 1 - 2 * (c0 - x) / std::max(1.0f, c0 - k);
            const float d = std::min(kRound, k - x);
            return belt - 3 - kRound + std::sqrt(kRound * kRound - d * d);
        }
        return belt - 1;
    };
    auto halfWidth = [&](float x) {
        const float d = std::min(kPlan, std::max(0.0f, std::fabs(x) - (L - kPlan)));
        return W - kPlan + std::sqrt(kPlan * kPlan - d * d);
    };
    auto bottomAt = [&](float x, float zt) {
        float zb = sill;
        for (float ax : axles) {
            const float dx = std::fabs(x - ax);
            if (dx <= archR) {
                zb = std::max(zb, std::min(wheelR + std::sqrt(archR * archR - dx * dx), zt - 4.5f));
            }
        }
        return zb;
    };
    // Stations: close together at the rounded ends and round each arch, which gets a near-vertical front and back.
    std::vector<float> xs = {-L, -L + 1.6f, -L + 3.5f, -L + kRound, c0, 0, c1, L - kRound, L - 3.5f, L - 1.6f, L};
    for (float ax : axles) {
        for (int k = -3; k <= 3; k++) xs.push_back(ax + archR * k / 3.0f);
        xs.push_back(ax - archR - 0.4f);
        xs.push_back(ax + archR + 0.4f);
    }
    std::sort(xs.begin(), xs.end());
    std::vector<float> st;
    for (float x : xs) {
        if (x >= -L && x <= L && (st.empty() || x - st.back() > 0.3f)) st.push_back(x);
    }
    if (st.back() < L) st.back() = L;
    // The ring round each station (y, z), counter-clockwise seen from the front: bottom chamfers, sides, shoulders.
    constexpr int kRing = 11;   // five a side and the crown on the centre line
    const size_t ns = st.size();
    std::vector<std::array<float, 3>> p(ns * kRing);
    std::vector<float> midZ(ns);
    for (size_t k = 0; k < ns; k++) {
        const float x = st[k], zt = topAt(x), zb = bottomAt(x, zt), w = halfWidth(x), h = zt - zb;
        const float cb = std::min(2.5f, h * 0.2f), rs = std::min(7.0f, h * 0.35f), ws = w - 0.6f;   // tumblehome
        const float half[5][2] = {{w - cb, zb}, {w, zb + cb}, {ws, zt - rs}, {ws - rs + rs * 0.7071f, zt - rs + rs * 0.7071f}, {ws - rs, zt}};
        for (int i = 0; i < 5; i++) {
            p[k * kRing + i] = {x, half[i][0], half[i][1]};
            p[k * kRing + kRing - 1 - i] = {x, -half[i][0], half[i][1]};
        }
        const float crown = x < c0 || x > c1 ? std::min(1.8f, h * 0.15f) : 0.0f;   // bonnet and boot lid curve across
        p[k * kRing + 5] = {x, 0.0f, zt + crown};
        midZ[k] = (zb + zt) * 0.5f;
    }
    // Smooth normals from the neighbours along and round, turned outward.
    const uint32_t base = static_cast<uint32_t>(m.v.size());
    auto at = [&](size_t k, int i) { return p[k * kRing + static_cast<size_t>((i + kRing) % kRing)]; };
    for (size_t k = 0; k < ns; k++) {
        for (int i = 0; i < kRing; i++) {
            const auto a0 = at(k > 0 ? k - 1 : k, i), a1 = at(k + 1 < ns ? k + 1 : k, i), r0 = at(k, i - 1), r1 = at(k, i + 1);
            const float ta[3] = {a1[0] - a0[0], a1[1] - a0[1], a1[2] - a0[2]}, tr[3] = {r1[0] - r0[0], r1[1] - r0[1], r1[2] - r0[2]};
            float n[3] = {ta[1] * tr[2] - ta[2] * tr[1], ta[2] * tr[0] - ta[0] * tr[2], ta[0] * tr[1] - ta[1] * tr[0]};
            const auto q = at(k, i);
            const float out = n[1] * q[1] + n[2] * (q[2] - midZ[k]);
            const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            for (float& c : n) c = len < 1e-6f ? 0.0f : c / (out < 0 ? -len : len);
            Vert v;
            v.x = q[0];
            v.y = q[1];
            v.z = q[2];
            v.nx = n[0];
            v.ny = n[1];
            v.nz = n[2];
            v.r = static_cast<uint8_t>((paint >> 16) & 255);
            v.g = static_cast<uint8_t>((paint >> 8) & 255);
            v.b = static_cast<uint8_t>(paint & 255);
            v.a = 255;
            v.mat = static_cast<float>(kCarPaint);
            v.glow = 0;
            m.v.push_back(v);
        }
    }
    for (size_t k = 0; k + 1 < ns; k++) {
        for (int i = 0; i < kRing; i++) {
            const uint32_t a = base + static_cast<uint32_t>(k * kRing + i), b = base + static_cast<uint32_t>(k * kRing + (i + 1) % kRing);
            m.idx.insert(m.idx.end(), {a, a + kRing, b + kRing, a, b + kRing, b});
        }
    }
    // Flat nose and tail faces (the bumpers and lights sit on them).
    for (int e = 0; e < 2; e++) {
        const size_t k = e == 0 ? 0 : ns - 1;
        std::vector<std::array<float, 3>> ring(kRing);
        for (int i = 0; i < kRing; i++) ring[static_cast<size_t>(i)] = at(k, i);
        const float n[3] = {e == 0 ? -1.0f : 1.0f, 0, 0};
        for (int i = 1; i + 1 < kRing; i++) {
            const float* a = ring[0].data();
            const float* b = ring[static_cast<size_t>(i)].data();
            const float* c = ring[static_cast<size_t>(i + 1)].data();
            m.quad(a, b, c, c, n, paint, kCarPaint);
        }
    }
}

// The glasshouse (#194): side windows leaning in to the roof, and one curved skin over the top running from the rear
// window over the roof to the windscreen, bowed across the car. a: half width at the waist, b: at the roof; rear and
// front are where the roof starts and ends between the pillar feet c0 and c1.
void carGreenhouse(w3d::MeshData& m, float c0, float rear, float front, float c1, float a, float b, float base, float roof,
                   float crown, uint32_t paint, bool glassOut) {
    using namespace w3d;
    constexpr int kAlong = 7, kAcross = 5;
    const float rb = (rear - c0) * 0.5f, fb = (c1 - front) * 0.5f;
    // Along the car: x, height of the edge, half width of the edge, crown. The window middles bulge a touch.
    const float st[kAlong][4] = {{c0, base, a, 0.8f},
                                 {c0 + rb, (base + roof) * 0.5f + 0.5f, (a + b) * 0.5f, crown * 0.8f},
                                 {rear, roof, b, crown},
                                 {(rear + front) * 0.5f, roof, b, crown},
                                 {front, roof, b, crown},
                                 {c1 - fb, (base + roof) * 0.5f + 0.5f, (a + b) * 0.5f, crown * 0.8f},
                                 {c1, base, a, 0.8f}};
    const uint32_t pane = glassOut ? 0x0c0d0fu : 0x24303cu;
    const Mat paneMat = glassOut ? kPlastic : kGlass;
    auto at = [&](int k, int j) {
        const float u = 1.0f - 2.0f * static_cast<float>(j) / (kAcross - 1);   // +1 one side .. -1 the other
        return std::array<float, 3>{st[k][0], st[k][2] * u, st[k][1] + st[k][3] * (1 - u * u)};
    };
    auto push = [&](const std::array<float, 3>& q, const std::array<float, 3>& n, uint32_t rgb, Mat mat) {
        Vert v;
        v.x = q[0];
        v.y = q[1];
        v.z = q[2];
        v.nx = n[0];
        v.ny = n[1];
        v.nz = n[2];
        v.r = static_cast<uint8_t>((rgb >> 16) & 255);
        v.g = static_cast<uint8_t>((rgb >> 8) & 255);
        v.b = static_cast<uint8_t>(rgb & 255);
        v.a = 255;
        v.mat = static_cast<float>(mat);
        v.glow = 0;
        m.v.push_back(v);
    };
    auto normalAt = [&](int k, int j) {
        const auto a0 = at(std::max(0, k - 1), j), a1 = at(std::min(kAlong - 1, k + 1), j);
        const auto r0 = at(k, std::max(0, j - 1)), r1 = at(k, std::min(kAcross - 1, j + 1));
        const float ta[3] = {a1[0] - a0[0], a1[1] - a0[1], a1[2] - a0[2]}, tr[3] = {r1[0] - r0[0], r1[1] - r0[1], r1[2] - r0[2]};
        std::array<float, 3> n = {ta[1] * tr[2] - ta[2] * tr[1], ta[2] * tr[0] - ta[0] * tr[2], ta[0] * tr[1] - ta[1] * tr[0]};
        const float l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        for (float& c : n) c = l < 1e-6f ? 0.0f : c / (n[2] < 0 ? -l : l);
        return n;
    };
    for (int k = 0; k + 1 < kAlong; k++) {
        const bool roofed = k >= 2 && k < 4;
        for (int j = 0; j + 1 < kAcross; j++) {
            const uint32_t i = static_cast<uint32_t>(m.v.size()), rgb = roofed ? paint : pane;
            const Mat mat = roofed ? kCarPaint : paneMat;
            push(at(k, j), normalAt(k, j), rgb, mat);
            push(at(k + 1, j), normalAt(k + 1, j), rgb, mat);
            push(at(k + 1, j + 1), normalAt(k + 1, j + 1), rgb, mat);
            push(at(k, j + 1), normalAt(k, j + 1), rgb, mat);
            m.idx.insert(m.idx.end(), {i, i + 1, i + 2, i, i + 2, i + 3});
        }
        // The side windows under this stretch of the skin.
        for (float sy : {1.0f, -1.0f}) {
            const float lean = std::sqrt((roof - base) * (roof - base) + (a - b) * (a - b));
            const std::array<float, 3> n = {0, sy * (roof - base) / lean, (a - b) / lean};
            const std::array<float, 3> low0 = {st[k][0], sy * a, base}, low1 = {st[k + 1][0], sy * a, base};
            const std::array<float, 3> up0 = {st[k][0], sy * st[k][2], st[k][1]}, up1 = {st[k + 1][0], sy * st[k + 1][2], st[k + 1][1]};
            const uint32_t i = static_cast<uint32_t>(m.v.size());
            push(low0, n, pane, paneMat);
            push(low1, n, pane, paneMat);
            push(up1, n, pane, paneMat);
            push(up0, n, pane, paneMat);
            auto tri = [&](uint32_t x, uint32_t y, uint32_t z) {   // wound to face out on both sides
                m.idx.insert(m.idx.end(), {i + x, i + (sy > 0 ? y : z), i + (sy > 0 ? z : y)});
            };
            if (k + 2 < kAlong) tri(0, 2, 1);   // (at the two ends one corner has no height: one triangle)
            if (k > 0) tri(0, 3, 2);
        }
    }
}

void carBody(w3d::MeshData& m, float len, float wid, float top, uint32_t paint, bool glassOut, int style,
             bool wrecked) {
    using namespace w3d;
    const float L = len / 2, W = wid / 2;
    const float wheelR = std::min(top * 0.22f, wid * 0.2f);
    const float sill = wheelR * 0.5f, belt = top * 0.52f;
    const float c0 = -L + len * 0.18f, c1 = L - len * 0.22f;
    const float axles[2] = {-L + len * 0.19f, L - len * 0.2f}, archR = wheelR + 2.2f;
    // Lower body: one rounded shell with wheel arches; dark wheel wells behind the wheels and a floor pan between.
    carShell(m, L, W, sill, belt, c0, c1, wheelR, axles, archR, paint);
    for (float ax : axles) {
        m.box(ax - archR + 0.6f, -W + 12, sill - 1, ax + archR - 0.6f, W - 12, belt - 6, 0x121314, kRubber);
    }
    m.box(axles[0] + archR, -W + 3, sill - 2, axles[1] - archR, W - 3, sill + 0.5f, 0x1a1b1e, kRubber);
    // Bumpers, grille, number plates.
    m.box(L - 3, -W + 6, sill + 1, L + 2, W - 6, sill + 9, 0x2a2b2e, kPlastic, 0, false);
    m.box(-L - 2, -W + 6, sill + 1, -L + 3, W - 6, sill + 9, 0x2a2b2e, kPlastic, 0, false);
    m.box(L - 2, -W * 0.45f, sill + 10, L + 0.6f, W * 0.45f, belt - 12, 0x16171a, kDiamond, 0, false);
    m.box(L + 0.5f, -9, sill + 2, L + 2.6f, 9, sill + 8, 0xf2f0e6, kPlastic, 0, false);
    m.box(-L - 2.6f, -9, sill + 10, -L - 0.5f, 9, sill + 16, 0xf2f0e6, kPlastic, 0, false);
    // Burnt-out cars keep the lamp housings, with sooted lenses and no glow.
    for (float sy : {-1.0f, 1.0f}) {
        m.box(L - 5, sy * W * 0.62f - 6, belt - 14, L + 0.6f, sy * W * 0.62f + 6, belt - 9,
              wrecked ? 0x363432 : 0xfff4d0, wrecked ? kPlastic : kGlass, wrecked ? 0.0f : 0.6f, false);
        m.box(-L - 0.8f, sy * W * 0.66f - 6, belt - 14, -L + 3, sy * W * 0.66f + 6, belt - 9,
              wrecked ? 0x391f1e : 0xd02020, wrecked ? kPlastic : kGlass, wrecked ? 0.0f : 0.4f, false);
    }
    // Cabin: raked windscreen and rear window, tinted glass, pillars and a painted roof.
    const float inset = wid * 0.07f, roof = top - 2.5f;
    const float rake = len * 0.12f;
    // Every style keeps the cabin footprint (cover and hit tests use it). Style 0 is a saloon, 1 a hatchback with a
    // steeper back, 2 an estate whose roof runs almost to the tail.
    const float rear = c0 + rake * (style == 1 ? 0.35f : style == 2 ? 0.1f : 0.7f);
    // The shell ends at belt - 1. A recessed rubber gasket bridges it to
    // the panes so the glass bottom never shares the paint's depth plane.
    const float glassBase = belt + 0.5f;
    const float trim = W - inset + 0.9f;
    m.box(c0 - 0.6f, -trim, belt - 2, c1 + 0.6f, trim, glassBase + 0.45f, 0x191d20, kRubber, 0, false);
    carGreenhouse(m, c0, rear, c1 - rake, c1, W - inset, W - inset - 4, glassBase, roof, top - roof, paint, glassOut);
    if (glassOut) {
        // Glass left in the corners of the frame.
        m.box(rear, -W + inset + 3, roof - 4, rear + 3, -W + inset + 7, roof - 1, 0x24303c, kPlastic, 0, false);
    }
    if (style == 1) {
        // A shallow spoiler over the rear glass with a high-mounted stop lamp.
        m.box(rear - 4, -W + inset + 4, roof - 1, rear + 3, W - inset - 4, roof + 0.8f, paint, kCarPaint, 0, false);
        m.box(rear - 4.3f, -8, roof - 0.7f, rear - 4, 8, roof + 0.5f, 0x922222, kGlass, 0, false);
    } else if (style == 2) {
        for (float sy : {-1.0f, 1.0f}) {   // roof rails
            const float y = sy * (W - inset - 8);
            m.box(rear + 2, y - 0.8f, roof, c1 - rake - 2, y + 0.8f, top + 1.2f, 0x1e1f22, kPlastic, 0, false);
        }
    }
    const float mx = (c0 + c1) * 0.5f;
    for (float sy : {-1.0f, 1.0f}) {
        // Door shut lines and lower trim stop short of the wheel wells.
        const float side = sy * (W - 0.3f);
        const float left = axles[0] + archR + 1, right = axles[1] - archR - 1;
        for (float x : {left, mx, right}) {
            m.box(x - 0.35f, side - 0.5f, sill + 3, x + 0.35f, side + 0.5f, belt - 8,
                  0x222326, kRubber, 0, false);
        }
        m.box(left, side - 0.7f, sill + 2, right, side + 0.7f, sill + 4, 0x222326, kRubber, 0, false);
        // Follow the glass inward to the roof. A vertical centre post
        // would float clear of the narrower roof at its upper end.
        auto pillar = [&](float foot, float crown, float half) {
            const float y = sy * (W - inset), upper = y - sy * 4;
            const float z = belt - 1;
            const float frame[8][3] = {
                {foot - half, y - 1, z}, {foot + half, y - 1, z},
                {foot + half, y + 1, z}, {foot - half, y + 1, z},
                {crown - half, upper - 1, roof}, {crown + half, upper - 1, roof},
                {crown + half, upper + 1, roof}, {crown - half, upper + 1, roof}};
            hexa(m, frame, paint, kCarPaint);
        };
        pillar(c0 + 1, rear + 1, 2.0f);   // follows the hatchback's steeper back too
        pillar(mx, mx, 2.5f);
        pillar(c1 - 1, c1 - rake - 1, 1.5f);
        m.box(c1 - 6, sy > 0 ? W - 2 : -W - 6, belt - 2, c1 - 1, sy > 0 ? W + 6 : -W + 2, belt + 5, 0x1e1f22, kPlastic, 0, false);   // mirror
        m.box(-L + len * 0.3f, sy > 0 ? W - 0.5f : -W - 1.2f, belt - 12, -L + len * 0.3f + 8, sy > 0 ? W + 1.2f : -W + 0.5f,
              belt - 10, 0xb8bcc0, kPlastic, 0, false);   // door handle, rear
        m.box(len * 0.06f, sy > 0 ? W - 0.5f : -W - 1.2f, belt - 12, len * 0.06f + 8, sy > 0 ? W + 1.2f : -W + 0.5f,
              belt - 10, 0xb8bcc0, kPlastic, 0, false);   // door handle, front
    }
    // Wheels in their arches: tyre, then a pale hub, a hub cap and a ring of wheel nuts.
    for (int w = 0; w < 4; w++) {
        const float along = axles[w < 2 ? 0 : 1];
        const float acr = (w % 2 == 0) ? -W + 5 : W - 5;
        const float side = (w % 2 == 0) ? -1.0f : 1.0f;
        m.wheel(along, acr, wheelR, wheelR, 6, true, 20, 0x18181a, kRubber);
        // The backs of the hub, cap and nuts are buried in the wheel.
        const int outward = side < 0 ? -1 : 1;
        m.wheel(along, acr + side * 1.2f, wheelR, wheelR * 0.55f, 5.2f, true, 16, 0xa8acb0, kPlastic, outward);
        m.wheel(along, acr + side * 6.6f, wheelR, wheelR * 0.16f, 0.8f, true, 8, 0x5a5e64, kPlastic, outward);   // hub cap
        for (int k = 0; k < 5; k++) {
            const float a = 6.2831853f * k / 5;
            m.wheel(along + std::cos(a) * wheelR * 0.3f, acr + side * 6.4f, wheelR + std::sin(a) * wheelR * 0.3f, wheelR * 0.05f, 0.7f, true, 6,
                    0x303236, kPlastic, outward);   // wheel nuts
        }
    }
    // Exhaust tail pipe, number-plate light and a roof aerial.
    m.box(-L - 5, W * 0.55f - 1.6f, sill + 1.4f, -L - 1, W * 0.55f + 1.6f, sill + 4.6f, 0x7c8084, kPlastic, 0, false);
    m.box(-L - 3.2f, -3, sill + 16, -L - 0.5f, 3, sill + 16.8f, 0x2a2b2e, kPlastic, 0, false);
    m.box(-L + len * 0.3f, -0.6f, top, -L + len * 0.3f + 1.2f, 0.6f, top + 10, 0x1e1f22, kPlastic, 0, false);
}

// Appends src to m turned by angle (about z) and moved to (x, y).
void placeMesh(w3d::MeshData& m, const w3d::MeshData& src, float x, float y, float angle) {
    const float c = std::cos(angle), s = std::sin(angle);
    const uint32_t base = static_cast<uint32_t>(m.v.size());
    for (w3d::Vert v : src.v) {
        const float px = v.x * c - v.y * s, py = v.x * s + v.y * c;
        const float nx = v.nx * c - v.ny * s, ny = v.nx * s + v.ny * c;
        v.x = px + x;
        v.y = py + y;
        v.nx = nx;
        v.ny = ny;
        m.v.push_back(v);
    }
    for (uint32_t i : src.idx) {
        m.idx.push_back(base + i);
    }
}

} // namespace worldmesh

using namespace worldmesh;

uint64_t Game::worldSignature(bool instanced) const {
    uint64_t h = 1469598103934665603ull;
    auto add = [&](uint64_t v) { h = (h ^ v) * 1099511628211ull; };
    add(static_cast<uint64_t>(mapW) << 20 | static_cast<uint64_t>(mapH));
    add(walls.size());
    for (size_t i = 0; i < walls.size(); i++) {
        const IRect& r = walls[i];
        add(static_cast<uint64_t>(static_cast<uint32_t>(r.x)) << 32 | static_cast<uint32_t>(r.y));
        add(static_cast<uint64_t>(static_cast<uint32_t>(r.width)) << 32 | static_cast<uint32_t>(r.height));
        add(static_cast<uint64_t>(wallHeight[i] * 1000) << 16 | wallTint[i] << 8 | static_cast<uint8_t>(wallMat[i]));
        if (wallMat[i] == WallMat::Car && i < wallHp.size() && wallHp[i] < 0) {
            add(9);   // a burnt-out parked car draws dark
        }
    }
    add(decor.size());
    add(brokenPanes.size());
    uint64_t panes = 0;
    for (int k : brokenPanes) {
        panes += mix32(static_cast<uint32_t>(k));
    }
    add(panes);
    for (const LightFixture& l : lights) {
        add(l.broken ? 1 : 2);
    }
    add(envLook.lampsOn ? 3 : 4);
    add(doors.size());
    for (const Door& d : doors) {
        add(d.sealed ? 5 : d.barricaded ? 8 : 6);
    }
    add(zones.size());
    add(static_cast<uint64_t>(levelKind) + 7);
    if (instanced) add(UINT64_MAX); // Camera distance selects model detail independently of the shell.
    else add(static_cast<uint64_t>(static_cast<int>(player.x / 400.0)) << 32 |
        static_cast<uint32_t>(static_cast<int>(player.y / 400.0)));
    return h;
}

// The out-of-doors face of a building wall: a gutter under the coping, a drainpipe down one end, a lintel over each
// window with a rain streak under its sill, and now and then an air-conditioning unit, a sign or a crack. Only
// walls with a room on one side and the open air on the other get them, and only on the open-air face; the
// pieces stand out a few units at most (less than a body's width), so they never need to block anything.
int Game::outdoorFace(size_t i) const {
    const IRect& r = walls[i];
    const bool alongX = r.width >= r.height;
    const float A0 = static_cast<float>(alongX ? r.x : r.y), len = static_cast<float>(alongX ? r.width : r.height);
    const float c0 = static_cast<float>(alongX ? r.y : r.x), c1 = c0 + static_cast<float>(alongX ? r.height : r.width);
    // From the zone rectangles themselves (the zone grid's cells are coarser than a wall is thick).
    auto outsideAt = [&](float along, float across) {
        const int px = static_cast<int>(alongX ? along : across), py = static_cast<int>(alongX ? across : along);
        ZoneType z = baseZone;
        for (const Zone& zr : zones) {
            if (zr.r.contains(px, py)) {
                z = zr.type;   // later zones win, as in the zone grid
            }
        }
        return outdoor(z);
    };
    // A quarter, half and three quarters along: all three must agree.
    int face = 0;
    for (float f : {0.25f, 0.5f, 0.75f}) {
        const float a = A0 + len * f;
        const bool lowOut = outsideAt(a, c0 - 24), highOut = outsideAt(a, c1 + 24);
        const int here = lowOut == highOut ? 0 : highOut ? 1 : -1;
        if (f > 0.3f && here != face) {
            return 0;
        }
        face = here;
    }
    return face;
}

void Game::addFacadeDetail(w3d::MeshData& m, size_t i, uint32_t rgb, float top, bool storey) const {
    using namespace w3d;
    const IRect& r = walls[i];
    const bool alongX = r.width >= r.height;
    const float x0 = static_cast<float>(r.x), y0 = static_cast<float>(r.y);
    const float x1 = static_cast<float>(r.x + r.width), y1 = static_cast<float>(r.y + r.height);
    const float A0 = alongX ? x0 : y0, A1 = alongX ? x1 : y1;
    const float len = A1 - A0;
    if (len < 60) {
        return;
    }
    const float c0 = alongX ? y0 : x0, c1 = alongX ? y1 : x1;
    const int faceSide = outdoorFace(i);
    if (faceSide == 0) {
        return;   // a room on both sides, or a free-standing wall out of doors
    }
    const bool highOut = faceSide > 0;
    const float side = highOut ? 1.0f : -1.0f;
    const float face = highOut ? c1 : c0;
    // A box on the outside face: along a0..a1, height z0..z1, standing out d0..d1 from the face.
    auto out = [&](float a0, float a1, float z0, float z1, float d0, float d1, uint32_t c, Mat mt, float glow = 0) {
        a0 = std::max(a0, A0);
        a1 = std::min(a1, A1);
        if (a1 - a0 < 0.2f) {
            return;
        }
        const float e0 = std::min(face + side * d0, face + side * d1), e1 = std::max(face + side * d0, face + side * d1);
        if (alongX) {
            m.box(a0, e0, z0, a1, e1, z1, c, mt, glow);
        } else {
            m.box(e0, a0, z0, e1, a1, z1, c, mt, glow);
        }
    };
    const int idx = static_cast<int>(i);
    // Seeded by where the wall stands (not its index), so the ground floor and the floor above pick alike.
    const uint32_t h = hash2(r.x * 3 + r.y, r.width + r.height * 7);
    const bool brick = wallMat[i] == WallMat::Brick;
    const uint32_t stone = 0xd2ccc0;
    // Anchor the channel and its lip to this facade, including beside adjoining walls.
    if (!((wallTint[i] & kTintStorey) && !storey)) {
        out(A0, A1, top - 10, top - 5, 0, 5, 0x55595e, kPlastic);
        out(A0, A1, top - 7, top - 5, 5, 6, 0x6a6e72, kPlastic);
    }
    const float midC = (c0 + c1) * 0.5f;
    auto meetsWall = [&](float a) {
        const int x = static_cast<int>(alongX ? a : midC);
        const int y = static_cast<int>(alongX ? midC : a);
        return wallsIntersect(IRect{x - 1, y - 1, 2, 2}, 0.99f);
    };
    const bool startCorner = meetsWall(A0 - 1), endCorner = meetsWall(A1 + 1);
    if (len > 90 && (startCorner || endCorner)) {
        const bool atStart = startCorner && (!endCorner || (h & 1));
        const float a = atStart ? A0 + 9 : A1 - 9;
        const float zFoot = levelKind == 1 ? 0.0f : 5.0f;   // upstairs it runs on down into the pipe below
        out(a - 2.6f, a + 2.6f, zFoot, top - 9, 1.5f, 6.7f, 0x4c5054, kPlastic);
        for (float z = 26; z < top - 14; z += 44) {
            out(a - 4, a + 4, z, z + 2.2f, 0, 7.5f, 0x3a3d40, kPlastic);
        }
        if (levelKind != 1) {
            out(a - 3, a + 3, 0, 5, 1.5f, 10, 0x4c5054, kPlastic);   // the shoe, turned out at the foot
        }
    }

    // Windows: a stone lintel over each and a darker streak where the rain runs off the sill.
    const float zLow = static_cast<float>((1.0 - windows::kBottom) * kH);
    const float zHigh = static_cast<float>((1.0 - windows::kTop) * kH);
    const float W = static_cast<float>(windows::kWidth);
    std::vector<float> spans;   // window starts, kept clear by the unit and the sign
    if (isWindowWall(idx)) {
        const windows::Row row = windowRow(idx);
        for (int k = 0; k < row.count; k++) {
            if (!row.has(k)) {
                continue;
            }
            const float ws = static_cast<float>(row.windowStart(k)), we = ws + W;
            spans.push_back(ws);
            out(ws - 5, we + 5, zHigh, zHigh + 6, 0, 2.5f, brick ? 0xb8b0a2 : stone, kConcrete);
            out(ws + 3, we - 3, std::max(6.0f, zLow - 34), zLow - 5, 0, 0.6f, shade32(rgb, 0.86f), brick ? kBrick : kPlaster);
            if (storey) {
                out(ws - 5, we + 5, kH + zHigh, kH + zHigh + 6, 0, 2.5f, brick ? 0xb8b0a2 : stone, kConcrete);
            }
        }
    }
    auto clearOfWindows = [&](float a0, float a1) {
        for (float ws : spans) {
            if (a1 > ws - 6 && a0 < ws + W + 6) {
                return false;
            }
        }
        return a0 > A0 + 16 && a1 < A1 - 16;   // and of the drainpipe at either end
    };

    // An air-conditioning unit on brackets, with its grille, a fan and a drip pipe down the wall.
    if (levelKind == 0 && len > 140 && h % 3 == 0) {
        float a = A0 + len * (0.3f + 0.4f * static_cast<float>((h >> 4) & 255) / 255.0f);
        float z = kH * 0.47f;
        if (!spans.empty()) {
            a = spans[(h >> 12) % spans.size()] + W * 0.5f;   // under a window
            z = zLow - 34;
        }
        if (z > 20 && (spans.empty() ? clearOfWindows(a - 15, a + 15) : true)) {
            out(a - 15, a + 15, z, z + 19, 0.5f, 13, 0xd6d6d0, kPlastic);
            for (int k = 0; k < 4; k++) {
                out(a - 12, a + 1, z + 3 + k * 3.6f, z + 4.4f + k * 3.6f, 13, 13.7f, 0x3a3c40, kPlastic);
            }
            out(a + 3, a + 12, z + 4, z + 15, 13, 13.4f, 0x2a2c2e, kPlastic);       // the fan behind its guard
            for (int j = 0; j < 4; ++j)
                out(a + 3, a + 12, z + 4.5f + j * 3, z + 5.2f + j * 3, 13.4f, 14.2f, 0x929696, kPlastic);
            out(a + 6.5f, a + 8.5f, z + 4, z + 15, 14.2f, 14.7f, 0x8a8c90, kPlastic);
            out(a - 16, a + 16, z + 19, z + 20, 0, 14.8f, 0xb8b8b2, kCorrugated);
            out(a - 14, a - 12, z - 7, z, 0, 12, 0x34363a, kPlastic);               // brackets
            out(a + 12, a + 14, z - 7, z, 0, 12, 0x34363a, kPlastic);
            out(a + 9, a + 10.2f, 2, z, 1, 2.2f, 0x6a6c70, kPlastic);               // drip pipe
            out(a - 6, a + 6, 0.2f, z, 0, 0.5f, shade32(rgb, 0.9f), brick ? kBrick : kPlaster);   // its stain
        }
    }

    // A sign board on some walls: a frame, a coloured panel and two lines of lettering.
    if (levelKind == 0 && len > 120 && (h >> 8) % 5 == 1) {
        static const uint32_t kSigns[] = {0x2a5a9a, 0xb03228, 0x2e7a46, 0xe0b030, 0x2c2e34};
        const float sw = std::min(60.0f, len * 0.3f);
        const float a = A0 + len * (0.35f + 0.3f * static_cast<float>((h >> 16) & 255) / 255.0f);
        const float z = kH * 0.66f;
        if (clearOfWindows(a - sw / 2, a + sw / 2) || (spans.empty() && a - sw / 2 > A0 + 16 && a + sw / 2 < A1 - 16)) {
            const uint32_t col = kSigns[(h >> 20) % 5];
            out(a - sw / 2 - 1.5f, a + sw / 2 + 1.5f, z - 1.5f, z + 19.5f, 0, 1.8f, 0x222326, kPlastic);
            out(a - sw / 2, a + sw / 2, z, z + 18, 1.8f, 2.4f, col, kPlastic);
            const uint32_t ink = col == 0xe0b030 ? 0x222326 : 0xf0ece0;
            out(a - sw * 0.38f, a + sw * 0.38f, z + 10, z + 14, 2.4f, 2.7f, ink, kPlastic);
            out(a - sw * 0.3f, a + sw * 0.18f, z + 4, z + 7, 2.4f, 2.7f, ink, kPlastic);
        }
    }

    // A crack or two in render and concrete: a thin dark line stepping down the wall.
    if (!brick && (h >> 24) % 3 == 0) {
        const int cracks = 1 + static_cast<int>((h >> 27) & 1);
        for (int c = 0; c < cracks; c++) {
            const uint32_t hc = hash2(idx * 13 + c, 91);
            float a = A0 + 20 + static_cast<float>(hc % 1000) / 1000.0f * std::max(1.0f, len - 40);
            float z = top * (0.55f + 0.35f * static_cast<float>((hc >> 10) & 63) / 63.0f);
            for (int k = 0; k < 6 && z > 8; k++) {
                const float step = std::min(7 + static_cast<float>((hc >> (k * 2)) & 3) * 2, z - 6);
                const float shift = ((hc >> (16 + k)) & 1) ? 2.5f : -2.5f;
                if (clearOfWindows(a - 1, a + 1) || spans.empty()) {
                    out(a - 0.6f, a + 0.6f, z - step, z, 0, 0.7f, shade32(rgb, 0.45f), kConcrete);
                    out(std::min(a, a + shift) - 0.6f, std::max(a, a + shift) + 0.6f, z - step - 0.6f, z - step + 0.6f,
                        0, 0.7f, shade32(rgb, 0.45f), kConcrete);
                }
                a += shift;
                z -= step;
            }
        }
    }
}

void Game::appendWorldSurfaces(w3d::MeshData& m, const std::vector<IRect>& floorHoles, const std::vector<IRect>& ceilHoles) const {
    using namespace w3d;
    // A flat quad with the holes cut out of it: split round each hole it overlaps.
    std::function<void(float, float, float, float, float, bool, uint32_t, Mat, const std::vector<IRect>&, size_t)> holed;
    holed = [&](float x0, float y0, float x1, float y1, float z, bool up, uint32_t rgb, Mat mat, const std::vector<IRect>& holes,
                size_t from) {
        for (size_t k = from; k < holes.size(); k++) {
            const float hx0 = static_cast<float>(holes[k].x), hy0 = static_cast<float>(holes[k].y);
            const float hx1 = hx0 + static_cast<float>(holes[k].width), hy1 = hy0 + static_cast<float>(holes[k].height);
            if (hx1 <= x0 || hx0 >= x1 || hy1 <= y0 || hy0 >= y1) {
                continue;
            }
            if (hy0 > y0) holed(x0, y0, x1, hy0, z, up, rgb, mat, holes, k + 1);                  // below the hole
            if (hy1 < y1) holed(x0, hy1, x1, y1, z, up, rgb, mat, holes, k + 1);                  // above it
            const float my0 = std::max(y0, hy0), my1 = std::min(y1, hy1);
            if (hx0 > x0) holed(x0, my0, hx0, my1, z, up, rgb, mat, holes, k + 1);                // left of it
            if (hx1 < x1) holed(hx1, my0, x1, my1, z, up, rgb, mat, holes, k + 1);                // right of it
            return;
        }
        const size_t first = m.v.size();
        floorQuad(m, x0, y0, x1, y1, z, up, rgb, mat);
        if (up)
            for (size_t i = first; i < m.v.size(); ++i) m.v[i].paintSurface = PaintSurface::Floor;
    };
    const int gw = gridW, gh = gridH;
    auto patchAt = [&](int gx, int gy) { return (hash2(gx / 2, gy / 2) & 7) == 0; };
    for (int gy = 0; gy < gh; gy++) {
        int gx = 0;
        while (gx < gw) {
            const ZoneType z = static_cast<ZoneType>(zoneGrid[static_cast<size_t>(gy) * gw + gx]);
            const bool patch = z == ZoneType::Courtyard && patchAt(gx, gy);
            int end = gx + 1;
            while (end < gw && static_cast<ZoneType>(zoneGrid[static_cast<size_t>(gy) * gw + end]) == z
                   && (z != ZoneType::Courtyard || patchAt(end, gy) == patch)) {
                end++;
            }
            float x0 = static_cast<float>(gx * GRID_CELL), x1 = static_cast<float>(std::min(mapW, end * GRID_CELL));
            float y0 = static_cast<float>(gy * GRID_CELL), y1 = static_cast<float>(std::min(mapH, (gy + 1) * GRID_CELL));
            if (levelKind == 1) {
                // An upper floor is only its building: outside it the ground lies a storey below (belowMesh).
                const IRect& f = levelFootprint;
                x0 = std::max(x0, static_cast<float>(f.x));
                x1 = std::min(x1, static_cast<float>(f.x + f.width));
                y0 = std::max(y0, static_cast<float>(f.y));
                y1 = std::min(y1, static_cast<float>(f.y + f.height));
                if (x1 <= x0 || y1 <= y0) {
                    gx = end;
                    continue;
                }
            }
            holed(x0, y0, x1, y1, 0, true, floorRgb(z, patch), floorMat(z, patch), floorHoles, 0);
            if (!outdoor(z)) {
                // Cells are marked by any room that touches them, so the ceiling follows the rooms themselves
                // and does not hang out over the street.
                const bool shed = z == ZoneType::Warehouse;
                // A hall's roof sheeting is matte dark steel: the fine corrugated photo shimmered into stripes seen
                // at a grazing angle from below (#192). Its trusses and purlins carry the structure (appendWarehouseRoofs).
                const uint32_t rgb = shed ? 0x4c5058 : 0xe4e2dc;
                const Mat mat = shed ? kPlastic : kCeiling;
                bool clipped = false;
                for (const Zone& zn : zones) {
                    if (zn.type != z) {
                        continue;
                    }
                    const float cx0 = std::max(x0, static_cast<float>(zn.r.x)), cx1 = std::min(x1, static_cast<float>(zn.r.x + zn.r.width));
                    const float cy0 = std::max(y0, static_cast<float>(zn.r.y)), cy1 = std::min(y1, static_cast<float>(zn.r.y + zn.r.height));
                    if (cx1 > cx0 && cy1 > cy0) {
                        holed(cx0, cy0, cx1, cy1, kH, false, rgb, mat, ceilHoles, 0);
                        clipped = true;
                    }
                }
                if (!clipped) {
                    holed(x0, y0, x1, y1, kH, false, rgb, mat, ceilHoles, 0);   // the level's own base zone
                }
            }
            gx = end;
        }
    }
    // The ceiling faces down. Cap the highest storey with a weathered concrete deck
    // and raised perimeter flashing. Lower ceilings must stay clear of the floor above.
    if (levelKind == 1 && levelFootprint.width > 16 && levelFootprint.height > 16) {
        const float x = levelFootprint.x, y = levelFootprint.y;
        const float X = x + levelFootprint.width, Y = y + levelFootprint.height;
        floorQuad(m, x, y, X, Y, kH + 0.3f, true, 0xa39e93, kConcrete);
        for (float a : {x, X - 6}) m.box(a, y, kH, a + 6, Y, kH + 2, 0x696967, kCorrugated);
        for (float b : {y, Y - 6}) m.box(x + 6, b, kH, X - 6, b + 6, kH + 2, 0x696967, kCorrugated);
    }
    // Carpets and rugs: their own floor of the carpet material (fibre, relief, rough) just over the floor, in the
    // paint grid's colour, with a darker bound edge where the rug ends. Low enough (under a unit) that blood and
    // scorch on the paint grid still show on them.
    constexpr float kRugZ = 0.5f, kBindZ = 0.7f, kBindW = 2.5f;
    const float cell = static_cast<float>(PAINT_CELL);
    for (const CarpetRect& r : carpetRects(paint, mapW / PAINT_CELL, mapH / PAINT_CELL)) {
        const float x0 = r.x0 * cell, y0 = r.y0 * cell, x1 = r.x1 * cell, y1 = r.y1 * cell;
        const uint32_t rgb = carpetRgb(r.code), bind = shade32(rgb, 0.55f);
        auto rug = [&](float ax, float ay, float bx, float by, float z, uint32_t c) {
            const size_t first = m.v.size();
            floorQuad(m, ax, ay, bx, by, z, true, c, kCarpet);
            for (size_t i = first; i < m.v.size(); ++i) m.v[i].paintSurface = PaintSurface::Floor;
        };
        rug(x0, y0, x1, y1, kRugZ, rgb);
        for (const CarpetEdge& e : r.edges) {
            const float a = e.a * cell, b = e.b * cell;
            switch (e.side) {
            case 0: rug(a, y0, b, y0 + kBindW, kBindZ, bind); break;
            case 1: rug(x1 - kBindW, a, x1, b, kBindZ, bind); break;
            case 2: rug(a, y1 - kBindW, b, y1, kBindZ, bind); break;
            default: rug(x0, a, x0 + kBindW, b, kBindZ, bind); break;
            }
        }
    }
    // Ground beyond the map edge, so the world does not end in a void (upper floor: belowMesh has it).
    if (levelKind != 1) {
        const float pad = 6000, W = static_cast<float>(mapW), Hm = static_cast<float>(mapH);
        const uint32_t c = floorRgb(baseZone, false);
        const Mat fm = floorMat(baseZone, false);
        floorQuad(m, -pad, -pad, W + pad, 0, -0.5f, true, c, fm);
        floorQuad(m, -pad, Hm, W + pad, Hm + pad, -0.5f, true, c, fm);
        floorQuad(m, -pad, 0, 0, Hm, -0.5f, true, c, fm);
        floorQuad(m, W, 0, W + pad, Hm, -0.5f, true, c, fm);
    }
}

Game::DoorwayLook Game::doorwayLook(bool sealed, int wall) const {
    using namespace w3d;
    if (sealed) return {kDiamond, 0x6a6c70, kDiamond, 0x6a6c70};
    DoorwayLook look{kPlaster, 0xd8d2c6, kPlanks, 0x8c6a48};
    if (wall >= 0) wallLook(static_cast<size_t>(wall), look.mat, look.rgb);
    // Stained wood against plaster, painted white trim against brick and concrete.
    if (look.mat != kPlaster) {
        look.trimMat = kPlastic;
        look.trim = 0xece8e0;
    }
    return look;
}

void Game::appendCeilingLights(w3d::MeshData& m, const std::vector<IRect>& ceilHoles) const {
    using namespace w3d;
    // ---- ceiling light panels
    for (const LightFixture& l : lights) {
        if (l.street) {
            continue;
        }
        const bool shed = zoneAt(l.x, l.y) == ZoneType::Warehouse;
        const float hx = shed ? 22.0f : 30.0f, hy = shed ? 22.0f : 11.0f;
        const float lx = static_cast<float>(l.x), ly = static_cast<float>(l.y);
        bool overWell = false;
        for (const IRect& h : ceilHoles) {
            overWell = overWell || h.intersects({static_cast<int>(lx - hx), static_cast<int>(ly - hy), static_cast<int>(2 * hx), static_cast<int>(2 * hy)});
        }
        if (overWell) {
            continue;
        }
        floorQuad(m, lx - hx, ly - hy, lx + hx, ly + hy, kH - 0.6f, false, l.broken ? 0x202226 : 0xf4f8ff, kPlastic,
                  l.broken ? 0.0f : 1.0f);
    }
}

void Game::appendAdjacentFloors(w3d::MeshData& m) const {
    using namespace w3d;
    // ---- the other floor: the ground below an upper floor's windows and stairwell, or the floor up or down the
    // nearest staircase
    if (belowLevel == curLevel && otherLevel >= 0 && !belowMesh.v.empty()) {
        const uint32_t base = static_cast<uint32_t>(m.v.size());
        m.v.insert(m.v.end(), belowMesh.v.begin(), belowMesh.v.end());
        m.idx.reserve(m.idx.size() + belowMesh.idx.size());
        for (uint32_t k : belowMesh.idx) {
            m.idx.push_back(base + k);
        }
    }
    // ---- the upper floors of the buildings near you, for real (refreshUpperMeshes)
    if (curLevel == 0) {
        for (const UpperMesh& u : uppers_) {
            const uint32_t base = static_cast<uint32_t>(m.v.size());
            m.v.insert(m.v.end(), u.mesh.v.begin(), u.mesh.v.end());
            m.idx.reserve(m.idx.size() + u.mesh.idx.size());
            for (uint32_t k : u.mesh.idx) {
                m.idx.push_back(base + k);
            }
        }
    }
}

// Room dressing (MapLayout::decor): chairs, bins, plants, printers, whiteboards and clocks. Nothing here blocks
// anything, so it is drawn and nothing else. Built from boxes so a chair turns to its desk (a scanned model is
// only stretched into its box, never turned) and the whole set stays cheap (R12f triangle budget).
void Game::appendDecor(w3d::MeshData& m) const {
    using namespace w3d;
    for (size_t k = 0; k < decor.size(); k++) {
        const Decor& d = decor[k];
        const float x0 = static_cast<float>(d.r.x), y0 = static_cast<float>(d.r.y);
        const float x1 = x0 + d.r.width, y1 = y0 + d.r.height, cx = (x0 + x1) * 0.5f, cy = (y0 + y1) * 0.5f;
        const uint32_t hb = mix32(static_cast<uint32_t>(k * 2654435761u) ^ static_cast<uint32_t>(d.r.x * 31 + d.r.y));
        // A box given across (u, toward the front) and along (w) the piece's facing, from its centre.
        auto local = [&](float u0, float w0, float z0, float u1, float w1, float z1, uint32_t rgb, Mat mat) {
            switch (d.facing & 3) {
                case 0: m.box(cx + w0, cy - u1, z0, cx + w1, cy - u0, z1, rgb, mat); break;   // front is -y
                case 1: m.box(cx + u0, cy + w0, z0, cx + u1, cy + w1, z1, rgb, mat); break;   // front is +x
                case 2: m.box(cx - w1, cy + u0, z0, cx - w0, cy + u1, z1, rgb, mat); break;   // front is +y
                default: m.box(cx - u1, cy - w1, z0, cx - u0, cy - w0, z1, rgb, mat); break;  // front is -x
            }
        };
        const float half = std::min(x1 - x0, y1 - y0) * 0.5f;
        switch (d.kind) {
            case DecorKind::Chair: {
                // An office chair: five-arm base on a post, a padded seat and a back on the side away from the desk.
                const uint32_t pad = (hb & 1) ? 0x2c3442 : 0x3a3a3e;
                local(-half * 0.8f, -1.2f, 1, half * 0.8f, 1.2f, 2.5f, 0x26272a, kPlastic);
                local(-1.2f, -half * 0.8f, 1, 1.2f, half * 0.8f, 2.5f, 0x26272a, kPlastic);
                local(-1.2f, -1.2f, 2.5f, 1.2f, 1.2f, 22, 0x4a4c50, kPlastic);
                local(-half * 0.85f, -half * 0.85f, 22, half * 0.75f, half * 0.85f, 26, pad, kFabric);
                local(-half * 0.95f, -half * 0.75f, 26, -half * 0.7f, half * 0.75f, 52, pad, kFabric);
                break;
            }
            case DecorKind::Bin:
                // A wire-grey bin with a darker rim. (The scanned can is ~2,800 triangles: too many for a room prop.)
                m.cylinder(cx, cy, 0, 20, half * 0.8f, 10, (hb & 8) ? 0x6c7074 : 0x2e3034, kPlastic);
                m.cylinder(cx, cy, 20, 22, half * 0.88f, 10, 0x4a4c50, kPlastic);
                break;
            case DecorKind::Plant: {
                // Tapered pot with rim and soil; alternating ribbed potted cactus and crossed-card leafy plant.
                const uint32_t pot = (hb & 2) ? 0xb06a44 : 0xd8d4cc;
                m.frustum(cx, cy, 0, 14.5f, half * 0.64f, half * 0.80f, 12, pot, kPlastic);
                m.frustum(cx, cy, 14.0f, 16.5f, half * 0.83f, half * 0.84f, 12, pot, kPlastic);
                m.cylinder(cx, cy, 14.5f, 15.8f, half * 0.74f, 12, 0x4a3a2a, kGravel);
                if (hb & 1) {
                    ribbedCactus(m, cx, cy, 15.5f, std::max(2.6f, half * 0.28f), 34.0f, hb);
                } else {
                    const float p0[3] = {cx, cy, 15.0f};
                    for (int s = 0; s < 3; ++s) {
                        const float ang = s * 2.0944f + (hb & 7) * 0.2f;
                        const float px = cx + std::cos(ang) * half * 0.28f;
                        const float py = cy + std::sin(ang) * half * 0.28f;
                        const float pz = 28.0f + (s & 1) * 9.0f;
                        const float p1[3] = {px, py, pz};
                        m.limb(p0, p1, 1.0f, 0.55f, 4, 0x625344, kBark);
                        const float sz = std::max(7.0f, half * 0.75f);
                        for (int c = 0; c < 2; ++c) {
                            const float ya = ang + c * 1.5708f;
                            const float cc[3] = {px, py, pz + sz * 0.35f};
                            const float u[3] = {std::cos(ya) * sz, std::sin(ya) * sz, 0};
                            const float v[3] = {-std::sin(ya) * 0.3f * sz, std::cos(ya) * 0.3f * sz, sz * 0.92f};
                            m.card(cc, u, v, (c & 1) ? 0x4b7438 : 0x3b632f);
                        }
                    }
                }
                break;
            }
            case DecorKind::Printer:
                // A copier on its cabinet: a box, the paper tray at the front and a dark lid.
                local(-half + 2, -half + 2, 0, half - 2, half - 2, 30, 0x9a9c98, kPlastic);
                local(-half + 1, -half + 1, 30, half - 1, half - 1, 42, 0xd6d4cc, kPlastic);
                local(half - 1, -half * 0.6f, 32, half + 4, half * 0.6f, 34, 0xf0eee6, kPlastic);   // tray
                local(-half + 1, -half + 1, 42, half - 3, half - 1, 44, 0x3a3c40, kPlastic);       // lid
                break;
            case DecorKind::Whiteboard: {
                // On the wall: a white face in an aluminium frame, a pen ledge under it, a few lines of marker.
                const float len = std::max(x1 - x0, y1 - y0) * 0.5f;
                local(-1.5f, -len, 68, 1.5f, len, 122, 0xb8bcc0, kPlastic);
                local(1.5f, -len + 2, 70, 2.2f, len - 2, 120, 0xf2f2ee, kPlastic);
                local(1.5f, -len + 4, 66, 5, len - 4, 68, 0xb8bcc0, kPlastic);
                for (int l = 0; l < 3; l++) {
                    const float lz = 110 - l * 9, ll = len * (0.4f + 0.15f * ((hb >> (l * 2)) & 3));
                    local(2.2f, -len + 10, lz, 2.4f, -len + 10 + ll, lz + 1.2f, (l == 1) ? 0x2a4ab0 : 0x30302e,
                          kPlastic);
                }
                break;
            }
            case DecorKind::Clock:
                local(-1.5f, -9, 108, 1.5f, 9, 126, 0x2a2b2e, kPlastic);
                local(1.5f, -8, 109, 2.2f, 8, 125, 0xf4f2ea, kPlastic);
                local(2.2f, -0.5f, 117, 2.5f, 0.5f, 123, 0x1a1a1a, kPlastic);   // hands
                local(2.2f, -0.5f, 116.5f, 2.5f, 5, 117.5f, 0x1a1a1a, kPlastic);
                break;
        }
    }
}

// The exposed roof of each warehouse hall (#192): steel trusses (a top and a bottom chord with posts between) across
// the short span, purlins along the long one just under the sheeting, and skylight strips between every other pair
// of trusses that glow with the daylight (dark at night).
void Game::appendWarehouseRoofs(w3d::MeshData& m) const {
    using namespace w3d;
    if (levelKind != 0) {
        return;   // halls are single-storey ground buildings
    }
    constexpr uint32_t steel = 0x6c7078, purlin = 0x5e6268;
    const float day = envLook.lampsOn ? 0.0f : static_cast<float>(std::min(1.0, envLook.ambient));
    for (const Zone& zn : zones) {
        if (zn.type != ZoneType::Warehouse) {
            continue;
        }
        const IRect& h = zn.r;
        const roof::Layout L = roof::layout(h);
        const float sx0 = static_cast<float>(L.alongX ? h.y : h.x), sx1 = static_cast<float>(L.alongX ? h.y + h.height : h.x + h.width);
        // A box from a..b along the long axis and c..d across it.
        auto bar = [&](float a, float b, float c, float d, float z0, float z1, uint32_t rgb, Mat mat, float glow = 0) {
            if (L.alongX) {
                m.box(a, c, z0, b, d, z1, rgb, mat, glow);
            } else {
                m.box(c, a, z0, d, b, z1, rgb, mat, glow);
            }
        };
        const float top = kH - 1, bottom = kH - roof::kTrussDepth;
        for (int t : L.trusses) {
            const float a = t - roof::kTrussWidth / 2.0f, b = t + roof::kTrussWidth / 2.0f;
            bar(a, b, sx0, sx1, top - 4, top, steel, kPlastic);         // top chord
            bar(a, b, sx0, sx1, bottom, bottom + 4, steel, kPlastic);   // bottom chord
            for (float c = sx0 + 60; c < sx1 - 30; c += 90) {           // posts between them
                bar(a + 2, b - 2, c, c + 3, bottom + 4, top - 4, steel, kPlastic);
            }
        }
        const float p0 = static_cast<float>(L.alongX ? h.x : h.y), p1 = static_cast<float>(L.alongX ? h.x + h.width : h.y + h.height);
        for (int p : L.purlins) {
            bar(p0, p1, p - roof::kPurlinWidth / 2.0f, p + roof::kPurlinWidth / 2.0f, top - 9, top - 4, purlin, kPlastic);
        }
        for (const roof::Span& s : L.skylights) {
            bar(static_cast<float>(s.a0), static_cast<float>(s.a1), sx0 + 20, sx1 - 20, kH - 0.6f, kH - 0.2f,
                day > 0 ? 0xdfe6ea : 0x2a2e34, kGlass, 0.55f * day);
        }
    }
}

void Game::buildWorldMesh(w3d::MeshData& m, int hiddenUpper) const {
    m.clear();
    std::vector<IRect> floorHoles, ceilHoles;
    for (const Stair& st : stairs) {
        (st.up ? ceilHoles : floorHoles).push_back(st.rect);
    }
    appendWorldSurfaces(m, floorHoles, ceilHoles);
    for (size_t i = 0; i < walls.size(); ++i) {
        appendWorldWall(m, i, hiddenUpper);
    }
    appendWorldOpenings(m, hiddenUpper);
    appendDecor(m);
    appendCeilingLights(m, ceilHoles);
    appendWarehouseRoofs(m);
    appendAdjacentFloors(m);
}

// The doors of a floor (leaves and handles), at height dz: the floor you are on draws its own every frame (they
// move), an upper floor seen from the street carries its doors in its cached mesh (refreshUpperMeshes).
void worldsprites::doors(w3d::MeshData& m, const std::vector<Door>& ds, float dz) {
    for (const Door& d : ds) {
        if (d.broken) {
            continue;
        }
        const IRect r = d.rect();
        // Inset across the thickness: an open leaf slides into the wall and must not share its faces.
        const bool thinX = r.width < r.height;
        const float inset = d.sealed ? 0.75f : std::min(3.0f, 0.25f * std::min(r.width, r.height));
        const float x0 = static_cast<float>(r.x) + (thinX ? inset : 0), y0 = static_cast<float>(r.y) + (thinX ? 0 : inset);
        const float x1 = static_cast<float>(r.x + r.width) - (thinX ? inset : 0), y1 = static_cast<float>(r.y + r.height) - (thinX ? 0 : inset);
        if (d.sealed) {
            m.box(x0, y0, dz, x1, y1, dz + kDoorH, 0xa02a22, w3d::kDiamond);
        } else {
            const uint32_t leaf = d.locked ? 0x7a4a2a : 0x96643a;
            m.box(x0, y0, dz, x1, y1, dz + kDoorH, leaf, w3d::kPlanks);
            const bool alongX = r.width >= r.height;
            // Two raised panels on both faces (one box through the leaf, standing 0.6 proud of each face).
            {
                const float A0 = alongX ? x0 : y0, A1 = alongX ? x1 : y1, c0 = alongX ? y0 : x0, c1 = alongX ? y1 : x1;
                const float in = std::min(9.0f, (A1 - A0) * 0.18f);
                for (const auto& [z0, z1] : {std::pair{dz + 9, dz + kDoorH * 0.46f}, std::pair{dz + kDoorH * 0.54f, dz + kDoorH - 9}}) {
                    if (alongX) {
                        m.box(A0 + in, c0 - 0.6f, z0, A1 - in, c1 + 0.6f, z1, shade32(leaf, 0.86f), w3d::kPlanks);
                    } else {
                        m.box(c0 - 0.6f, A0 + in, z0, c1 + 0.6f, A1 - in, z1, shade32(leaf, 0.86f), w3d::kPlanks);
                    }
                }
            }
            if (d.barricaded) {
                // Three boards nailed across, standing proud of both faces.
                for (const float f : {0.22f, 0.5f, 0.76f}) {
                    const float bz = dz + kDoorH * f;
                    if (alongX) {
                        m.box(x0 - 2, y0 - 3, bz - 5, x1 + 2, y1 + 3, bz + 5, 0xb8925f, w3d::kPlanks);
                    } else {
                        m.box(x0 - 3, y0 - 2, bz - 5, x1 + 3, y1 + 2, bz + 5, 0xb8925f, w3d::kPlanks);
                    }
                }
            }
            // Mount hardware on each face independently so there is daylight behind the lever.
            const float start = alongX ? x0 : y0, end = alongX ? x1 : y1;
            for (float side : {-1.0f, 1.0f}) {
                const float face = alongX ? (side < 0 ? y0 : y1) : (side < 0 ? x0 : x1);
                auto fitting = [&](float a, float b, float depth, float proud, float z, float h, uint32_t rgb) {
                    const float lo = face + side * (side < 0 ? proud : depth);
                    const float hi = face + side * (side < 0 ? depth : proud);
                    if (alongX) m.box(a, lo, z, b, hi, z + h, rgb, w3d::kPlastic, 0, false);
                    else m.box(lo, a, z, hi, b, z + h, rgb, w3d::kPlastic, 0, false);
                };
                for (float f : {0.14f, 0.5f, 0.86f}) {
                    const float z = dz + kDoorH * f;
                    fitting(start + 1.5f, start + 5, 0, 0.5f, z - 3, 6, 0x797975);
                    fitting(start + 1.5f, start + 2.7f, 0.5f, 1.7f, z - 3.5f, 7, 0xbab9ae);
                }
                if (d.barricaded) continue;
                const float hz = dz + kDoorH * 0.5f;
                fitting(end - 9, end - 5, 0, 0.9f, hz - 5, 8, 0x696b69);
                fitting(end - 8, end - 6, 0.9f, 4.5f, hz - 1, 2, 0xaaa9a2);
                fitting(end - 17, end - 6, 4.5f, 5.8f, hz - 0.8f, 1.6f, 0xd0d0c8);
            }
        }
    }
}

uint64_t Game::levelLookSignature(size_t li) const {
    const LevelData& l = levels[li];
    uint64_t h = 1469598103934665603ull;
    auto add = [&](uint64_t v) { h = (h ^ v) * 1099511628211ull; };
    add(l.walls.size());
    for (size_t i = 0; i < l.wallHeight.size(); i++) {
        add(static_cast<uint64_t>(l.wallHeight[i] * 1000));
        if (i < l.wallMat.size() && l.wallMat[i] == WallMat::Car && i < l.wallHp.size() && l.wallHp[i] < 0) {
            add(9);   // a burnt-out parked car draws dark
        }
    }
    add(l.brokenPanes.size());
    uint64_t panes = 0;
    for (int k : l.brokenPanes) {
        panes += mix32(static_cast<uint32_t>(k));
    }
    add(panes);
    for (const LightFixture& f : l.lights) {
        add(f.broken ? 1 : 2);
    }
    for (const Door& d : l.doors) {
        add(d.sealed ? 5 : d.barricaded ? 8 : 6);
    }
    add(envLook.lampsOn ? 3 : 4);
    return h;
}

bool Game::upperDrawnOver(double x, double y) const {
    if (curLevel != 0) {
        return false;
    }
    for (const UpperMesh& u : uppers_) {
        if (u.footprint.contains(static_cast<int>(x), static_cast<int>(y))) {
            return true;
        }
    }
    return false;
}

bool Game::refreshUpperMeshes() {
    std::vector<int> want;
    if (curLevel == 0 && levelKind == 0) {
        for (size_t li = 1; li < levels.size(); li++) {
            // (the floor up the stairwell beside you is drawn already, as belowMesh)
            if (levels[li].kind == 1 && levelLive(li) && !(otherDz > 0 && otherLevel == static_cast<int>(li))) {
                want.push_back(static_cast<int>(li));
            }
        }
    }
    bool changed = false;
    // Drop the ones no longer wanted.
    for (size_t k = 0; k < uppers_.size();) {
        if (std::find(want.begin(), want.end(), uppers_[k].level) == want.end()) {
            uppers_.erase(uppers_.begin() + static_cast<std::ptrdiff_t>(k));
            changed = true;
        } else {
            k++;
        }
    }
    for (int li : want) {
        const uint64_t sig = levelLookSignature(static_cast<size_t>(li));
        UpperMesh* u = nullptr;
        for (UpperMesh& c : uppers_) {
            if (c.level == li) {
                u = &c;
            }
        }
        if (u != nullptr && u->sig == sig) {
            continue;
        }
        if (u == nullptr) {
            uppers_.push_back({});
            u = &uppers_.back();
        }
        u->level = li;
        u->sig = sig;
        u->footprint = levels[static_cast<size_t>(li)].footprint;
        u->mesh.clear();
        // That floor's own mesh, built with its data swapped in (as buildBelowMesh does), then a storey up.
        const int here = curLevel;
        const int keepOther = otherLevel, keepDz = otherDz, keepBelow = belowLevel;
        std::vector<UpperMesh> keepUppers = std::move(uppers_);
        uppers_.clear();
        stashInto(levels[static_cast<size_t>(here)]);
        restoreFrom(levels[static_cast<size_t>(li)]);
        curLevel = li;
        otherLevel = -1;
        otherDz = 0;
        w3d::MeshData other;
        buildWorldMesh(other);
        curLevel = here;
        stashInto(levels[static_cast<size_t>(li)]);
        restoreFrom(levels[static_cast<size_t>(here)]);
        refreshWindowRows();
        otherLevel = keepOther;
        otherDz = keepDz;
        belowLevel = keepBelow;
        uppers_ = std::move(keepUppers);
        for (UpperMesh& c : uppers_) {
            if (c.level == li) {
                u = &c;
            }
        }
        // Only the building itself (the floor's map-wide extras, if any, stay on the ground's mesh).
        const IRect f = u->footprint;
        const float fx0 = static_cast<float>(f.x) - 40, fy0 = static_cast<float>(f.y) - 40;
        const float fx1 = static_cast<float>(f.x + f.width) + 40, fy1 = static_cast<float>(f.y + f.height) + 40;
        auto inside = [&](const w3d::Vert& v) { return v.x >= fx0 && v.x <= fx1 && v.y >= fy0 && v.y <= fy1; };
        std::vector<uint32_t> remap(other.v.size(), UINT32_MAX);
        for (size_t t = 0; t + 2 < other.idx.size(); t += 3) {
            const uint32_t a = other.idx[t], b = other.idx[t + 1], c = other.idx[t + 2];
            if (!inside(other.v[a]) || !inside(other.v[b]) || !inside(other.v[c])) {
                continue;
            }
            for (uint32_t k : {a, b, c}) {
                if (remap[k] == UINT32_MAX) {
                    remap[k] = static_cast<uint32_t>(u->mesh.v.size());
                    w3d::Vert v = other.v[k];
                    v.z += kH + 0.5f;   // (half a unit over the storey line, as belowMesh)
                    if (v.paintSurface == w3d::PaintSurface::Floor) v.paintSurface = w3d::PaintSurface::UpperBuilding;
                    u->mesh.v.push_back(v);
                }
                u->mesh.idx.push_back(remap[k]);
            }
        }
        changed = true;
    }
    return changed;
}

std::pair<int, int> Game::wantedOtherFloor() const {
    if (levels.empty()) {
        return {-1, 0};
    }
    if (levelKind == 1 && curLevel > 0) {
        return {0, -1};   // an upper floor: the ground, out of the windows and down the stairwell
    }
    int best = -1;
    double bestD = 900;
    // Keep the floor already drawn while its stair is still fairly near (no rebuilding back and forth at the edge).
    for (size_t i = 0; i < stairs.size(); i++) {
        const Vec2 c = stairCentre(stairs[i]);
        if (stairs[i].toLevel == otherLevel && belowLevel == curLevel && std::hypot(c.x - player.x, c.y - player.y) < 1150) {
            return {otherLevel, stairs[i].up ? 1 : -1};
        }
    }
    for (size_t i = 0; i < stairs.size(); i++) {
        const Vec2 c = stairCentre(stairs[i]);
        const double d = std::hypot(c.x - player.x, c.y - player.y);
        if (d < bestD && stairs[i].toLevel >= 0 && stairs[i].toLevel < static_cast<int>(levels.size())) {
            best = static_cast<int>(i);
            bestD = d;
        }
    }
    if (best < 0) {
        return {-1, 0};
    }
    const Stair& s = stairs[static_cast<size_t>(best)];
    return {s.toLevel, s.up ? 1 : -1};
}

// The other floor as it looks from this one, built from that floor's own data (swapped in for the moment) and moved a
// storey up or down. What would sit on top of this floor's own floor or ceiling is left out:
// - the ground below an upper floor: this building's ceilings below (the floor you stand on covers the rest; the
//   floor below shows through the stairwell). Its facade below is one storey tall: the storey above is this floor.
// - a basement below the ground: everything at its ceiling (the solid ground round it, its ceilings).
// - a floor above: its floors (this floor's ceiling is there; you look up at it through the stairwell).
void Game::buildBelowMesh() {
    belowMesh.clear();
    belowLevel = curLevel;
    const std::pair<int, int> want = wantedOtherFloor();
    otherLevel = want.first;
    otherDz = want.second;
    if (otherLevel < 0 || otherLevel == curLevel || otherLevel >= static_cast<int>(levels.size())) {
        otherLevel = -1;
        otherDz = 0;
        return;
    }
    // Built before for this pair, and that floor still looks the same: take it from the cache.
    const std::pair<int, int> cacheKey{curLevel, otherLevel};
    const uint64_t otherSig = levelLookSignature(static_cast<size_t>(otherLevel)) ^ (static_cast<uint64_t>(otherDz + 2) << 60);
    {
        auto it = belowCache_.find(cacheKey);
        if (it != belowCache_.end() && it->second.first == otherSig) {
            belowMesh = it->second.second;
            return;
        }
    }
    struct StoreBelow {   // (whichever way it returns from here, what was built goes into the cache)
        Game& g;
        std::pair<int, int> key;
        uint64_t sig;
        ~StoreBelow() { g.belowCache_[key] = {sig, g.belowMesh}; }
    } storeBelow{*this, cacheKey, otherSig};
    const IRect f = levelFootprint;
    const int here = curLevel;
    const int there = otherLevel;
    const bool upperHere = levelKind == 1;
    stashInto(levels[static_cast<size_t>(here)]);
    restoreFrom(levels[static_cast<size_t>(there)]);
    const int otherKind = levelKind;
    const int keepOther = otherLevel, keepDz = otherDz;
    otherLevel = -1;   // while building that floor, it has no other floor of its own
    otherDz = 0;
    // ...nor the upper floors drawn from the street (they belong to the ground's mesh, not to a floor seen up a
    // stairwell): that floor is the one being built.
    std::vector<UpperMesh> keepUppers = std::move(uppers_);
    uppers_.clear();
    curLevel = there;
    w3d::MeshData other;
    buildWorldMesh(other, upperHere ? here : -1);
    curLevel = here;
    uppers_ = std::move(keepUppers);
    otherLevel = keepOther;
    otherDz = keepDz;
    stashInto(levels[static_cast<size_t>(there)]);
    restoreFrom(levels[static_cast<size_t>(here)]);
    refreshWindowRows();   // main thread, before any render threads read the rows

    // Half a unit more than a storey, so the other floor's floor or ceiling never fights this one's.
    const float shift = otherDz > 0 ? kH + 0.5f : -(kH + 0.5f);
    auto onFlight = [&](const w3d::Vert& v) {
        for (const Stair& st : stairs) {
            if (v.x >= st.rect.x - 0.5f && v.x <= st.rect.x + st.rect.width + 0.5f && v.y >= st.rect.y - 0.5f
                && v.y <= st.rect.y + st.rect.height + 0.5f) {
                return true;
            }
        }
        return false;
    };
    const float fx0 = static_cast<float>(f.x) - 0.5f, fy0 = static_cast<float>(f.y) - 0.5f;
    const float fx1 = static_cast<float>(f.x + f.width) + 0.5f, fy1 = static_cast<float>(f.y + f.height) + 0.5f;
    auto dropped = [&](const w3d::Vert& v) {
        if (otherDz > 0) {
            return false;   // all of it: from the top of a flight you see over its floor (this ceiling hides it below)
        }
        if (otherKind == -1) {
            return v.z > kH - 1.0f && !onFlight(v);              // a basement's ceiling and the earth round it
        }
        return v.nz < -0.5f && v.x >= fx0 && v.x <= fx1 && v.y >= fy0 && v.y <= fy1;   // ceilings under this building
    };
    std::vector<uint32_t> remap(other.v.size(), UINT32_MAX);
    for (size_t t = 0; t + 2 < other.idx.size(); t += 3) {
        const uint32_t a = other.idx[t], b = other.idx[t + 1], c = other.idx[t + 2];
        if (dropped(other.v[a]) && dropped(other.v[b]) && dropped(other.v[c])) {
            continue;
        }
        for (uint32_t k : {a, b, c}) {
            if (remap[k] == UINT32_MAX) {
                remap[k] = static_cast<uint32_t>(belowMesh.v.size());
                w3d::Vert v = other.v[k];
                v.z += shift;
                v.mat += 64.0f;   // marks the other floor: it reads its own paint and zone rows (World3D)
                belowMesh.v.push_back(v);
            }
            belowMesh.idx.push_back(remap[k]);
        }
    }
}

// Mist banks and dust in the lamplight: see-through veils (vertex alpha is the cover) the renderer blends in.
void Game::addAtmosphere(w3d::MeshData& m) const {
    const Vec2 e = eye();
    const float t = static_cast<float>(timeNow);
    if (mistShows()) {
        // Lit like the haze round it: the fog colour, a little paler, dimmer at night.
        const double amb = std::clamp(envLook.ambient, 0.25, 1.0);
        const auto ch = [&](uint8_t fog) {
            return static_cast<uint32_t>(std::clamp(fog * 0.55 + 190 * amb * 0.45, 0.0, 255.0));
        };
        const uint32_t rgb = (ch(envLook.fog.r) << 16) | (ch(envLook.fog.g) << 8) | ch(envLook.fog.b);
        for (size_t i = 0; i < mist.size(); i++) {
            const MistBank& b = mist[i];
            if (std::hypot(b.x - e.x, b.y - e.y) > 4200 + b.r) {
                continue;
            }
            // Slice along view depth instead of stacking horizontal planes.
            // Each slice fades continuously up the silhouette and at both
            // sides. Depth testing still keeps mist behind solid objects.
            const float phase = t * .07f + static_cast<float>(i) * 1.7f;
            const float drift = std::sin(phase) * 18.f;
            const float cx = static_cast<float>(b.x) + drift, cy = static_cast<float>(b.y) - drift * .6f;
            const float r = static_cast<float>(b.r);
            const float dx = std::cos(player.angle), dy = std::sin(player.angle);
            constexpr int slices = 20, columns = 12, rows = 5;
            for (int k = 0; k < slices; ++k) {
                const float depth = 1.f - (2.f*k + 1.f) / slices;
                const float width = std::sqrt(1.f - depth*depth);
                const uint32_t base = static_cast<uint32_t>(m.v.size());
                for (int j = 0; j <= columns; ++j) {
                    const float side = width * (2.f*j / columns - 1.f);
                    const float x = cx + r*(depth*dx - side*dy);
                    const float y = cy + r*(depth*dy + side*dx);
                    const float edge = std::max(0.f, 1.f - depth*depth - side*side);
                    const float height = (55.f + 5.f*std::sin(.015f*x + phase)*std::cos(.017f*y)) * (.55f + .45f*edge);
                    for (int h = 0; h <= rows; ++h) {
                        const float u = float(h)/rows;
                        const float fade = 1.f - u*u*(3.f - 2.f*u);
                        const auto alpha = static_cast<uint8_t>(std::lround(24.f * edge * fade));
                        m.v.push_back({x, y, u*height, -dx, -dy, 0, uint8_t(rgb >> 16), uint8_t(rgb >> 8),
                                       uint8_t(rgb), alpha, float(w3d::kPlastic), 0});
                        if (j && h) {
                            const uint32_t d = base + j*(rows+1) + h, a = d - rows - 2;
                            m.idx.insert(m.idx.end(), {a, a+1, d, a, d, d-1});
                        }
                    }
                }
            }
        }
    }
    // Dust in the beams of the nearest working ceiling lamps (#187): soft dots hanging inside each lamp's cone, showing
    // only where the light catches them and a few metres from the eye, tinted and dimmed like the lamp's light.
    struct Lit {
        double d;
        const LightFixture* l;
    };
    std::vector<Lit> near;
    for (const LightFixture& l : lights) {
        const double d = std::hypot(l.x - e.x, l.y - e.y);
        if (!l.street && !l.broken && d < bal::DUST_FAR_FADE + 120 && los(l.x, l.y, e.x, e.y)) {
            near.push_back({d, &l});
        }
    }
    std::sort(near.begin(), near.end(), [](const Lit& a, const Lit& b) { return a.d < b.d; });
    // The room lamps' colour and strength (Game::fillView's room light), on warm dust.
    const double k = lightAt(ZoneType::Interior) * 0.6;
    const auto ch = [&](double lamp, double dustTint) {
        return static_cast<uint32_t>(std::clamp(255.0 * lamp * dustTint * k / 0.6 * 0.85, 0.0, 255.0));
    };
    const uint32_t rgb = (ch(0.95, 1.0) << 16) | (ch(0.97, 0.95) << 8) | ch(1.0, 0.86);
    const float lampZ = kH - 14;
    const float up[3] = {0, 0, 1};
    for (size_t li = 0; li < near.size() && li < 4; li++) {
        const LightFixture& l = *near[li].l;
        for (int m2 = 0; m2 < bal::DUST_MOTES_PER_LAMP; m2++) {
            const uint32_t h = hash2(static_cast<int>(l.x) * 31 + m2, static_cast<int>(l.y) * 17 + m2 * 7);
            const float ph = static_cast<float>(h & 1023) / 163.0f;
            const float z = kH * (0.25f + 0.6f * static_cast<float>((h >> 26) & 63) / 63.0f) + std::sin(t * 0.13f + ph * 2.1f) * 6.0f;
            // Somewhere across the beam at that height (uniform over the disc), drifting slowly.
            const float ang = static_cast<float>((h >> 10) & 255) / 255.0f * 6.2831853f + t * 0.05f;
            const float rad = static_cast<float>(dust::coneRadius(lampZ - z)) * 0.95f *
                              std::sqrt(static_cast<float>((h >> 18) & 255) / 255.0f);
            const float x = static_cast<float>(l.x) + std::cos(ang) * rad + std::sin(t * 0.21f + ph) * 3.0f;
            const float y = static_cast<float>(l.y) + std::sin(ang) * rad + std::cos(t * 0.17f + ph * 1.3f) * 3.0f;
            const double eyeDist = std::hypot(x - e.x, y - e.y, z - eyeFrac() * WALL_WORLD_HEIGHT);
            const double cover = dust::cover(lampZ - z, std::hypot(x - l.x, y - l.y), l.radius, eyeDist);
            // Flickers as it turns in the light.
            const double alpha = bal::DUST_ALPHA * cover * (0.6 + 0.4 * std::sin(t * 1.3f + ph * 4.0f));
            if (alpha < 3 || !los(l.x, l.y, x, y)) {
                continue;   // out of the light, or it would sit in the next room
            }
            // Faces the eye.
            const float a = std::atan2(y - static_cast<float>(e.y), x - static_cast<float>(e.x));
            const float right[3] = {-std::sin(a), std::cos(a), 0};
            const float c[3] = {x, y, z};
            m.veilSpeck(c, right, up, static_cast<float>(bal::DUST_SIZE), rgb, static_cast<uint8_t>(std::min(255.0, alpha)));
        }
    }
}

void Game::buildDynamicMesh(w3d::MeshData& m) const {
    m.clear();
    static const uint32_t kCarPaints[] = {0xc0262a, 0x2a56a8, 0xe8e8e4, 0x2c2e34, 0xd8b030};
    // A driving car's body depends only on its paint, its glass and whether it is burnt out: built once per look and
    // placed every frame (it used to be rebuilt for every car, every frame).
    static std::map<uint32_t, w3d::MeshData> bodies;
    for (const Car& c : cars) {
        const uint32_t rgb = c.wrecked ? 0x1c1b1au : kCarPaints[c.paint % 5];
        const int style = (c.paint % 5) % 3;
        const uint32_t key = (rgb << 3) | (static_cast<uint32_t>(style) << 1) | (c.glassOut ? 1u : 0u);
        auto it = bodies.find(key);
        if (it == bodies.end()) {
            w3d::MeshData car;
            carBody(car, static_cast<float>(bal::CAR_LEN), static_cast<float>(bal::CAR_WID), kH * 0.36f, rgb, c.glassOut, style,
                    c.wrecked);
            it = bodies.emplace(key, std::move(car)).first;
        }
        placeMesh(m, it->second, static_cast<float>(c.x), static_cast<float>(c.y), static_cast<float>(c.heading));
    }
    // Wrecks of destroyed props, flat on the floor (#170): broken planks, crushed boxes, a puddle and the toppled jug,
    // a flattened drum, bent steel sheets.
    for (const Wreck& w : wrecks) {
        const float x0 = static_cast<float>(w.r.x), y0 = static_cast<float>(w.r.y);
        const float wx = static_cast<float>(std::max(8, w.r.width)), wy = static_cast<float>(std::max(8, w.r.height));
        const float z = w.z + 0.3f;
        uint32_t s = w.seed;
        auto rnd = [&]() { s = s * 1664525u + 1013904223u; return static_cast<float>((s >> 8) & 0xffff) / 65535.0f; };
        switch (w.mat) {
            case WallMat::Crate:
            case WallMat::Desk:
                for (int k = 0; k < 6; ++k) {   // planks or sheets lying across each other
                    const float px = x0 + rnd() * wx * 0.8f, py = y0 + rnd() * wy * 0.8f;
                    const bool along = rnd() < 0.5f;
                    const float lx = along ? wx * (0.4f + 0.4f * rnd()) : 5.0f, ly = along ? 5.0f : wy * (0.4f + 0.4f * rnd());
                    const uint32_t rgb = w.steel ? 0x7c8088 : (k & 1 ? 0x8a6a44 : 0x9c7a50);
                    m.box(px, py, z + k * 0.6f, px + lx, py + ly, z + k * 0.6f + 1.5f, rgb, w.steel ? w3d::kPlastic : w3d::kPlanks);
                }
                break;
            case WallMat::Cardboard:
                for (int k = 0; k < 4; ++k) {   // flattened boxes
                    const float px = x0 + rnd() * wx * 0.5f, py = y0 + rnd() * wy * 0.5f;
                    m.box(px, py, z + k * 0.4f, px + wx * 0.5f, py + wy * 0.5f, z + k * 0.4f + 0.8f, 0xb08c5c, w3d::kFabric);
                }
                break;
            case WallMat::Cooler: {
                const float cx = x0 + wx / 2, cy = y0 + wy / 2;   // a puddle and the jug on its side
                m.box(cx - wx * 0.9f, cy - wy * 0.7f, z - 0.2f, cx + wx * 0.8f, cy + wy * 0.9f, z, 0x5a6a78, w3d::kWater);
                m.box(cx - 6, cy - 4, z, cx + 8, cy + 4, z + 7, 0x9cc8e6, w3d::kGlass);
                break;
            }
            case WallMat::Barrel:   // a burst, flattened drum
                m.box(x0, y0 + wy * 0.2f, z, x0 + wx, y0 + wy * 0.8f, z + 4, 0x3c4048, w3d::kPlastic);
                break;
            default:
                break;
        }
    }
    // Bullet holes: a dark pit in a ring of chipped surface, coloured by what was struck (#126), with a stable per-hit rotation.
    for (const BulletHole& h : bulletHoles) {
        if (h.wall < 0) {
            const float n[3] = {0, 0, 1};
            const float r = 2.8f;
            const float a[3] = {h.x-r, h.y, h.z}, b[3] = {h.x, h.y-r, h.z};
            const float c[3] = {h.x+r, h.y, h.z}, d[3] = {h.x, h.y+r, h.z};
            m.quad(a, b, c, d, n, 0x403a31, w3d::kConcrete);
            continue;
        }
        const float n[3] = {h.nx, h.ny, 0};
        const float tx = -h.ny, ty = h.nx;   // along the face
        const uint32_t hs = hash2(static_cast<int>(h.x * 7 + h.y * 11), static_cast<int>(h.z * 13));
        const float turn = static_cast<float>((hs & 255) / 255.0 * kPi / 2);
        auto square = [&](float r, float off, uint32_t rgb, float ang, w3d::Mat mat) {
            const float cx = h.x + h.nx * off, cy = h.y + h.ny * off;
            const float c = std::cos(ang), s = std::sin(ang);
            // u along the face turned by ang, v up turned by ang (both in the face's plane)
            const float ux = tx * c, uy = ty * c, uz = s, vx = -tx * s, vy = -ty * s, vz = c;
            const float p0[3] = {cx - (ux + vx) * r, cy - (uy + vy) * r, h.z - (uz + vz) * r};
            const float p1[3] = {cx + (ux - vx) * r, cy + (uy - vy) * r, h.z + (uz - vz) * r};
            const float p2[3] = {cx + (ux + vx) * r, cy + (uy + vy) * r, h.z + (uz + vz) * r};
            const float p3[3] = {cx - (ux - vx) * r, cy - (uy - vy) * r, h.z - (uz - vz) * r};
            m.quad(p0, p1, p2, p3, n, rgb, mat);
        };
        auto ring = [&](float r, float off, uint32_t rgb, w3d::Mat mat) {
            square(r, off, rgb, turn, mat);
            square(r * 0.92f, off + 0.02f, rgb, turn + static_cast<float>(kPi / 4), mat);
        };
        if (h.blood) {
            // #895: a splatter, not a flat red sticker. A dark blot with a wetter core, satellite drops flung round it
            // and a run or two down the wall; each its own shade of deep red, and the whole of it drying to a
            // brown-black over a minute and a half.
            const double age = std::max(0.0, timeNow - static_cast<double>(h.born));
            const float dry = static_cast<float>(std::min(1.0, age / 90.0));
            auto shade = [&](int wetR, int wetG, int wetB, uint32_t var) {
                const int v = static_cast<int>(var % 17) - 8;   // per-blob variation
                const float r = wetR + v + (46 - wetR) * dry * 0.75f, gg = wetG + v / 4 + (20 - wetG) * dry * 0.75f,
                            b = wetB + v / 4 + (16 - wetB) * dry * 0.75f;
                auto c8 = [](float x) { return static_cast<uint32_t>(std::clamp(static_cast<int>(x), 0, 255)); };
                return c8(r) << 16 | c8(gg) << 8 | c8(b);
            };
            auto blob = [&](float du, float dz, float r, float off, uint32_t rgb) {
                const float cx = h.x + tx * du + h.nx * off, cy = h.y + ty * du + h.ny * off, cz = h.z + dz;
                const float p0[3] = {cx - tx * r, cy - ty * r, cz - r}, p1[3] = {cx + tx * r, cy + ty * r, cz - r};
                const float p2[3] = {cx + tx * r, cy + ty * r, cz + r}, p3[3] = {cx - tx * r, cy - ty * r, cz + r};
                m.quad(p0, p1, p2, p3, n, rgb, w3d::kConcrete);
                const float d = r * 1.3f;   // the same blot at 45 degrees: round, not square
                const float q0[3] = {cx - tx * d, cy - ty * d, cz}, q1[3] = {cx, cy, cz - d};
                const float q2[3] = {cx + tx * d, cy + ty * d, cz}, q3[3] = {cx, cy, cz + d};
                m.quad(q0, q1, q2, q3, n, rgb, w3d::kConcrete);
            };
            ring(6.0f + (hs & 3) * 0.8f, 0.35f, shade(70, 10, 12, hs), w3d::kConcrete);
            ring(3.4f + ((hs >> 3) & 3) * 0.5f, 0.6f, shade(96, 12, 14, hs >> 5), w3d::kConcrete);
            const int drops = 4 + static_cast<int>((hs >> 9) & 3);
            for (int k = 0; k < drops; k++) {
                const uint32_t hk = hash2(static_cast<int>(hs & 0xffff), k * 31 + 7);
                const double a = (hk & 1023) / 1023.0 * kPi * 2;
                const float dist = 7.5f + ((hk >> 10) & 15) * 0.6f;
                const float r = 0.6f + ((hk >> 14) & 7) * 0.22f;
                blob(static_cast<float>(std::cos(a)) * dist, static_cast<float>(std::sin(a)) * dist, r, 0.45f + k * 0.01f,
                     shade(84, 11, 13, hk >> 17));
            }
            // A run or two down the wall (a narrow strip from the blot's lower edge).
            const int runs = 1 + static_cast<int>((hs >> 12) & 1);
            for (int k = 0; k < runs; k++) {
                const uint32_t hk = hash2(static_cast<int>(hs >> 4), k * 17 + 3);
                const float du = (static_cast<int>(hk & 15) - 7) * 0.6f, len = 6.0f + ((hk >> 4) & 15) * 0.9f;
                const float w = 0.45f + ((hk >> 8) & 3) * 0.15f, off = 0.5f;
                const float cx = h.x + tx * du + h.nx * off, cy = h.y + ty * du + h.ny * off, top = h.z - 3.0f;
                const float p0[3] = {cx - tx * w, cy - ty * w, top - len}, p1[3] = {cx + tx * w, cy + ty * w, top - len};
                const float p2[3] = {cx + tx * w, cy + ty * w, top}, p3[3] = {cx - tx * w, cy - ty * w, top};
                m.quad(p0, p1, p2, p3, n, shade(64, 9, 11, hk >> 12), w3d::kConcrete);
            }
            continue;
        }
        const HoleLook look = holeLook(h.mat);
        // Two irregular octagons. Thin bare-metal lips, elongated wood tears and broader masonry spall.
        auto crater = [&](float r, float off, uint32_t rgb, float roughness) {
            const float center[] = {h.x + h.nx * off, h.y + h.ny * off, h.z};
            float edge[8][3];
            for (int j = 0; j < 8; ++j) {
                const float angle = turn + j * float(kPi / 4);
                const float radius = r * (1 + roughness * (int((hs >> (j * 4)) & 15) - 7) / 8.0);
                const float along = radius * std::cos(angle);
                edge[j][0] = center[0] + tx * along;
                edge[j][1] = center[1] + ty * along;
                edge[j][2] = center[2] + radius * std::sin(angle) * (look.surface == w3d::kPlanks ? 1.45f : 1.f);
            }
            for (int j = 0; j < 8; j += 2)
                m.quad(center, edge[j], edge[j+1], edge[(j+2)%8], n, rgb, look.surface);
        };
        crater(look.surface == w3d::kPlastic ? 2.4f : 3.6f, 0.35f, look.rim, 0.32f);
        crater(1.65f, 0.6f, look.pit, 0.13f);
    }
    // Security cameras: a bracket on the wall, a body that pans, a dark lens and a red light that blinks (dead ones
    // droop, dark, with the lens toward the floor).
    if (!cams.empty()) {
        using namespace w3d;
        static const MeshData bodies[2] = {[] {
            MeshData b;
            b.box(-7, -5, -4, 10, 5, 4, 0x3a3e44, kPlastic);
            b.box(10, -3.5f, -2.8f, 13, 3.5f, 2.8f, 0x0a0b0d, kGlass);
            return b;
        }(), [] {
            MeshData b;
            b.box(-7, -5, -6, 8, 5, 2, 0x25272b, kPlastic);
            b.box(8, -3.5f, -8.5f, 11, 3.5f, -3, 0x0a0b0d, kGlass);
            return b;
        }()};
        for (const SecurityCam& c : cams) {
            const float z = static_cast<float>(bal::CAM_MOUNT_H) * kH;
            const float cx = static_cast<float>(c.x), cy = static_cast<float>(c.y);
            MeshData arm;
            arm.box(-17, -2.5f, z - 3, -5, 2.5f, z + 3, 0x55595f, kPlastic);
            placeMesh(m, arm, cx, cy, static_cast<float>(c.mount));
            MeshData body;
            for (Vert v : bodies[c.dead ? 1 : 0].v) {
                v.z += z;
                body.v.push_back(v);
            }
            body.idx = bodies[c.dead ? 1 : 0].idx;
            placeMesh(m, body, cx, cy, static_cast<float>(c.aim));
            if (!c.dead && std::fmod(timeNow, 1.2) < 0.6) {
                const float lx = cx + 4.0f * std::cos(static_cast<float>(c.aim)), ly = cy + 4.0f * std::sin(static_cast<float>(c.aim));
                m.box(lx - 1.2f, ly - 1.2f, z + 4, lx + 1.2f, ly + 1.2f, z + 6.4f, 0xff2a22, kPlastic, 1.0f);
            }
        }
    }
    worldsprites::doors(m, doors, 0);
    // The doors of the upper floors drawn from the street: moving things, so drawn here every frame (baked into
    // their cached meshes, a door opening would rebuild one, and a closing door stayed drawn open).
    if (curLevel == 0) {
        for (const UpperMesh& u : uppers_) {
            worldsprites::doors(m, levels[static_cast<size_t>(u.level)].doors, kH + 0.5f);
        }
    }
}

bool Game::syncStaticMesh(w3d::WorldMeshSink& sink) {
    const uint64_t sig = worldSignature(sink.wantsModelInstances());
    bool baseStale = false;
    if (belowLevel != curLevel || wantedOtherFloor().first != otherLevel) {
        buildBelowMesh();
        baseStale = true;
    }
    const bool uppersChanged = refreshUpperMeshes();
    if (!baseStale && !uppersChanged && sig == gpuSignature) {
        return false;
    }
    PERF_SCOPE("gpu static mesh rebuild");
    gpuSignature = sig;
    // #31: the map's own mesh (with the floor below) is kept apart from the upper floors seen from the street. An
    // upper floor coming within reach, or a pane breaking up there, only puts the upper floors on it again: it used
    // to rebuild the whole map's mesh, a hitch of about 430 ms on TOWN.
    if (baseStale || sig != gpuBaseSig_ || gpuBaseSig_ == 0) {
        std::vector<UpperMesh> keepUppers = std::move(uppers_);
        uppers_.clear();
        if (sink.wantsModelInstances()) {
            // W10: scanned models as placements for an instancing renderer, left out of the static mesh.
            gpuBasePlaced_.clear();
            worldmodel::Recorder record(&gpuBasePlaced_);
            buildWorldMesh(gpuStaticBase_);
        } else {
            buildWorldMesh(gpuStaticBase_);
        }
        uppers_ = std::move(keepUppers);
        gpuBaseSig_ = sig;
        gpuBaseBuilds_++;
    }
    gpuStatic = gpuStaticBase_;
    if (curLevel == 0) {
        for (const UpperMesh& u : uppers_) {
            const uint32_t base = static_cast<uint32_t>(gpuStatic.v.size());
            gpuStatic.v.insert(gpuStatic.v.end(), u.mesh.v.begin(), u.mesh.v.end());
            gpuStatic.idx.reserve(gpuStatic.idx.size() + u.mesh.idx.size());
            for (uint32_t k : u.mesh.idx) {
                gpuStatic.idx.push_back(base + k);
            }
        }
    }
    if (sink.wantsModelInstances()) {
        sink.setModels(gpuBasePlaced_);
    }
    sink.setStatic(gpuStatic);
    return true;
}

// F02c: legacy's falling rain and splash rings (drawWeather) as effect geometry. The OGRE depth hides them behind walls
// and cars, as legacy's depth readback does; widths are legacy's stroke widths (pixels) at the drop's depth.
void Game::appendRain(w3d::MeshData& mesh, const w3d::View& view) const {
    if (!envLook.rain || rainIndoor >= 0.5) return;
    worldeffects::Draw fx(mesh, view);
    const double box = 1100, windX = 0.12, fade = rainFade(), focal = std::max(1.0, view.focal);
    const double ca = std::cos(player.angle), sa = std::sin(player.angle);
    const m3::V3 right{-sa, ca, 0};
    const Vec2 e = eye();
    auto depth = [&](double x, double y) { return (x - e.x) * ca + (y - e.y) * sa; };
    std::vector<RainDrop>& drops = rainDropBuf_;
    rainDrops(drops);
    for (const RainDrop& d : drops) {
        const double dist = depth(d.x, d.y);
        if (dist < 30) continue;
        const double near = std::max(0.0, 1.0 - dist / (box * 0.55));
        const int a = static_cast<int>((30 + 110 * near) * fade * std::min(1.0, d.light));
        const RGBA c(std::min(255, static_cast<int>(185 * d.light)), std::min(255, static_cast<int>(196 * d.light)),
                     std::min(255, static_cast<int>(212 * d.light)), std::clamp(a, 0, 255));
        // The wind slants the streak: its top a little left on screen, its foot a little right (legacy: windX wall
        // heights across per wall height, half each way).
        const double slant = windX * d.len * 0.5 * kH;
        const m3::V3 top = m3::V3{d.x, d.y, (d.h + d.len) * kH} - right * slant;
        const m3::V3 foot = m3::V3{d.x, d.y, d.h * kH} + right * slant;
        fx.line(top, foot, 0.5 * (0.7 + 1.1 * near) * dist / focal, c, 1);
    }
    std::vector<RainRing>& rings = rainRingBuf_;
    rainRings(rings);
    constexpr double kGround = 0.3;   // just over the ground (effects test depth without writing it)
    for (const RainRing& r : rings) {
        const double dist = depth(r.x, r.y);
        if (dist < 1) continue;
        const int a = static_cast<int>(130 * (1 - r.phase) * (1 - r.phase) * fade);
        const RGBA c(205, 214, 226, std::clamp(a, 0, 255));
        const double width = 0.5 * std::max(0.6, 1.4 * (1 - dist / 600.0)) * dist / focal;
        constexpr int kSeg = 14;
        m3::V3 prev{r.x + r.radius, r.y, kGround};
        for (int i = 1; i <= kSeg; ++i) {
            const double t = cfg::kPi * 2 * i / kSeg;
            const m3::V3 next{r.x + std::cos(t) * r.radius, r.y + std::sin(t) * r.radius, kGround};
            fx.line(prev, next, width, c, 1);
            prev = next;
        }
        if (r.phase < 0.15) {
            // The instant it lands: a bright fleck of spray.
            const double fr = std::max(0.8, 2.4 * (1 - dist / 500.0)) * dist / focal;
            fx.puff({r.x, r.y, kGround + fr * 0.6}, fr, RGBA(225, 232, 240, std::clamp(static_cast<int>(160 * fade), 0, 255)), 1);
        }
    }
}

void Game::appendWorldEffects(w3d::MeshData& mesh) const {
    w3d::View view;
    fillWorldCamera(view);
    appendRain(mesh, view);   // F02c (outdoors only: never behind glass)
    worldeffects::Draw fx(mesh, view);
    // E06a: an effect whose point lies beyond an intact pane or car window (as seen from the eye) is drawn before the
    // glass. One point per effect: a tracer is judged by its head, a smoke cloud puff by puff.
    std::vector<int> glass;
    for (size_t i = 0; i < walls.size(); i++)
        if ((wallMat[i] == WallMat::Car && !(wallTint[i] & kTintCarGlassOut)) || isWindowWall(static_cast<int>(i)))
            glass.push_back(static_cast<int>(i));
    const Vec2 e = eye();
    const double eyeZ = eyeFrac() * kH;
    auto mark = [&](double x, double y, double z) {
        const double dx = x - e.x, dy = y - e.y, ground = std::hypot(dx, dy);
        fx.setBehindGlass(!glass.empty() && ground > 1 && glassOnRayFrom(e, eyeZ, dx, dy, z - eyeZ, ground - 1, &glass) != 0);
    };
    for (const SmokeCloud& cloud : smokes) {
        if (cloud.level != curLevel || cloud.done()) continue;
        cloud.forEachPuff([&](double x, double y, double h, double radius, double alpha, int shade) {
            const int grey = 150 + shade;
            mark(x, y, h * kH);
            fx.puff({x, y, h * kH}, radius, {grey, grey + 2, grey + 6}, alpha, 0.86, w3d::kParticle);
        });
    }
    for (const auto& f : fireballs) {
        mark(f.x, f.y, (0.22 + f.rise) * kH);
        fx.blast(f.x, f.y, f.t, f.size, f.seed, f.rise * cfg::WALL_WORLD_HEIGHT);
    }
    for (const auto& p : particles) {
        mark(p.x, p.y, p.height01 * kH);
        fx.particle(p);
    }
    for (const auto& hit : impacts) {
        const double f = std::clamp(1 - hit.age / 0.065, 0.0, 1.0);
        if (f <= 0) continue;
        const m3::V3 center{hit.x, hit.y, hit.height01 * kH};
        mark(center.x, center.y, center.z);
        fx.puff(center, 5 + 6 * f, pal::TracerGlow, 0.35 * f * f);
        fx.puff(center, 1 + 3 * f, pal::TracerCore, f);
    }
    for (const Bullet& b : bullets) {
        bool fromGun = false;
        const double len = streakLength(b, b.x, b.y, fromGun);
        const double tailH = fromGun ? b.oh : b.height01 - b.vVel * len / std::max(1.0, b.speed);
        mark(b.x, b.y, b.height01 * kH);
        fx.streak(b.x, b.y, b.height01, b.angle, len, tailH, b.trail);
    }
    for (const SpentStreak& s : spentStreaks) {
        mark(s.x, s.y, s.h * kH);
        fx.streak(s.x, s.y, s.h, s.angle, s.len, s.tailH, s.alpha * (1 - s.age / std::max(0.01, s.life)));
    }
    for (const Bullet& b : enemyBullets) {
        if (!b.tracer) continue;   // only tracers are seen in flight: thin, short, orange-red, no head ball (#167)
        const m3::V3 head{b.x, b.y, b.height01 * kH};
        const double flown = std::hypot(b.x - b.px, b.y - b.py);
        const double keep = flown > bal::TRACER_MAX_LEN ? bal::TRACER_MAX_LEN / flown : 1.0;
        const m3::V3 tail{b.x - (b.x - b.px) * keep, b.y - (b.y - b.py) * keep, head.z};
        mark(head.x, head.y, head.z);
        fx.line(tail, head, 1.6, {255, 96, 36}, 0.3);
        fx.line(tail, head, 0.6, {255, 178, 96}, 0.9);
    }

    for (const Enemy& e : enemies) {
        if (e.type != EnemyType::Sniper || e.dead || e.aimT <= bal::SNIPER_AIM_TIME * bal::SNIPER_GLINT_MIN) continue;
        const double k = std::min(1.0, e.aimT / bal::SNIPER_AIM_TIME);
        const double pulse = 0.75 + 0.25 * std::sin(timeNow * 18);
        const m3::V3 scope{e.x + 8 * std::cos(e.facing), e.y + 8 * std::sin(e.facing), (standZ(e) + 0.52 * 0.86) * kH};
        mark(scope.x, scope.y, scope.z);
        fx.line(scope, {player.x, player.y, (eyeFrac() - 0.1) * kH}, 0.45, {255, 40, 30}, 0.44 * k);
        fx.puff(scope, 6 * k * pulse, {255, 250, 225}, k * pulse);
    }
    if (traj.size() < 2) return;
    const RGBA col = player.utilSel == loadout::UTIL_FRAG    ? RGBA(255, 96, 70)
                     : player.utilSel == loadout::UTIL_FLASH ? RGBA(255, 236, 140)
                     : player.utilSel == loadout::UTIL_SMOKE ? RGBA(200, 204, 210)
                                                             : RGBA(120, 230, 140);
    auto point = [](const TrajPt& p) { return m3::V3{p.x, p.y, p.h * kH}; };
    for (size_t i = 1; i < traj.size(); ++i) {
        mark(traj[i].x, traj[i].y, traj[i].h * kH);
        fx.line(point(traj[i - 1]), point(traj[i]), 0.8, col, 0.8 - 0.35 * i / traj.size());
    }
    for (const auto& bounce : trajBounces) {
        mark(bounce.x, bounce.y, bounce.h * kH);
        fx.puff(point(bounce), 3.5, col, 1);
    }
    const m3::V3 landing{trajLanding.x, trajLanding.y, trajLandingH * kH + 0.8};
    mark(landing.x, landing.y, landing.z);
    fx.ring(landing, 26, col, 0.9, true);
    fx.puff(landing, 2.5, col, 1);
}

// The soldiers a GPU world draws (Game.h). Shared by the legacy GPU renderer and the OGRE sink (C03).
// reach: legacy's GPU frame stops at 850 and draws farther soldiers as CPU sprites; a sink with no sprites (OGRE)
// passes the view distance.
// A hit's jerk on a soldier still standing (#137): the upper body twists away from the shot and the knees give a
// little, springing back as Enemy::hitT runs out (a quick snap, then an ease back).
// A bullet hole's look in each material (#126): masonry chips paler round a dark pit, plaster shows the dark gap behind
// the board, wood splinters pale round a black hole, metal is a bright punched rim, cardboard and sandbags tear.
Game::HoleLook Game::holeLook(WallMat m) {
    switch (m) {
        case WallMat::Brick: return {0xb07a60, 0x2a1510, w3d::kBrick};
        case WallMat::Plaster: return {0xdcd8cc, 0x3a342c, w3d::kPlaster};
        case WallMat::Crate: case WallMat::Tree: return {0xd8b888, 0x1a120a, w3d::kPlanks};
        case WallMat::Container: case WallMat::Car: case WallMat::Barrel: case WallMat::Dumpster: case WallMat::Lamp:
        case WallMat::Cooler: case WallMat::Rack: case WallMat::Desk:
            return {0xc8ccd0, 0x101114, w3d::kPlastic};
        case WallMat::Cardboard: return {0xc2a070, 0x3a2c1c, w3d::kFabric};
        case WallMat::Sandbag: case WallMat::Hedge: return {0xa89a78, 0x40382a, w3d::kFabric};
        case WallMat::Rock: return {0x8a8070, 0x1c1a16, w3d::kConcrete};
        default: return {0x9a968c, 0x141210, w3d::kConcrete};
    }
}

void Game::applyHitFlinch(const Enemy& e, SoldierPose& pose) const {
    if (!e.dead) {
        pose.lean = e.coverLean;
        pose.crouch = std::max(pose.crouch, e.crouch);   // ducked behind low cover (#120)
    }
    if (e.hitT <= 0 || e.dead) {
        return;
    }
    const double k = e.hitT / bal::HIT_FLINCH_TIME;
    const double env = k * k * (3.0 - 2.0 * k);
    pose.lean = std::clamp(pose.lean + e.hitSide * bal::HIT_FLINCH_LEAN * env, -1.0, 1.0);
    pose.crouch = std::clamp(pose.crouch + e.hitDip * bal::HIT_FLINCH_DIP * env, 0.0, 1.0);
}

void flashSoldier(SoldierLook& look) {
    // Brighten the larger clothing regions so the impact reads even under a helmet.
    auto lift = [](RGBA c) { return RGBA(c.r + 75, c.g + 75, c.b + 75, c.a); };
    look.uniform = lift(look.uniform);
    look.vest = lift(look.vest);
    look.pants = lift(look.pants);
    look.skin = pal::White;
}

void Game::appendSoldiers(std::vector<w3d::SkinActor>& actors, w3d::MeshData& dynamic, bool skins, double reach,
                          bool bodies) const {
    // The bind mesh lives on the GPU. Only each soldier's small bone palette changes each frame.
    const double px = player.x, py = player.y;
    // One soldier, `drop` storeys below this floor (legacy drawEnemies' drop: + below, - above). own: one of this
    // floor's `enemies` (stands on its hills, listed in gpuSoldierActors); else from another floor or a stair flight.
    auto put = [&](const Enemy& enemy, double drop, bool own, int level = -1) {
        if (std::hypot(enemy.x - px, enemy.y - py) > (own ? reach : std::min(reach, kOtherFloorReach))) return;
        // On another floor he stands on that floor's own ground, a storey (half a unit over, as belowMesh) away;
        // this floor's hills (standZ) are not under him, that floor's are (#36; legacy: lift only when drop == 0).
        const float dz = static_cast<float>(-drop * (kH + 0.5));
        const float otherHill = !own && level >= 0 ? static_cast<float>(slopeHeightOn(level, enemy.x, enemy.y) * WALL_WORLD_HEIGHT) : 0.0f;
        SoldierLook look = lookForEnemy(enemy);
        // Dead soldiers stop ticking flash, so limit the effect by the age of the body.
        if (enemy.flash > 0 && (!enemy.dead || enemy.deathT < enemy.flash)) {
            flashSoldier(look);
        }
        if (enemy.dead) {
            // C04: the body lies where its physics skeleton lies, as the same skinned body he wore alive. #211: the
            // legacy GPU renderer too, for this floor's bodies, so a soldier no longer turns into the procedural
            // figure as he dies. The other floors' bodies are left to drawEnemies, with their live soldiers.
            if ((bodies || own) && skins && enemy.rag.active) {
                // C09b: it fades out over its last seconds (legacy pose.alpha); gone, it is not sent. Legacy has no
                // blended skinned pass: it keeps the body whole until it is cleared rather than swapping it for the
                // procedural figure to fade that (#541).
                float alpha = static_cast<float>(bal::bodyFade(enemy.deathT, enemy.bodyLife));
                if (alpha <= 0) return;
                if (!bodies) alpha = 1;
                const double tall = 0.52 * WALL_WORLD_HEIGHT;
                // The floor under him, so the body's bounds (bind space, from its feet) stay around it on a hill.
                const float floorZ = own ? static_cast<float>(standZ(enemy) * WALL_WORLD_HEIGHT) : otherHill;
                w3d::SkinActor body = soldiergpu::ragdoll(enemy.rag.p, look, static_cast<float>(enemy.x),
                                                          static_cast<float>(enemy.y), floorZ, static_cast<float>(tall));
                body.z += dz;   // the ragdoll's own points are on its floor
                body.alpha = alpha;
                actors.push_back(body);
                // His rifle where it fell (soldiergpu::append at facing 0 undoes ragdollToModel).
                m3::V3 joints[rag::POINT_COUNT];
                ragdollToModel(enemy.rag, enemy.x, enemy.y, tall, joints);
                soldiergpu::append(dynamic, buildRagdollRifle(joints, 1, enemyGunModel(enemy.type)),
                                   static_cast<float>(enemy.x), static_cast<float>(enemy.y), dz, 0, static_cast<float>(tall));
                if (own) gpuSoldierActors.push_back(&enemy);
            }
            return;
        }
        const double speed = std::hypot(enemy.vx, enemy.vy);
        SoldierPose pose;
        pose.walk = enemy.walk;
        pose.speed01 = motion::weight(speed);
        pose.strideDirection(enemy.vx, enemy.vy, enemy.facing);
        pose.run = runBlend(speed);
        pose.idle = timeNow + enemy.id * 7.31;
        pose.raise = std::max(enemy.raise, enemy.aw.state == AwareState::Combat ? 1.0 : 0.0);
        pose.muzzle = enemy.muzzleT > 0;
        pose.weapon = enemyGunModel(enemy.type);
        applyHitFlinch(enemy, pose);   // (a hit jerks him instead of flashing him white, #137)
        if (enemy.surrendered) {   // kneeling, hands up, no rifle
            pose.armed = false;
            pose.handsUp = true;
            pose.crouch = 0.75;
            pose.raise = 0;
            pose.speed01 = 0;
            pose.run = 0;
        }
        const float ex=static_cast<float>(enemy.x),ey=static_cast<float>(enemy.y);
        const float ez=own ? static_cast<float>(standZ(enemy) * WALL_WORLD_HEIGHT) : dz + otherHill, ef=static_cast<float>(enemy.facing);
        const float eh=static_cast<float>(0.52 * WALL_WORLD_HEIGHT);
        if (skins) {
            actors.push_back(soldiergpu::actor(pose,look,ex,ey,ez,ef,eh));
            // The rifle is a small dynamic attachment; the uniform and equipment use GPU skinning.
            soldiergpu::append(dynamic,buildSoldierWeapon(pose,1),ex,ey,ez,ef,eh);
        } else {   // fallback only: no skinned body loaded (body.mhsk missing or GPU skinning unavailable)
            soldiergpu::append(dynamic, buildSoldierModel(pose, look, 1),
                               ex,ey,ez,ef,eh);
        }
        if (own) gpuSoldierActors.push_back(&enemy);
    };
    for (const Enemy& enemy : enemies) put(enemy, 0, true);
    // C09d: the soldiers legacy drawEnemies adds on a GPU frame from other floors (bodies: OGRE only, which has no
    // drawEnemies; the legacy GPU renderer still draws these on the CPU). The scene depth hides them behind this
    // floor's walls, floor and ceiling, so no wall test.
    if (bodies) {
        // Up on an upper floor: the soldiers in the street outside, a storey below. (Legacy waits for a broken pane;
        // OGRE draws the glass, so they show through whole panes too.)
        if (groundBelow()) {
            for (const Enemy& enemy : levels[0].enemies)
                if (outsideBuilding(enemy.x, enemy.y)) put(enemy, 1.0, false, 0);
        }
        // The floor up or down the stairwell beside you, near the well.
        if (otherLevel >= 0 && otherLevel < static_cast<int>(levels.size()) && belowLevel == curLevel) {
            for (const Enemy& enemy : levels[static_cast<size_t>(otherLevel)].enemies) {
                const bool inThisBuilding = levelKind != 1 || levelFootprint.contains(enemy.x, enemy.y);
                bool nearWell = false;
                for (const Stair& st : stairs)
                    nearWell = nearWell || std::hypot(enemy.x - stairCentre(st).x, enemy.y - stairCentre(st).y) < 1100;
                if (inThisBuilding && nearWell) put(enemy, -static_cast<double>(otherDz), false, otherLevel);
            }
        }
        // In the street: the upper floors drawn for real (refreshUpperMeshes), a storey up.
        if (curLevel == 0) {
            for (const UpperMesh& u : uppers_) {
                if (u.level == otherLevel && otherDz > 0) continue;
                for (const Enemy& enemy : levels[static_cast<size_t>(u.level)].enemies) put(enemy, -1.0, false, u.level);
            }
        }
        // On their way to this floor: walking the flight at the height of the treads under them.
        for (const Transit& t : transits) {
            Enemy walker = t.enemy;
            double rise = 0;
            if (transitOnFlight(t, walker, rise)) put(walker, -rise, false);
        }
    }
    const Vec2 camEye = eye();
    if (thirdPerson && skins && std::hypot(player.x-camEye.x,player.y-camEye.y)>=30.0) {
        SoldierPose pose;
        pose.armed = !player.holstered;
        pose.walk = gait;
        pose.speed01 = motion::weight(std::hypot(velX,velY));
        pose.strideDirection(velX, velY, player.angle - orbitYaw);
        pose.run = player.sprinting ? std::clamp((std::hypot(velX,velY)/std::max(1.0,player.speed)-0.6)/0.5,0.0,1.0) : 0.0;
        pose.idle = timeNow;
        pose.raise = std::max(ads01,timeNow-firedT<0.6?1.0:0.35);
        pose.crouch = player.crouchAmount;
        pose.lean = player.lean;
        pose.aimPitch = player.pitch;
        const float px=static_cast<float>(player.x),py=static_cast<float>(player.y);
        const float pz=static_cast<float>(std::max(player.jumpH,supportAt(player.x,player.y,22))*WALL_WORLD_HEIGHT);
        const float pf=static_cast<float>(player.angle-orbitYaw);
        const float ph=static_cast<float>((0.52-0.2*player.crouchAmount)*WALL_WORLD_HEIGHT);
        SoldierLook look = lookFromProfile(profile_);
        look.nvgDown = nvgOn;
        actors.push_back(soldiergpu::actor(pose,look,px,py,pz,pf,ph));
        if (pose.armed) {
            soldiergpu::append(dynamic,buildSoldierWeapon(pose,1),px,py,pz,pf,ph);
        }
    }
}

// C08d: the soldiers sliding down the fast ropes (legacy drawRopes), for the OGRE sink only (the legacy renderers draw
// them in drawRopes). Skinned like every other soldier, both hands up on the rope (#211); the procedural figure is
// only the fallback when there is no skinned body.
void Game::appendRopers(std::vector<w3d::SkinActor>& actors, w3d::MeshData& dynamic, bool skins) const {
    if (curLevel == 0 && heli_.phase == Heli::Phase::Hover && !heli_.landed() && !heli_.friendly) {
        const SoldierLook look = roperLook();
        for (const Heli::Roper& r : heli_.ropers) {
            Vec2 at;
            double feetZ = 0;
            roperPlace(r, at, feetZ);
            SoldierPose pose;
            pose.height = 100;
            pose.handsUp = true;
            pose.armed = false;
            pose.idle = timeNow;
            const float x = static_cast<float>(at.x), y = static_cast<float>(at.y), z = static_cast<float>(feetZ);
            const float facing = static_cast<float>(heli_.heading + r.side * kPi / 2);
            const float height = static_cast<float>(0.52 * WALL_WORLD_HEIGHT);
            if (skins) {
                actors.push_back(soldiergpu::actor(pose, look, x, y, z, facing, height));
            } else {
                soldiergpu::append(dynamic, buildSoldierModel(pose, look, 1), x, y, z, facing, height);
            }
        }
    }
}

// C09a/C09e: the OGRE frame has no drawEnemies, so its HUD (drawHUD with the shared depth) puts each mark where the
// world camera shows the soldier. Legacy draws them after an occluded() test against the CPU depth; here the walls
// are asked instead (partlyVisible, the test drawEnemies starts with), so a soldier wholly behind a wall gets none.
void Game::worldActorMarks(const w3d::View& view, std::vector<WorldActorMark>& out) const {
    out.clear();
    const Vec2 e = eye();
    const double tall = 0.52 * WALL_WORLD_HEIGHT;
    const bool scoped = wdef().scoped && ads01 > 0.7;   // as drawHUD's scope readouts
    for (const Enemy& enemy : enemies) {
        if (enemy.dead || std::hypot(enemy.x - e.x, enemy.y - e.y) <= 5 || !partlyVisible(e, enemy.x, enemy.y)) continue;
        const double feet = standZ(enemy) * WALL_WORLD_HEIGHT;
        double fx, fy, hx, hy;
        if (!w3d::project(view, enemy.x, enemy.y, feet, fx, fy) || !w3d::project(view, enemy.x, enemy.y, feet + tall, hx, hy))
            continue;
        WorldActorMark m;
        m.enemy = &enemy;
        m.bodyH = std::hypot(fx - hx, fy - hy);
        m.x = hx;
        m.top = hy - 8;   // legacy: 8 px over the head
        if (m.x < -60 || m.x > WIDTH + 60 || m.top < -60 || m.top > HEIGHT + 60) continue;
        // Scoped, only what the ocular shows (legacy drew the marks before the scope covered them).
        if (scoped && std::hypot(m.x - WIDTH / 2.0, m.top - HEIGHT / 2.0) > kScopeOcularRadius) continue;
        if (enemy.type == EnemyType::Sniper && enemy.aimT > bal::SNIPER_AIM_TIME * bal::SNIPER_GLINT_MIN) {
            m.glint = w3d::project(view, enemy.x, enemy.y, feet + tall * 0.86, m.gx, m.gy);
            m.aim = std::min(1.0, enemy.aimT / bal::SNIPER_AIM_TIME);
        }
        out.push_back(m);
    }
}

// C10b: see Game.h. A look is the equipment and colours appendSoldiers sends (normal and impact flash).
std::vector<w3d::SkinAppearance> Game::soldierLooks() const {
    std::vector<w3d::SkinAppearance> out;
    auto add = [&out](const Enemy& enemy) {
        SoldierLook look = lookForEnemy(enemy);
        for (int flash = 0; flash < 2; ++flash) {
            if (flash) flashSoldier(look);
            const w3d::SkinAppearance c{soldiergpu::colors(look), soldiergpu::style(look)};
            if (std::find(out.begin(), out.end(), c) == out.end()) out.push_back(c);
        }
    };
    for (const Enemy& enemy : enemies) add(enemy);
    for (const LevelData& level : levels)
        for (const Enemy& enemy : level.enemies) add(enemy);
    if (options.reinforcements) {
        const SoldierLook roper = roperLook();   // the helicopter's soldiers on the ropes (appendRopers)
        out.push_back({soldiergpu::colors(roper), soldiergpu::style(roper)});
        Rng spare(1);
        Enemy probe(0, 0, spare);
        for (int type = 0; type <= static_cast<int>(EnemyType::Heavy); ++type)
            for (int variant = 0; variant < 3; ++variant) {
                probe.type = static_cast<EnemyType>(type);
                probe.variant = variant;
                add(probe);
            }
    }
    return out;
}

void Game::syncDynamicMesh(w3d::WorldMeshSink& sink) {
    buildDynamicMesh(gpuDynamic);
    if (sink.wantsGroundCover()) {
        std::vector<cover::Placement> placements;
        if (curLevel == 0 && !zoneGrid.empty()) {
            placements.reserve(600);
            const auto e = eye();
            auto terrain = [&](float x, float y) {
                for (const Stair& st : stairs)
                    if (st.rect.contains(x, y)) return w3d::kTiles;  // no ground across a stair opening
                const int gx = int(x) / GRID_CELL, gy = int(y) / GRID_CELL;
                return floorMat(zoneAt(x, y), (hash2(gx / 2, gy / 2) & 7) == 0);
            };
            cover::scatter(placements, e.x, e.y, timeNow, mapW, mapH, uint32_t(options.seed ^ (options.seed >> 32)),
                           terrain, [&](float x, float y) { return wallAt(x, y) >= 0; });
        }
        sink.setGroundCover(placements);
    }
    if (sink.wantsWorldSprites()) {
        appendWorldEffects(gpuDynamic);
        // F02f: mist banks and lamp dust, which legacy draws in its own veil pass, marked for the world piece's veil
        // shading (blended before the glass, lit colour, plain distance fog).
        const size_t veilFrom = gpuDynamic.v.size();
        addAtmosphere(gpuDynamic);
        for (size_t i = veilFrom; i < gpuDynamic.v.size(); ++i) gpuDynamic.v[i].mat = float(w3d::kVeil);
        worldsprites::append(gpuDynamic, itemDrops, grenades, 0, player.angle, timeNow);
        if (curLevel == 0) worldsprites::objectives(gpuDynamic, objectives_, timeNow);
        if (belowLevel == curLevel && otherLevel >= 0 && !belowMesh.v.empty()) {
            const auto& level = levels[static_cast<size_t>(otherLevel)];
            const float dz = otherDz * (kH + 0.5f);
            const size_t first = gpuDynamic.v.size();
            worldsprites::doors(gpuDynamic, level.doors, dz);
            worldsprites::append(gpuDynamic, level.itemDrops, level.grenades, dz, player.angle, timeNow);
            for (size_t i = first; i < gpuDynamic.v.size(); ++i) gpuDynamic.v[i].mat += 64;
        }
        // C08c: the helicopter and its fast ropes, in the scene's depth (no outdoor-only rule: the roof hides it).
        // C08e: in its own groups (setVehicles), so it does not stretch the bounds of the shared dynamic groups.
        const bool heliShown = heli_.flying() || heli_.phase == Heli::Phase::Falling || heli_.phase == Heli::Phase::Wreck;
        gpuVehicles_.clear();
        if (curLevel == 0 && heliShown) {
            const helimodel::HeliModel& hm = helimodel::get(assetsDir);
            const helimesh::State st = heliMeshState();
            helimesh::append(gpuVehicles_, hm, st, bal::HELI_SCALE);
            if (heli_.phase == Heli::Phase::Hover && !heli_.landed() && !heli_.friendly) helimesh::ropes(gpuVehicles_, hm, st, bal::HELI_SCALE, timeNow);
        }
        sink.setVehicles(gpuVehicles_);
        if (curLevel == 0)
            for (const UpperMesh& upper : uppers_) {
                const auto& level = levels[static_cast<size_t>(upper.level)];
                worldsprites::append(gpuDynamic, level.itemDrops, level.grenades, kH + 0.5f, player.angle, timeNow);
            }
    }
    if (sink.wantsSoldiers()) {
        if (soldierWarmLevel_ != curLevel || soldierWarmSink_ != &sink) {
            soldierWarmLevel_ = curLevel;
            soldierWarmSink_ = &sink;
            sink.prewarmAppearances(soldierLooks());
        }
        gpuSoldierActors.clear();
        skinScratch_.clear();
        appendSoldiers(skinScratch_, gpuDynamic, true, VIEW_DIST, true);   // no CPU sprites to fall back to
        appendRopers(skinScratch_, gpuDynamic);
        sink.setSoldiers(skinScratch_);
    }
    sink.setDynamic(gpuDynamic);
}

// Floor paint and zones, one texel per cell: this floor's grid, then (stacked below it) the grid of the other
// floor drawn with it (belowMesh), so that floor keeps its own carpets, tiles and lighting when seen from here.
// Both textures change only when the paint, the zones or the lamps do, so they are rebuilt and uploaded only then
// (the inputs they were built from are kept as a key and compared each frame).
void Game::syncFloorGrids(w3d::WorldMeshSink& sink) {
    PERF_SCOPE("gpu paint+zone textures");
    const bool haveOther = belowLevel == curLevel && otherLevel >= 0 && otherLevel < static_cast<int>(levels.size());
    const LevelData* oth = haveOther ? &levels[static_cast<size_t>(otherLevel)] : nullptr;
    auto makeKey = [this](std::initializer_list<const std::vector<uint8_t>*> parts, std::initializer_list<int> nums) {
        std::vector<uint8_t>& k = gpuKeyScratch;
        k.clear();
        auto putInt = [&k](int n) {
            const uint8_t* b = reinterpret_cast<const uint8_t*>(&n);
            k.insert(k.end(), b, b + sizeof n);
        };
        for (int n : nums) {
            putInt(n);
        }
        for (const std::vector<uint8_t>* v : parts) {
            putInt(v ? static_cast<int>(v->size()) : -1);
            if (v) {
                k.insert(k.end(), v->begin(), v->end());
            }
        }
    };

    const int pw = mapW / PAINT_CELL, ph = mapH / PAINT_CELL;
    const bool upperPaint = sink.wantsUpperPaint() && curLevel == 0 && !uppers_.empty();
    const int layers = upperPaint ? 3 : 2;
    // Visible upper buildings have disjoint footprints and share the third plane. Only copy their covered cells.
    auto upperRows = [&](auto row) {
        if (!upperPaint) return;
        for (const UpperMesh& upper : uppers_) {
            const auto& codes = levels[static_cast<size_t>(upper.level)].paint;
            if (codes.size() < size_t(pw) * ph) continue;
            const IRect& r = upper.footprint;
            const int left = std::clamp(r.x / PAINT_CELL, 0, pw);
            const int right = std::clamp((r.x + r.width + PAINT_CELL - 1) / PAINT_CELL, 0, pw);
            for (int y = std::max(0, r.y / PAINT_CELL);
                 y < std::min(ph, (r.y + r.height + PAINT_CELL - 1) / PAINT_CELL); ++y)
                row(codes, y, left, right);
        }
    };
    makeKey({&paint, oth ? &oth->paint : nullptr}, {pw, ph, mapW, mapH, layers});
    upperRows([&](const auto& codes, int y, int left, int right) {
        const size_t first = size_t(y) * pw + left;
        const auto* bytes = reinterpret_cast<const uint8_t*>(&first);
        gpuKeyScratch.insert(gpuKeyScratch.end(), bytes, bytes + sizeof(first));
        gpuKeyScratch.insert(gpuKeyScratch.end(), codes.begin() + first, codes.begin() + first + (right - left));
    });
    if (gpuPaintKey.empty() || gpuKeyScratch != gpuPaintKey) {
        gpuPaintKey.swap(gpuKeyScratch);
        if (pw <= 0 || ph <= 0) {
            const uint32_t none[2] = {0, 0};
            sink.setPaint(none, 1, 2, 1);
        } else {
            const size_t plane = size_t(pw) * ph;
            gpuPaint.assign(plane * layers, 0);
            auto fillRow = [&](const auto& codes, int y, int left, int right, int layer) {
                for (int x = left; x < right; ++x) {
                    const size_t i = size_t(y) * pw + x;
                    gpuPaint[layer * plane + i] = w3d::paintTexel(codes[i], x, y);
                }
            };
            for (int y = 0; y < ph; ++y) {
                if (paint.size() >= plane) fillRow(paint, y, 0, pw, 0);
                if (oth && oth->paint.size() >= plane) fillRow(oth->paint, y, 0, pw, 1);
            }
            upperRows([&](const auto& codes, int y, int left, int right) { fillRow(codes, y, left, right, 2); });
            sink.setPaint(gpuPaint.data(), pw, ph * layers, float(PAINT_CELL), layers);
        }
    }

    // Indoors / out of doors and how lit, per grid cell.
    const size_t cells = static_cast<size_t>(gridW) * gridH;
    const bool othZones = oth && oth->gridW == gridW && oth->gridH == gridH;
    makeKey({&zoneGrid, &darkGrid, othZones ? &oth->zoneGrid : nullptr, othZones ? &oth->darkGrid : nullptr},
            {gridW, gridH, envLook.lampsOn ? 1 : 0});
    // Room walls are static within a floor. Include the footprint in the key even if two rooms
    // have identical lighting grids (for example, when switching storeys).
    auto contactCasters = [&](const auto& floor, auto visit) {
        for (size_t i = 0; i < floor.walls.size(); ++i) {
            const auto mat = floor.wallMat[i];
            if (floor.wallHeight[i] <= 0 || (floor.wallTint[i] & kTintVoid)) continue;
            if (mat == WallMat::Brick || mat == WallMat::Concrete || mat == WallMat::Plaster ||
                mat == WallMat::Barrier || (mat == WallMat::Rock && !(floor.wallTint[i] & kTintSlope)))
                visit(floor.walls[i]);
        }
    };
    auto keyWall = [&](const IRect& wall) {
        const auto* data = reinterpret_cast<const uint8_t*>(&wall);
        gpuKeyScratch.insert(gpuKeyScratch.end(), data, data + sizeof wall);
    };
    contactCasters(*this, keyWall);
    keyWall(IRect{});
    if (othZones) contactCasters(*oth, keyWall);
    if (!gpuZoneKey.empty() && gpuKeyScratch == gpuZoneKey) {
        return;
    }
    gpuZoneKey.swap(gpuKeyScratch);
    gpuZones.assign(cells * 2, 0xFFFFFF00u);
    auto zoneFill = [&](const std::vector<uint8_t>& zg, const std::vector<uint8_t>& dg, size_t offset) {
        if (zg.size() < cells) {
            return;
        }
        for (size_t i = 0; i < cells; i++) {
            const ZoneType z = static_cast<ZoneType>(zg[i]);
            const bool open = outdoor(z);
            const int dark = dg.size() < cells ? 0 : dg[i];
            const int lit = open && !envLook.lampsOn ? 255 : 255 - dark * 102 / 255;
            // Blue dims indoor lighting. Outdoors it stores the four edges where loose
            // ground meets paving. Both sides mark the same edge, including courtyard patches.
            int dim = z == ZoneType::Basement ? 205 : 255;
            if (open) {
                const int x = int(i % gridW), y = int(i / gridW);
                auto hard = [&](int a, int b) {
                    const auto type = ZoneType(zg[size_t(b) * gridW + a]);
                    return type == ZoneType::Street || (type == ZoneType::Courtyard && (hash2(a / 2, b / 2) & 7) != 0);
                };
                const bool paved = hard(x, y);
                auto edge = [&](int a, int b) {
                    return a >= 0 && b >= 0 && a < gridW && b < gridH &&
                           outdoor(ZoneType(zg[size_t(b) * gridW + a])) && paved != hard(a, b);
                };
                dim -= edge(x-1, y) + 2 * edge(x+1, y) + 4 * edge(x, y-1) + 8 * edge(x, y+1);
            }
            gpuZones[offset + i] = 0xFF000000u | static_cast<uint32_t>(dim) << 16 | static_cast<uint32_t>(lit) << 8
                                 | (open ? 0u : 255u);
        }
    };
    // Alpha stores ambient visibility at cell centres. Take the darkest contact at a corner,
    // so splitting a long wall into several spans cannot deepen its shadow.
    auto contact = [&](const auto& floor, size_t offset) {
        contactCasters(floor, [&](const IRect& w) {
            const int right = w.x + w.width, bottom = w.y + w.height;
            for (int y = std::max(0, w.y / GRID_CELL - 1); y <= std::min(gridH - 1, bottom / GRID_CELL + 1); ++y) {
                for (int x = std::max(0, w.x / GRID_CELL - 1); x <= std::min(gridW - 1, right / GRID_CELL + 1); ++x) {
                    const int cx = x * GRID_CELL + GRID_CELL / 2, cy = y * GRID_CELL + GRID_CELL / 2;
                    const double dist = std::hypot(cx - std::clamp(cx, w.x, right), cy - std::clamp(cy, w.y, bottom));
                    uint32_t& texel = gpuZones[offset + size_t(y) * gridW + x];
                    const auto visibility = static_cast<uint32_t>(180 + 75 * std::min(1.0, dist / GRID_CELL));
                    texel = (texel & 0xffffffu) | (std::min(texel >> 24, visibility) << 24);
                }
            }
        });
    };
    zoneFill(zoneGrid, darkGrid, 0);
    contact(*this, 0);
    if (othZones) {
        zoneFill(oth->zoneGrid, oth->darkGrid, cells);
        contact(*oth, cells);
    } else {
        for (size_t i = 0; i < cells; i++) {
            gpuZones[cells + i] = gpuZones[i];
        }
    }
    sink.setZones(gpuZones.data(), gridW, gridH * 2, static_cast<float>(GRID_CELL));
}

void Game::fillWorldCamera(w3d::View& v) const {
    const Vec2 e = eye();
    v.storey = kH + 0.5f;
    v.w = WIDTH;
    v.h = HEIGHT;
    v.ex = e.x;
    v.ey = e.y;
    v.ez = eyeFrac() * WALL_WORLD_HEIGHT;
    v.roll = leanRoll();
    v.rollZoom = leanZoom();
    v.yaw = player.angle;
    v.focal = focal();
    v.cx = WIDTH / 2.0;
    v.pitch = player.pitch;   // a real tilt: the view axis meets the middle of the screen
    v.cy = HEIGHT / 2.0;
}

// sRGB -> linear conversion (for sending CPU colors to GPU with GL_SRGB8_ALPHA8 textures)
inline float srgbToLinear(float c) {
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

inline void toLinear(RGBA c, float* out) {
    out[0] = srgbToLinear(c.r / 255.0f);
    out[1] = srgbToLinear(c.g / 255.0f);
    out[2] = srgbToLinear(c.b / 255.0f);
}

inline void toLinear3(float r, float g, float b, float* out) {
    out[0] = srgbToLinear(r);
    out[1] = srgbToLinear(g);
    out[2] = srgbToLinear(b);
}

void Game::fillWorldView(w3d::View& v) const {
    fillWorldCamera(v);
    const env::Look& E = envLook;
    v.mapW = static_cast<float>(mapW);
    v.mapH = static_cast<float>(mapH);
    v.time = static_cast<float>(timeNow);

    const double amb = ambientNow();
    const float tr = static_cast<float>(E.tintR), tg = static_cast<float>(E.tintG), tb = static_cast<float>(E.tintB);
    const float ce = static_cast<float>(std::cos(E.sunElev));
    v.sunDir[0] = static_cast<float>(std::cos(E.sunAz)) * ce;
    v.sunDir[1] = static_cast<float>(std::sin(E.sunAz)) * ce;
    v.sunDir[2] = static_cast<float>(std::sin(E.sunElev));
    const float sun = static_cast<float>(amb * E.sunStrength) * 0.95f;
    toLinear3(sun * tr * 1.05f, sun * tg * 0.98f, sun * tb * 0.88f, v.sunCol);
    v.sunShadow = static_cast<float>(std::min(1.0, 0.35 + E.sunStrength));
    const float sky = static_cast<float>(amb) * (0.5f + 0.28f * static_cast<float>(1.0 - E.sunStrength));
    toLinear3(sky * tr * 0.95f, sky * tg, sky * tb * 1.08f, v.ambOut);
    const float in = static_cast<float>(lightAt(ZoneType::Interior)) * 0.62f;
    toLinear3(in, in, in * 1.02f, v.ambIn);
    v.exposure = tonemap::exposureFor(envResolved.time);
    toLinear(E.skyTop, v.skyTop);
    toLinear(E.skyHorizon, v.skyHorizon);
    toLinear(E.fog, v.fog);
    v.fogPerUnit = static_cast<float>(E.fogPerUnit());
    v.fogMax = static_cast<float>(E.fogMaxAmount());
    v.stars = E.stars;
    v.sunDisc = !E.stars && E.sunStrength > 0.3 && !E.rain;
    v.wet = E.wet;
    v.rain = envLook.rain ? static_cast<float>(envLook.rainDensity) : 0.0f;
    v.rainSheet = worldwet::rainSheet(v.rain, levelKind, rainIndoor);   // #1141: segments indoors are skipped per pixel
    v.fogGlow = static_cast<float>(std::max(0.0, std::min(1.0, (0.95 - envLook.fogScale) / 0.6)));   // clear 1.0: none
    v.clouds = E.rain ? 0.95f : E.fogScale < 0.6 ? 0.75f : 0.35f;
    v.flashlight = flashlightOn() ? 1.0f : 0.0f;

    // The lamps nearest the eye light the scene (street lamps only after dark).
    // Improved selection: score by view contribution, hysteresis, and fade in/out.
    struct Near {
        double score;           // lower = better (like distance)
        w3d::PointLight l;
        int fixtureIndex = -1;  // which light fixture this is
        float strength = 1.0f;  // fade in/out (0..1)
    };
    std::vector<Near> candidates;
    candidates.reserve(lights.size());

    // `dz`: where the lamp's floor stands from yours (a storey down for the street seen from an upper floor).
    auto addLamp = [&](const LightFixture& l, int index, float dz) {
        if (l.broken || (l.street && !E.lampsOn)) {
            return;
        }
        w3d::PointLight p;
        p.x = static_cast<float>(l.x);
        p.y = static_cast<float>(l.y);
        if (l.street) {
            p.z = kH * 0.9f;
            p.radius = static_cast<float>(l.radius * 1.15);
            toLinear3(1.0f, 0.8f, 0.52f, &p.r);
            if (l.flood) {
                p.z = kH * 0.98f;
                toLinear3(1.25f, 1.2f, 1.08f, &p.r);   // a hard, whiter light
            }
        } else {
            p.z = kH - 14;
            p.radius = -static_cast<float>(l.radius * 1.25);   // negative: a room light (see the shader)
            const float k = static_cast<float>(lightAt(ZoneType::Interior)) * 0.6f;
            toLinear3(0.95f * k, 0.97f * k, 1.0f * k, &p.r);
        }

        // Rank each fixture at its actual height. Penalise distance before
        // subtracting the radius so a negative score cannot reward a lamp behind us.
        p.z += dz;
        const double dx = l.x - v.ex;
        const double dy = l.y - v.ey;
        double score = std::hypot(dx, dy, p.z - v.ez);

        // Weight down lights behind the camera (> 90 degrees off view direction)
        const double toLight = std::atan2(dy, dx);
        const double angleDiff = std::abs(normAng(toLight - v.yaw));
        if (angleDiff > kPi / 2) {
            score *= 1.0 + (angleDiff - kPi / 2) * 0.5;  // up to 2x penalty for directly behind
        }

        // Weight down lights outside horizontal view cone (approx 90 degree FOV)
        if (angleDiff > kPi / 4) {
            score *= 1.0 + (angleDiff - kPi / 4) * 0.25;
        }

        p.floorZ = dz;
        candidates.push_back({score - l.radius, p, index, 1.0f});
    };
    for (size_t i = 0; i < lights.size(); ++i) {
        addLamp(lights[i], static_cast<int>(i), 0.0f);
    }
    // Include indoor fixtures seen through stairwells as well as the street
    // below the windows. The neighbouring mesh is excluded from uppers_.
    size_t lampSlots = lights.size();
    if (belowLevel == curLevel && otherLevel >= 0 && !belowMesh.v.empty()) {
        const auto& nearby = levels[static_cast<size_t>(otherLevel)].lights;
        for (size_t j = 0; j < nearby.size(); ++j) {
            addLamp(nearby[j], static_cast<int>(lampSlots + j), otherDz * (kH + 0.5f));
        }
        lampSlots += nearby.size();
    }
    // In the street, the rooms of the upper floors drawn for real are lit by their own lamps (#44), a storey up.
    if (curLevel == 0) {
        for (const UpperMesh& u : uppers_) {
            const std::vector<LightFixture>& up = levels[static_cast<size_t>(u.level)].lights;
            for (size_t j = 0; j < up.size(); ++j) {
                if (!up[j].street) {
                    addLamp(up[j], static_cast<int>(lampSlots + j), kH + 0.5f);
                }
            }
            lampSlots += up.size();
        }
    }

    // Sort by score
    std::sort(candidates.begin(), candidates.end(),
              [](const Near& a, const Near& b) { return a.score < b.score; });

    // Hysteresis: keep lights that were in the previous frame's selection
    // unless a new light beats them by a margin
    static std::vector<int> prevSelected;  // fixture indices that were selected last frame
    static std::vector<float> lightFade;   // fade state per fixture index (persists across frames)

    const double kHysteresisMargin = 50.0;  // world units
    const double kFadeSpeed = 3.0;          // per second (0.3s fade)

    // Ensure lightFade is large enough
    if (lightFade.size() < lampSlots) {
        lightFade.resize(lampSlots, 0.0f);
    }

    // Update fade states
    const double dt = lastDt_;

    // Apply hysteresis: previously selected lights get a score bonus
    // Create a copy with effective scores for selection
    struct ScoredCandidate {
        double effectiveScore;
        int fixtureIndex;
    };
    std::vector<ScoredCandidate> scored;
    scored.reserve(candidates.size());
    for (const Near& c : candidates) {
        bool wasSelected = false;
        for (int idx : prevSelected) {
            if (idx == c.fixtureIndex) {
                wasSelected = true;
                break;
            }
        }
        double effectiveScore = c.score;
        if (wasSelected) {
            effectiveScore -= kHysteresisMargin;
        }
        scored.push_back({effectiveScore, c.fixtureIndex});
    }

    // Sort by effective score (with hysteresis)
    std::sort(scored.begin(), scored.end(),
              [](const ScoredCandidate& a, const ScoredCandidate& b) { return a.effectiveScore < b.effectiveScore; });

    // Select top kMaxLights by effective score
    std::vector<int> newSelected;
    newSelected.reserve(w3d::kMaxLights);
    for (size_t i = 0; i < scored.size() && newSelected.size() < w3d::kMaxLights; ++i) {
        newSelected.push_back(scored[i].fixtureIndex);
    }

    // Update fade states
    for (int idx : newSelected) {
        lightFade[idx] = std::min(1.0f, lightFade[idx] + static_cast<float>(kFadeSpeed * dt));
    }

    // Fade out lights that were selected but aren't anymore
    for (int idx : prevSelected) {
        bool stillSelected = false;
        for (int newIdx : newSelected) {
            if (newIdx == idx) {
                stillSelected = true;
                break;
            }
        }
        if (!stillSelected) {
            lightFade[idx] = std::max(0.0f, lightFade[idx] - static_cast<float>(kFadeSpeed * dt));
        }
    }

    prevSelected = newSelected;

    // Build final light list with faded strengths
    v.lights.clear();
    v.lights.reserve(newSelected.size());
    for (int idx : newSelected) {
        w3d::PointLight l;
        // Find the candidate with this fixture index
        for (const Near& c : candidates) {
            if (c.fixtureIndex == idx) {
                l = c.l;
                // Apply fade to color (not radius, to keep light volume consistent during fade)
                const float f = lightFade[idx];
                l.r *= f;
                l.g *= f;
                l.b *= f;
                v.lights.push_back(l);
                break;
            }
        }
    }
    // A blast's flash lights everything around it for a moment (#143), ahead of every lamp. It lights the inside
    // of a building when it goes off indoors and the street otherwise (the shader's sign rule for its lights).
    std::vector<w3d::PointLight> blasts;
    for (const Fireball& f : fireballs) {
        const blastfx::Light bl = blastfx::light(f.size, f.t);
        if (bl.radius <= 0) {
            continue;
        }
        w3d::PointLight p;
        p.x = static_cast<float>(f.x);
        p.y = static_cast<float>(f.y);
        p.floorZ = static_cast<float>(f.rise * (kH + 0.5f));
        p.z = static_cast<float>(bl.z) + p.floorZ;
        p.radius = static_cast<float>(f.outside ? bl.radius : -bl.radius);
        p.r = static_cast<float>(bl.r);
        p.g = static_cast<float>(bl.g);
        p.b = static_cast<float>(bl.b);
        blasts.push_back(p);
    }
    if (!blasts.empty()) {
        v.lights.insert(v.lights.begin(), blasts.begin(), blasts.end());
        if (v.lights.size() > static_cast<size_t>(w3d::kMaxLights)) {
            v.lights.resize(static_cast<size_t>(w3d::kMaxLights));
        }
    }
}
