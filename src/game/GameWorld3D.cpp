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
#include "game/WorldSprites.h"
#include "game/WorldEffects.h"
#include "core/DustMotes.h"
#include "core/ToneMap.h"
#include "gfx/FloorPaint.h"
#include "gfx/SoldierGpu.h"
#include "gfx/WorldProjection.h"
#include "gfx/WorldModel.h"
#include "world/Materials.h"

using namespace cfg;

// The level as solid, textured 3D geometry for the GPU renderer: floors and ceilings from the zones, every wall
// and prop as a real box (windows cut through, broken panes open), lamps, light panels and doors.

namespace {

constexpr float kH = static_cast<float>(WALL_WORLD_HEIGHT);
constexpr float kDoorH = kH * 0.68f;

// The paint on the room side of an outside wall (its plaster skin), by the wall's look: off-white, grey, cream, sage.
uint32_t roomPaint(uint8_t tint) {
    static const uint32_t kPaints[] = {0xebe6dc, 0xe4e6e2, 0xece3d2, 0xe2e6dc};
    return kPaints[(tint & kTintLook) % 4];
}
constexpr float kDoorCasingW = 3.0f, kDoorCasingProud = 1.0f;   // a door casing's width and how far it stands proud

uint32_t mix32(uint32_t h) {
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    return h ^ (h >> 16);
}
uint32_t hash2(int a, int b) { return mix32(static_cast<uint32_t>(a) * 0x9E3779B1u ^ mix32(static_cast<uint32_t>(b) + 0x632BE5ABu)); }

uint32_t pickColour(const uint32_t* colours, int n, uint32_t h) { return colours[h % static_cast<uint32_t>(n)]; }

void floorQuad(w3d::MeshData& m, float x0, float y0, float x1, float y1, float z, bool up, uint32_t rgb, w3d::Mat mat,
               float glow = 0) {
    const float a[3] = {x0, y0, z}, b[3] = {x1, y0, z}, c[3] = {x1, y1, z}, d[3] = {x0, y1, z};
    const float n[3] = {0, 0, up ? 1.0f : -1.0f};
    m.quad(a, b, c, d, n, rgb, mat, glow);
}

// A cluster of leaf cards round c (radius rad): `cards` cards of about `size` half-width, each turned its own way,
// so from any side the crown shows a ragged, see-through mass of leaves instead of a smooth blob.
// Leaves stay within maxR of the trunk (tx, ty) across and above minZ, so the crown neither hangs at eye height
// (the sight and shooting checks know only the trunk) nor reaches through a building's wall.
void leafCluster(w3d::MeshData& m, float cx, float cy, float cz, float rad, float size, int cards, uint32_t seed,
                 uint32_t leaf, float tx, float ty, float maxR, float minZ) {
    for (int k = 0; k < cards; k++) {
        const uint32_t h = hash2(static_cast<int>(seed) + k * 7, 313);
        auto f = [h](int sh) { return ((h >> sh) & 255) / 255.0f; };
        // A random point in the cluster, a random facing.
        const float a = f(0) * 6.2831853f, b = std::acos(1 - 2 * f(8)), rr = rad * (0.35f + 0.65f * f(16));
        float c[3] = {cx + std::cos(a) * std::sin(b) * rr, cy + std::sin(a) * std::sin(b) * rr,
                      cz + std::cos(b) * rr * 0.75f};
        const float ya = f(24) * 6.2831853f, tilt = (f(4) - 0.5f) * 1.6f;
        const float s = size * (0.75f + 0.5f * f(12));
        float* cc = c;
        const float ox = cc[0] - tx, oy = cc[1] - ty, od = std::sqrt(ox * ox + oy * oy), lim = std::max(0.0f, maxR - s);
        if (od > lim && od > 1e-3f) {
            cc[0] = tx + ox / od * lim;
            cc[1] = ty + oy / od * lim;
        }
        cc[2] = std::max(cc[2], minZ + s);
        const float u[3] = {std::cos(ya) * s, std::sin(ya) * s, 0};
        const float v[3] = {-std::sin(ya) * std::sin(tilt) * s, std::cos(ya) * std::sin(tilt) * s, std::cos(tilt) * s};
        const uint32_t shade = ((h >> 20) & 1) ? leaf : (leaf & 0xfefefe) + 0x080a04;
        m.card(c, u, v, shade);
    }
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
void hexa(w3d::MeshData& m, const float c[8][3], uint32_t rgb, w3d::Mat mat, float glow = 0) {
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

// A car in its own frame: x along its length (front at +x), y across, centred on the origin, z up from the road.
// A car's lower body as one rounded, smoothly shaded shell (#194): cross-sections along its length with rounded
// shoulders and a slight tumblehome, the corners rounded in plan, the bonnet sloping to a rounded nose and the boot
// deck to a rounded tail, the cabin's waist flat between c0 and c1, and the sill rising over each axle into a wheel
// arch. About 500 triangles.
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
            if (x >= k) return belt - 2 - (c0 - x) / std::max(1.0f, c0 - k);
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
    constexpr int kRing = 10;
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
            v.mat = static_cast<float>(kPlastic);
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
            m.quad(a, b, c, c, n, paint, kPlastic);
        }
    }
}

void carBody(w3d::MeshData& m, float len, float wid, float top, uint32_t paint, bool glassOut = false) {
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
    // Lights: white at the front, red at the back.
    for (float sy : {-1.0f, 1.0f}) {
        m.box(L - 5, sy * W * 0.62f - 6, belt - 14, L + 0.6f, sy * W * 0.62f + 6, belt - 9, 0xfff4d0, kGlass, 0.6f, false);
        m.box(-L - 0.8f, sy * W * 0.66f - 6, belt - 14, -L + 3, sy * W * 0.66f + 6, belt - 9, 0xd02020, kGlass, 0.4f, false);
    }
    // Cabin: raked windscreen and rear window, tinted glass, pillars and a painted roof.
    const float inset = wid * 0.07f, roof = top - 3;
    const float rake = len * 0.12f;
    const float glass[8][3] = {{c0, -W + inset, belt - 1}, {c1, -W + inset, belt - 1}, {c1, W - inset, belt - 1}, {c0, W - inset, belt - 1},
                               {c0 + rake * 0.7f, -W + inset + 4, roof}, {c1 - rake, -W + inset + 4, roof},
                               {c1 - rake, W - inset - 4, roof}, {c0 + rake * 0.7f, W - inset - 4, roof}};
    if (glassOut) {
        // Shot out: no pane, just the dark inside of the cabin showing through the frame.
        const float in = 3.0f;
        const float cab[8][3] = {{c0 + in, -W + inset + in, belt}, {c1 - in, -W + inset + in, belt}, {c1 - in, W - inset - in, belt},
                                 {c0 + in, W - inset - in, belt}, {c0 + rake * 0.7f + in, -W + inset + 4 + in, roof - 1},
                                 {c1 - rake - in, -W + inset + 4 + in, roof - 1}, {c1 - rake - in, W - inset - 4 - in, roof - 1},
                                 {c0 + rake * 0.7f + in, W - inset - 4 - in, roof - 1}};
        hexa(m, cab, 0x0c0d0f, kPlastic);
        // Glass left in the corners of the frame.
        m.box(c0 + rake * 0.7f, -W + inset + 3, roof - 4, c0 + rake * 0.7f + 3, -W + inset + 7, roof - 1, 0x24303c, kPlastic, 0, false);
    } else {
        hexa(m, glass, 0x24303c, kGlass);
    }
    // Roof: a painted panel over the glass with its edges rounded off (chamfered toward the crown), not a flat slab.
    {
        const float r0 = c0 + rake * 0.7f - 1, r1 = c1 - rake + 1, ry = W - inset - 3, e = 2.5f;
        const float roofC[8][3] = {{r0, -ry, roof}, {r1, -ry, roof}, {r1, ry, roof}, {r0, ry, roof},
                                   {r0 + e, -ry + e, top}, {r1 - e, -ry + e, top}, {r1 - e, ry - e, top}, {r0 + e, ry - e, top}};
        hexa(m, roofC, paint, kPlastic);
    }
    const float mx = (c0 + c1) * 0.5f;
    for (float sy : {-1.0f, 1.0f}) {
        const float y0 = sy * (W - inset) - 1.2f, y1 = y0 + 2.4f;
        m.box(mx - 2.5f, std::min(y0, y1), belt - 1, mx + 2.5f, std::max(y0, y1), roof, paint, kPlastic, 0, false);   // B pillar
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
        m.wheel(along, acr + side * 1.2f, wheelR, wheelR * 0.55f, 5.2f, true, 16, 0xa8acb0, kPlastic);
        m.wheel(along, acr + side * 6.6f, wheelR, wheelR * 0.16f, 0.8f, true, 8, 0x5a5e64, kPlastic);   // hub cap
        for (int k = 0; k < 5; k++) {
            const float a = 6.2831853f * k / 5;
            m.wheel(along + std::cos(a) * wheelR * 0.3f, acr + side * 6.4f, wheelR + std::sin(a) * wheelR * 0.3f, wheelR * 0.05f, 0.7f, true, 6,
                    0x303236, kPlastic);   // wheel nuts
        }
    }
    // Exhaust tail pipe, number-plate light and a roof aerial.
    m.box(-L - 5, W * 0.55f - 1.6f, sill + 1.4f, -L - 1, W * 0.55f + 1.6f, sill + 4.6f, 0x7c8084, kPlastic, 0, false);
    m.box(-L - 3.2f, -3, sill + 16, -L - 0.5f, 3, sill + 16.8f, 0x2a2b2e, kPlastic, 0, false);
    m.box(-L + len * 0.3f, -0.6f, top, -L + len * 0.3f + 1.2f, 0.6f, top + 10, 0x1e1f22, kPlastic, 0, false);
}

// A parked six-wheel field truck: tall cab, open slatted cargo bed, separate axles and deep tyres.
void truckBody(w3d::MeshData& m, float len, float wid, float top) {
    using namespace w3d;
    const float L = len * 0.5f, W = wid * 0.5f;
    const float wheelR = std::min(top * 0.19f, W * 0.38f);
    const float cab0 = L * 0.20f, cab1 = L * 0.86f;
    const uint32_t olive = 0x928368, dark = 0x45473e, trim = 0x615f50;
    m.box(-L + 4, -W * 0.65f, wheelR * 1.25f, L - 3, W * 0.65f, wheelR * 1.55f, dark, kPlastic);
    m.box(-L + 5, -W * 0.82f, top * 0.39f, cab0 + 4, W * 0.82f, top * 0.48f, trim, kCorrugated);
    for (float side : {-1.0f, 1.0f}) {
        const float y = side * W;
        // Open slatted bed: daylight between the boards gives the truck its cargo silhouette.
        for (int rail = 0; rail < 3; ++rail) {
            const float z = top * (0.49f + 0.10f * rail);
            m.box(-L + 5, y - 3.0f, z, cab0 + 4, y + 3.0f, z + top * 0.065f,
                  rail & 1 ? olive : trim, kCorrugated);
        }
        m.box(-L + 5, y - 5.0f, top * 0.75f, cab0 + 4, y + 5.0f, top * 0.79f, trim, kPlastic);
        for (float x = -L + 13; x < cab0; x += 48) {
            m.box(x, y - 5, top * 0.43f, x + 5, y + 5, top * 0.79f, dark, kPlastic);
        }
        m.box(cab0 + 9, y * 0.84f - 1, top * 0.29f, cab1 - 5, y * 0.84f + 1,
              top * 0.78f, olive, kPlastic);
        m.box(cab0 + 14, y * 0.84f - 2, top * 0.52f, cab1 - 10, y * 0.84f + 2,
              top * 0.76f, 0x596a70, kGlass);
        m.box(cab0 + 15, y * 0.84f - 3, top * 0.49f, cab1 - 8, y * 0.84f + 3,
              top * 0.52f, olive, kPlastic);
        m.box(cab0 + 18, y - 6, top * 0.44f, cab0 + 30, y + 6, top * 0.47f,
              0x9a9881, kPlastic); // door handle
        m.box(cab1 - 19, y - 10, top * 0.53f, cab1 - 15, y + 10, top * 0.60f,
              dark, kPlastic); // mirror
    }
    m.box(cab0, -W * 0.84f, wheelR * 1.25f, cab1, W * 0.84f, top * 0.53f, olive, kCorrugated);
    m.box(cab0, -W * 0.84f, top * 0.77f, cab1, W * 0.84f, top * 0.88f, olive, kCorrugated);
    m.box(cab1 - 3, -W * 0.66f, top * 0.53f, cab1 + 2, W * 0.66f, top * 0.77f,
          0x596a70, kGlass); // windscreen
    m.box(cab1, -W * 0.54f, top * 0.31f, L - 2, W * 0.54f, top * 0.51f, olive, kCorrugated); // bonnet
    m.box(L - 3, -W * 0.48f, top * 0.27f, L + 2, W * 0.48f, top * 0.44f, dark, kDiamond);
    m.box(L - 5, -W, top * 0.20f, L + 4, W, top * 0.27f, 0x515149, kPlastic);
    for (float side : {-1.0f, 1.0f}) {
        const float y = side * W * 0.72f;
        m.box(L - 2, y - 9, top * 0.42f, L + 2, y + 9, top * 0.48f,
              0xd5caa2, kGlass, 0.2f);
        for (float x : {-L * 0.72f, -L * 0.30f, L * 0.64f}) {
            m.wheel(x, side * (W * 0.85f), wheelR, wheelR, 9, true, 18, 0x171919, kRubber);
            m.wheel(x, side * (W * 0.85f + 8), wheelR, wheelR * 0.42f, 1.5f,
                    true, 12, 0x77766a, kPlastic);
        }
    }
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

} // namespace

uint64_t Game::worldSignature() const {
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
    add(static_cast<uint64_t>(static_cast<int>(player.x / 400.0)) << 32 |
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
            out(a + 6.5f, a + 8.5f, z + 4, z + 15, 13.4f, 13.9f, 0x8a8c90, kPlastic);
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

void Game::wallLook(size_t i, w3d::Mat& mat, uint32_t& rgb) const {
    using namespace w3d;
    static const uint32_t kBricks[] = {0xa4513b, 0x8f4733, 0xb26a4c, 0x9a5e46};
    static const uint32_t kConcretes[] = {0xb9b6ad, 0xaaa69b, 0xc4bdad};
    static const uint32_t kPlasters[] = {0xe6e0d2, 0xd8dee2, 0xe6d8c2, 0xdfe6d6};
    const IRect& r = walls[i];
    const uint32_t h = hash2(static_cast<int>(i), r.x + r.y * 7);
    mat = wallMat[i] == WallMat::Brick ? kBrick : wallMat[i] == WallMat::Plaster ? kPlaster : kConcrete;
    rgb = wallMat[i] == WallMat::Brick ? pickColour(kBricks, 4, h)
        : wallMat[i] == WallMat::Plaster ? pickColour(kPlasters, 4, h) : pickColour(kConcretes, 3, h);
    // A building's outer shell carries its look: one colour of its material for the whole building, so it
    // reads as one building and differs from the one next door (pieces without a look keep a shade by hash).
    const int look = wallTint[i] & kTintLook;
    if (look && !(wallTint[i] & kTintStep)
        && (wallMat[i] == WallMat::Brick || wallMat[i] == WallMat::Plaster || wallMat[i] == WallMat::Concrete)) {
        // red, dark red, orange, buff, grey, brown, whitewashed
        static const uint32_t kBrickLooks[7] = {0xa4513b, 0x7e3d2e, 0xb8704e, 0xc9a36a, 0x8d8780, 0x7a5240, 0xd6cfc2};
        // light, mid, warm, green-grey, blue-grey, dark, pale
        static const uint32_t kConcreteLooks[7] = {0xbdb9af, 0xa29e94, 0xc6b9a2, 0x9fa898, 0x98a3ad, 0x85827c, 0xd2cec4};
        // cream, pale blue, sand, pale green, terracotta, ochre, white
        static const uint32_t kPlasterLooks[7] = {0xe6e0d2, 0xcfdbe3, 0xe3d2b4, 0xd3e0cc, 0xd9a58a, 0xe2c078, 0xf0eee8};
        rgb = (wallMat[i] == WallMat::Brick ? kBrickLooks : wallMat[i] == WallMat::Plaster ? kPlasterLooks : kConcreteLooks)[look - 1];
    }
    if (wallTint[i] & kTintStep) {
        mat = kConcrete;
        // Alternate treads a shade apart, so a flight reads as steps even from straight above.
        rgb = ((r.x + r.y) / std::max(1, std::min(r.width, r.height)) & 1) ? 0xb6b2a8 : 0x96928a;
    }
}

struct Game::WallMeshBuilder {
    const Game& game;
    w3d::MeshData& m;
    size_t i;
    int hiddenUpper;
    const IRect& r = game.walls[i];
    float hgt = game.wallHeight[i];
    uint8_t tint = game.wallTint[i];
    float x0 = static_cast<float>(r.x), y0 = static_cast<float>(r.y);
    float x1 = static_cast<float>(r.x + r.width), y1 = static_cast<float>(r.y + r.height);
    float cxw = (x0 + x1) * 0.5f, cyw = (y0 + y1) * 0.5f;
    bool alongX = r.width >= r.height;
    float A0 = alongX ? x0 : y0, A1 = alongX ? x1 : y1;
    int idx = static_cast<int>(i);
    bool full = hgt > 0.99f;
    bool upperReal = (tint & kTintStorey) && (game.upperDrawnOver(cxw, cyw) ||
                     (hiddenUpper >= 0 && game.levels[hiddenUpper].footprint.contains(r.x + r.width / 2, r.y + r.height / 2)));
    bool storey = full && (tint & kTintStorey) && !upperReal &&
                  !(game.otherDz > 0 && game.otherLevel > 0 && game.levels[game.otherLevel].kind == 1 &&
                    game.levels[game.otherLevel].footprint.contains(r.x + r.width / 2, r.y + r.height / 2));
    float top = storey ? 2 * kH : hgt * kH;

    bool scanned(const char* name, float x0, float y0, float z0, float x1, float y1, float z1, bool solidOnly = false) const {
        using namespace w3d;
        const float dx = (x0 + x1) * 0.5f - static_cast<float>(game.player.x);
        const float dy = (y0 + y1) * 0.5f - static_cast<float>(game.player.y);
        const float distance2 = dx * dx + dy * dy;
        if (distance2 > 1000.0f * 1000.0f) return false; // distant silhouettes use the cheaper built-in mesh
        const bool lod = distance2 > 350.0f * 350.0f;
        return worldmodel::append(m, game.assetsDir + "/models/world/" + name + ".mdl", x0, y0, z0, x1, y1, z1, lod,
                                  solidOnly);
    }

    void seg(float a0, float a1, float z0, float z1, uint32_t rgb, w3d::Mat mat, float grow = 0, float glow = 0) const {
        using namespace w3d;
        if (alongX) {
            m.box(a0, y0 - grow, z0, a1, y1 + grow, z1, rgb, mat, glow);
        } else {
            m.box(x0 - grow, a0, z0, x1 + grow, a1, z1, rgb, mat, glow);
        }
    }

    // An outside wall's face toward the rooms (outFace: the side outdoorFace says is open air): a box on that face
    // only, from a tenth of a unit inside the wall to `depth` proud of it.
    static constexpr float kSkin = 0.3f;
    void innerFace(int outFace, float a0, float a1, float z0, float z1, uint32_t rgb, w3d::Mat mat, float depth) const {
        const float c0 = alongX ? y0 : x0, c1 = alongX ? y1 : x1;
        const float lo = outFace > 0 ? c0 - depth : c1 - 0.1f, hi = outFace > 0 ? c0 + 0.1f : c1 + depth;
        if (alongX) {
            m.box(a0, lo, z0, a1, hi, z1, rgb, mat);
        } else {
            m.box(lo, a0, z0, hi, a1, z1, rgb, mat);
        }
    }

    // The indoor skin of an outside wall, up to the ceiling and cut round the windows: painted plaster in a room
    // (returns 1), or the wall's own material a shade darker in a warehouse hall (returns 2).
    int appendInnerSkin(int outFace, uint32_t rgb, w3d::Mat mat) const {
        using namespace w3d;
        const float across = outFace > 0 ? (alongX ? y0 : x0) - 24 : (alongX ? y1 : x1) + 24;
        const float mid = (A0 + A1) * 0.5f;
        const bool hall = game.zoneAt(alongX ? mid : across, alongX ? across : mid) == ZoneType::Warehouse;
        const uint32_t c = hall ? shade32(rgb, 0.8f) : roomPaint(tint);
        const Mat mt = hall ? mat : kPlaster;
        const float zTop = std::min(top, kH);
        float cursor = A0;
        if (game.isWindowWall(idx)) {
            const float zLow = static_cast<float>((1.0 - windows::kBottom) * kH);
            const float zHigh = static_cast<float>((1.0 - windows::kTop) * kH);
            const float W = static_cast<float>(windows::kWidth);
            const windows::Row row = game.windowRow(idx);
            for (int k = 0; k < row.count; k++) {
                if (!row.has(k)) continue;
                const float start = static_cast<float>(row.windowStart(k));
                const float ws = std::max(A0, start), we = std::min(A1, start + W);
                if (ws - cursor > 0.25f) innerFace(outFace, cursor, ws, 0, zTop, c, mt, kSkin);
                if (we - ws > 0.25f) {
                    innerFace(outFace, ws, we, 0, zLow, c, mt, kSkin);
                    innerFace(outFace, ws, we, zHigh, zTop, c, mt, kSkin);
                }
                cursor = std::max(cursor, we);
            }
        }
        if (A1 - cursor > 0.25f) innerFace(outFace, cursor, A1, 0, zTop, c, mt, kSkin);
        return hall ? 2 : 1;
    }

    void appendPerimeter() const {
        using namespace w3d;
        // Weathered chain-link panels rise above the low compound wall on the field approach.
        // Keep the concrete collision and its gaps intact. The world mesh is cached, so
        // all panels must be present even when the player starts far away.
        const bool perimeter = game.compound.width > 0 && game.compound.height > 0 &&
                game.wallMat[i] == WallMat::Concrete && std::fabs(hgt - 0.72f) < 0.01f &&
                (alongX ? (r.y == game.compound.y || r.y + r.height == game.compound.y + game.compound.height)
                        : (r.x == game.compound.x || r.x + r.width == game.compound.x + game.compound.width));
        if (perimeter) {
            const int panels = std::max(1, static_cast<int>(std::ceil((A1 - A0) / 185.0f)));
            for (int k = 0; k < panels; ++k) {
                const float a = A0 + (A1 - A0) * k / panels;
                const float b = A0 + (A1 - A0) * (k + 1) / panels;
                const float px = alongX ? (a + b) * 0.5f : cxw;
                const float py = alongX ? cyw : (a + b) * 0.5f;
                const float dx = px - static_cast<float>(game.player.x), dy = py - static_cast<float>(game.player.y);
                const bool lod = dx * dx + dy * dy > 350.0f * 350.0f;
                const char* panel = alongX ? "chainlink_panel" : "chainlink_panel_y";
                const float fz0 = top - 28.0f, fz1 = top + 137.0f;
                const float inset = 2.0f;
                worldmodel::append(m, game.assetsDir + "/models/world/" + panel + ".mdl",
                                   alongX ? a : x0 - inset, alongX ? y0 - inset : a, fz0,
                                   alongX ? b : x1 + inset, alongX ? y1 + inset : b, fz1, lod);
            }
        }
    }

    void appendFacade() const {
        using namespace w3d;
        Mat mat;
        uint32_t rgb;
        game.wallLook(i, mat, rgb);
        if (!game.isWindowWall(idx)) {
            m.box(x0, y0, 0, x1, y1, top, rgb, mat);
        } else {
            // Real window openings: wall pieces between them, a sill below and a lintel above each, a
            // frame and a centre bar, and glass in every pane that is still whole.
            const float zLow = static_cast<float>((1.0 - windows::kBottom) * kH);
            const float zHigh = static_cast<float>((1.0 - windows::kTop) * kH);
            const float W = static_cast<float>(windows::kWidth);
            const float fr = static_cast<float>(windows::kFrame);
            const windows::Row row = game.windowRow(idx);
            float cursor = A0;
            // Only whole windows (windows::rowFor keeps them clear of the ends); clipping stays as a guard.
            auto clipSeg = [&](float a0, float a1, float z0, float z1, uint32_t c, Mat mt, float grow = 0, float glow = 0) {
                a0 = std::max(a0, A0);
                a1 = std::min(a1, A1);
                if (a1 - a0 > 0.25f) {
                    seg(a0, a1, z0, z1, c, mt, grow, glow);
                }
            };
            for (int k = 0; k < row.count; k++) {
                if (!row.has(k)) {
                    continue;
                }
                const float ws = static_cast<float>(row.windowStart(k)), we = ws + W;
                clipSeg(cursor, ws, 0, top, rgb, mat);
                clipSeg(ws, we, 0, zLow, rgb, mat);
                clipSeg(ws, we, zHigh, top, rgb, mat);
                clipSeg(ws - 4, we + 4, zLow - 5, zLow + 0.5f, 0xd6d0c4, kConcrete, 4);   // stone sill
                clipSeg(ws, ws + fr, zLow, zHigh, 0xece8e0, kPlastic, 1);
                clipSeg(we - fr, we, zLow, zHigh, 0xece8e0, kPlastic, 1);
                clipSeg(ws + W / 2 - 3, ws + W / 2 + 3, zLow, zHigh, 0xece8e0, kPlastic, 0.5f);
                for (int pane = 0; pane < 2; pane++) {
                    const int key = idx * 64 + k * 2 + pane;
                    if (game.paneBroken(key)) {
                        continue;
                    }
                    const float p0 = std::max(A0, pane == 0 ? ws + fr : ws + W / 2 + 3);
                    const float p1 = std::min(A1, pane == 0 ? ws + W / 2 - 3 : we - fr);
                    if (p1 - p0 < 0.25f) {
                        continue;
                    }
                    const float lit = game.envLook.lampsOn && (hash2(key, 3) % 3 != 0) ? 0.55f : 0.0f;
                    const uint32_t glass = lit > 0 ? 0xffd28a : 0x7d9ab4;
                    // Thin sheet across the middle of the wall's thickness.
                    const float mid = alongX ? (y0 + y1) * 0.5f : (x0 + x1) * 0.5f;
                    if (alongX) {
                        m.box(p0, mid - 1, zLow, p1, mid + 1, zHigh, glass, kGlass, lit);
                    } else {
                        m.box(mid - 1, p0, zLow, mid + 1, p1, zHigh, glass, kGlass, lit);
                    }
                }
                cursor = std::min(we, A1);
            }
            clipSeg(cursor, A1, 0, top, rgb, mat);
        }
        if (storey || (full && upperReal)) {
            seg(A0, A1, kH - 4, kH + 6, 0xcfc6b4, kConcrete, 4);   // belt course between the storeys
        }
        if (full && !(tint & kTintStep)) {
            game.addFacadeDetail(m, i, rgb, top, storey);
        }
        if (full && !(tint & kTintStep)) {
            seg(A0, A1, top - 5, top, game.wallMat[i] == WallMat::Plaster ? 0xf2efe8 : 0xcfc6b4, kConcrete, 2);   // coping
        }
        // Exterior walls are plastered and painted inside: a thin skin over the face toward the rooms, cut round the
        // windows, so a room is not lined in street brick (a warehouse hall keeps its bare wall, a shade darker).
        const int outFace = full && !(tint & kTintStep) ? game.outdoorFace(i) : 0;
        const int skin = outFace != 0 ? appendInnerSkin(outFace, rgb, mat) : 0;   // 1 plaster, 2 bare
        // Skirting along the foot of a wall and, on plaster, a few notices and a picture rail: rooms less bare.
        if (full && !(tint & kTintStep) && (A1 - A0) > 24) {
            seg(A0, A1, 0, 5, game.wallMat[i] == WallMat::Brick ? 0x6a4a3c : 0x7a7870, kConcrete, 0.6f);
            // Room dressing (picture rail, crown moulding, sockets, a switch, notices): on both faces of a plaster
            // partition, and on the plastered inner face of an outside wall. Never on a facade or round windows.
            auto dress = [&](auto put, float tp) {
                put(A0, A1, tp - 12, tp - 10.5f, 0xcfc8b8, kPlaster, 0.5f);   // picture rail
                put(A0, A1, tp - 4, tp, 0xebe7df, kPlaster, 1.4f);            // crown moulding
                put(A0, A1, tp - 5.2f, tp - 4, 0xd8d3c8, kPlaster, 0.8f);
                // Power sockets low on the wall, a light switch near each end.
                {
                    const float len0 = A1 - A0;
                    const int sockets = static_cast<int>(len0 / 130);
                    for (int k = 0; k < sockets; k++) {
                        const float at = A0 + len0 * (k + 0.5f) / std::max(1, sockets);
                        put(at - 2.4f, at + 2.4f, 9, 13.5f, 0xf2f0ea, kPlastic, 0.45f);
                        put(at - 1.6f, at - 0.9f, 10.6f, 11.9f, 0x3a3a3a, kPlastic, 0.55f);
                        put(at + 0.9f, at + 1.6f, 10.6f, 11.9f, 0x3a3a3a, kPlastic, 0.55f);
                    }
                    if (len0 > 60) {
                        const float sw = (hash2(idx, 29) & 1) ? A0 + 12 : A1 - 12;
                        put(sw - 2, sw + 2, tp * 0.55f, tp * 0.55f + 5, 0xf2f0ea, kPlastic, 0.45f);
                        put(sw - 0.7f, sw + 0.7f, tp * 0.55f + 1.4f, tp * 0.55f + 3.6f, 0xd8d6d0, kPlastic, 0.6f);
                    }
                }
                const float len = A1 - A0;
                const uint32_t hp = hash2(idx, 313);
                static const uint32_t kPoster[] = {0xc24a3a, 0x3a6cb0, 0xe0b840, 0x4a9a5a, 0xe8e4d8};
                const int count = len > 260 ? 3 : len > 140 ? 2 : len > 70 ? 1 : 0;
                for (int k = 0; k < count; k++) {
                    const uint32_t hq = hash2(idx * 11 + k, 7);
                    if ((hq & 3) == 0) {
                        continue;
                    }
                    const float at = A0 + len * (k + 0.5f) / count + static_cast<float>((hq >> 4) & 15) - 7;
                    const float pw = 9 + static_cast<float>((hq >> 8) & 7), ph = 13 + static_cast<float>((hq >> 12) & 7);
                    const float pz = tp * 0.42f + static_cast<float>((hp >> (k * 3)) & 7);
                    put(at - pw / 2 - 0.8f, at + pw / 2 + 0.8f, pz - 0.8f, pz + ph + 0.8f, 0x2e2a26, kPlastic, 0.35f);   // frame
                    put(at - pw / 2, at + pw / 2, pz, pz + ph, kPoster[(hq >> 16) % 5], kPlastic, 0.55f);
                    put(at - pw / 2 + 2, at + pw / 2 - 2, pz + ph * 0.5f, pz + ph - 2, 0xf0ece0, kPlastic, 0.7f);
                }
            };
            if (game.wallMat[i] == WallMat::Plaster && outFace == 0 && !game.isWindowWall(idx)) {
                dress([&](float a0, float a1, float z0, float z1, uint32_t c, Mat mt, float grow) { seg(a0, a1, z0, z1, c, mt, grow); }, top);
            } else if (skin == 1 && !game.isWindowWall(idx)) {
                dress([&](float a0, float a1, float z0, float z1, uint32_t c, Mat mt, float grow) {
                    innerFace(outFace, a0, a1, z0, z1, c, mt, kSkin + grow);
                }, std::min(top, kH));
            }
            if (skin == 1) innerFace(outFace, A0, A1, 0, 5, 0x7a7870, kConcrete, kSkin + 0.7f);   // indoor skirting
        }
    }

    void appendContainer() const {
        using namespace w3d;
        static const uint32_t kContainers[] = {0xb43c2a, 0x2c5ea0, 0x3a8c4c, 0xd88c1e, 0x8c8c86};

        if ((tint & kTintSiteCabin) &&
            worldmodel::append(m, game.assetsDir + "/models/world/site_cabin.mdl", x0, y0, 0, x1, y1, top, false)) return;
        const uint32_t cc = pickColour(kContainers, 5, tint % 5);
        m.box(x0, y0, 0, x1, y1, top, cc, kCorrugated);
        m.box(x0 - 1, y0 - 1, top - 4, x1 + 1, y1 + 1, top + 0.5f, 0x3a3c40, kDiamond);
        m.box(x0 - 1, y0 - 1, 0, x1 + 1, y1 + 1, 4, 0x34363a, kPlastic);   // base rail
        // Corner castings and the door end's locking rods and handles.
        for (int c = 0; c < 4; c++) {
            const float px = (c & 1) ? x1 - 5 : x0 - 1, py = (c & 2) ? y1 - 5 : y0 - 1;
            m.box(px, py, 0, px + 6, py + 6, top, shade32(cc, 0.62f), kPlastic);
        }
        {
            const float endA = alongX ? x1 : y1;   // the door end
            for (int k = 0; k < 4; k++) {
                const float off = (alongX ? (y1 - y0) : (x1 - x0)) * (0.2f + 0.2f * k);
                const float rod = (alongX ? y0 : x0) + off;
                if (alongX) {
                    m.box(endA, rod - 0.8f, 6, endA + 1.2f, rod + 0.8f, top - 6, 0xaeb2b6, kPlastic);
                    m.box(endA, rod - 2.5f, top * 0.42f, endA + 2.2f, rod + 2.5f, top * 0.42f + 3, 0x7a7e84, kPlastic);
                } else {
                    m.box(rod - 0.8f, endA, 6, rod + 0.8f, endA + 1.2f, top - 6, 0xaeb2b6, kPlastic);
                    m.box(rod - 2.5f, endA, top * 0.42f, rod + 2.5f, endA + 2.2f, top * 0.42f + 3, 0x7a7e84, kPlastic);
                }
            }
        }
    }

    void appendCrate() const {
        using namespace w3d;
        if (scanned((idx & 3) == 0 ? "plastic_crate_01" :
                    (idx & 1) ? "wooden_crate_01" : "wooden_crate_02",
                    x0, y0, 0, x1, y1, top)) return;
        m.box(x0, y0, 0, x1, y1, top, 0xb57d45, kPlanks);
        m.box(x0 - 1, y0 - 1, 0, x1 + 1, y1 + 1, 6, 0x7c5430, kPlanks);
        m.box(x0 - 1, y0 - 1, top - 6, x1 + 1, y1 + 1, top + 0.5f, 0x7c5430, kPlanks);
        // Corner posts and a middle batten on each face, so it reads as a nailed frame.
        for (int c = 0; c < 4; c++) {
            const float px = (c & 1) ? x1 - 3 : x0 - 1, py = (c & 2) ? y1 - 3 : y0 - 1;
            m.box(px, py, 6, px + 4, py + 4, top - 6, 0x7c5430, kPlanks);
        }
        m.box(x0 - 0.8f, y0 - 0.8f, top * 0.5f - 2, x1 + 0.8f, y1 + 0.8f, top * 0.5f + 2, 0x8e623a, kPlanks);
    }

    void appendCar() const {
        using namespace w3d;
        static const uint32_t kCars[] = {0xc0262a, 0x2a56a8, 0xe8e8e4, 0x2c2e34, 0xd8b030};

        MeshData car;
        const bool wreck = i < game.wallHp.size() && game.wallHp[i] < 0;
        if (tint & kTintTruck) {
            if (!wreck && worldmodel::append(m, game.assetsDir + "/models/world/" +
                std::string(alongX ? "cargo_truck.mdl" : "cargo_truck_y.mdl"), x0, y0, 0, x1, y1, top, false)) return;
            truckBody(car, alongX ? x1 - x0 : y1 - y0, alongX ? y1 - y0 : x1 - x0, top);
        } else {
            carBody(car, alongX ? x1 - x0 : y1 - y0, alongX ? y1 - y0 : x1 - x0, top,
                    wreck ? 0x1c1b1a : pickColour(kCars, 5, (tint & 7) % 5),
                    (tint & kTintCarGlassOut) != 0);
        }
        placeMesh(m, car, cxw, cyw, alongX ? 0.0f : 1.5707963f);
    }

    void appendSandbag() const {
        using namespace w3d;
        // Courses of rounded bags laid in a running bond over a core box.
        const float thick = alongX ? y1 - y0 : x1 - x0;
        m.box(x0 + 1, y0 + 1, 0, x1 - 1, y1 - 1, top, 0xa89462, kFabric);
        const int courses = std::max(1, static_cast<int>(top / 9.0f));
        const float ch = top / courses, bagL = 22;
        for (int c = 0; c < courses; c++) {
            const float start = A0 - ((c & 1) ? bagL * 0.5f : 0.0f);
            for (float a = start; a < A1; a += bagL) {
                const float a0 = std::max(a, A0), a1 = std::min(a + bagL, A1);
                if (a1 - a0 < 3) {
                    continue;
                }
                const uint32_t hb = hash2(static_cast<int>(a) + c * 17, idx);
                const float sh = 0.92f + 0.14f * ((hb & 7) / 7.0f);
                const float am = (a0 + a1) * 0.5f, rl = (a1 - a0) * 0.5f;
                const float cz = (c + 0.5f) * ch;
                if (alongX) {
                    m.ellipsoid(am, cyw, cz, rl, thick * 0.5f + 0.6f, ch * 0.62f, 8, 5, shade32(0xb39c6c, sh), kFabric);
                } else {
                    m.ellipsoid(cxw, am, cz, thick * 0.5f + 0.6f, rl, ch * 0.62f, 8, 5, shade32(0xb39c6c, sh), kFabric);
                }
            }
        }
        if (tint >= 1 && tint <= 4) {
            // The front wall of a machine-gun nest (Game::buildNests): a gun on a low tripod on top, its barrel
            // pointing out (tint - 1: 0 east, 1 south, 2 west, 3 north).
            const int dir = tint - 1;
            const float fx = dir == 0 ? 1.0f : dir == 2 ? -1.0f : 0.0f, fy = dir == 1 ? 1.0f : dir == 3 ? -1.0f : 0.0f;
            auto at = [&](float u0, float u1, float v0, float v1, float z0, float z1, uint32_t rgb) {
                const float ax = cxw + fx * u0 - fy * v0, ay = cyw + fy * u0 + fx * v0;
                const float bx = cxw + fx * u1 - fy * v1, by = cyw + fy * u1 + fx * v1;
                m.box(std::min(ax, bx), std::min(ay, by), z0, std::max(ax, bx), std::max(ay, by), z1, rgb, kPlastic);
            };
            const uint32_t steel = 0x222326, olive = 0x4a5234;
            at(-6, 6, -5, -4, top, top + 7, steel);                    // tripod legs
            at(-6, 6, 4, 5, top, top + 7, steel);
            at(-14, 10, -3, 3, top + 7, top + 13, steel);              // receiver
            at(-12, -2, -10, -3, top + 4, top + 11, olive);            // ammo box
            at(10, 38, -1.2f, 1.2f, top + 9, top + 11.4f, steel);      // barrel
            at(-22, -14, -2, 2, top + 6, top + 11, steel);             // stock
        }
    }

    // A filing cabinet against a wall (kTintCabinet): a steel box with three drawer fronts on the side facing the
    // room, the one with no wall right behind it.
    void appendCabinet() const {
        using namespace w3d;
        // Which way it faces: away from the full-height wall it backs onto.
        int back = -1;
        const IRect probes[4] = {{r.x, r.y - 4, r.width, 3}, {r.x + r.width + 1, r.y, 3, r.height},
                                 {r.x, r.y + r.height + 1, r.width, 3}, {r.x - 4, r.y, 3, r.height}};
        for (size_t w = 0; w < game.walls.size() && back < 0; w++) {
            if (w == i || game.wallHeight[w] < 0.99f) continue;
            for (int k = 0; k < 4; k++) {
                if (game.walls[w].intersects(probes[k])) {
                    back = k;
                    break;
                }
            }
        }
        const int front = back < 0 ? 2 : (back + 2) & 3;
        m.box(x0, y0, 0, x1, y1, top - 1, 0x7c8086, kPlastic);
        m.box(x0 - 0.5f, y0 - 0.5f, top - 1, x1 + 0.5f, y1 + 0.5f, top, 0x8a8e94, kPlastic);   // top lip
        for (int d = 0; d < 3; d++) {
            const float dz0 = 3 + d * (top - 5) / 3.0f, dz1 = dz0 + (top - 5) / 3.0f - 1.5f, hz = dz1 - 4;
            switch (front) {
                case 0:
                    m.box(x0 + 2, y0 - 0.8f, dz0, x1 - 2, y0, dz1, 0x8e9298, kPlastic);
                    m.box(cxw - 4, y0 - 1.8f, hz - 0.7f, cxw + 4, y0 - 0.8f, hz + 0.7f, 0xc8cacc, kPlastic);
                    break;
                case 1:
                    m.box(x1, y0 + 2, dz0, x1 + 0.8f, y1 - 2, dz1, 0x8e9298, kPlastic);
                    m.box(x1 + 0.8f, cyw - 4, hz - 0.7f, x1 + 1.8f, cyw + 4, hz + 0.7f, 0xc8cacc, kPlastic);
                    break;
                case 2:
                    m.box(x0 + 2, y1, dz0, x1 - 2, y1 + 0.8f, dz1, 0x8e9298, kPlastic);
                    m.box(cxw - 4, y1 + 0.8f, hz - 0.7f, cxw + 4, y1 + 1.8f, hz + 0.7f, 0xc8cacc, kPlastic);
                    break;
                default:
                    m.box(x0 - 0.8f, y0 + 2, dz0, x0, y1 - 2, dz1, 0x8e9298, kPlastic);
                    m.box(x0 - 1.8f, cyw - 4, hz - 0.7f, x0 - 0.8f, cyw + 4, hz + 0.7f, 0xc8cacc, kPlastic);
                    break;
            }
        }
    }

    void appendDesk() const {
        using namespace w3d;
        if (tint & kTintCabinet) {
            appendCabinet();
            return;
        }
        if (scanned((idx & 3) == 0 ? "woodentable_01" :
                    (idx & 3) == 1 ? "schooldesk_01" : "metal_office_desk",
                    x0, y0, 0, x1, y1, top)) return;
        const float legs = 4;
        m.box(x0, y0, top - 5, x1, y1, top, 0xa57b4f, kPlanks, 0, false);
        m.box(x0 - 0.5f, y0 - 0.5f, top - 1.2f, x1 + 0.5f, y1 + 0.5f, top, 0xb88c5c, kPlanks, 0, false);   // edge band
        m.box(x0 + 2, y0 + 2, 0, x0 + 2 + legs, y0 + 2 + legs, top - 5, 0x3c3c40, kPlastic);
        m.box(x1 - 2 - legs, y0 + 2, 0, x1 - 2, y0 + 2 + legs, top - 5, 0x3c3c40, kPlastic);
        m.box(x0 + 2, y1 - 2 - legs, 0, x0 + 2 + legs, y1 - 2, top - 5, 0x3c3c40, kPlastic);
        m.box(x1 - 2 - legs, y1 - 2 - legs, 0, x1 - 2, y1 - 2, top - 5, 0x3c3c40, kPlastic);
        if (alongX) {
            m.box(x1 - (x1 - x0) * 0.3f, y0 + 4, 0, x1 - 4, y1 - 4, top - 5, 0x55565a, kPlastic);
        } else {
            m.box(x0 + 4, y1 - (y1 - y0) * 0.3f, 0, x1 - 4, y1 - 4, top - 5, 0x55565a, kPlastic);
        }
        // Drawer fronts with handles on the pedestal.
        {
            const float pLen = (alongX ? x1 - x0 : y1 - y0) * 0.3f;
            const float pa0 = (alongX ? x1 : y1) - pLen, pa1 = (alongX ? x1 : y1) - 4;
            for (int d = 0; d < 3; d++) {
                const float dz0 = 3 + d * (top - 11) / 3.0f, dz1 = dz0 + (top - 11) / 3.0f - 1.2f;
                const float hm = (pa0 + pa1) * 0.5f, hz = (dz0 + dz1) * 0.5f;
                if (alongX) {
                    m.box(pa0 + 2, y0 + 3.2f, dz0, pa1 - 2, y0 + 4.4f, dz1, 0x6a6c70, kPlastic);
                    m.box(hm - 3, y0 + 2.4f, hz - 0.6f, hm + 3, y0 + 3.4f, hz + 0.6f, 0xc4c6ca, kPlastic);
                } else {
                    m.box(x0 + 3.2f, pa0 + 2, dz0, x0 + 4.4f, pa1 - 2, dz1, 0x6a6c70, kPlastic);
                    m.box(x0 + 2.4f, hm - 3, hz - 0.6f, x0 + 3.4f, hm + 3, hz + 0.6f, 0xc4c6ca, kPlastic);
                }
            }
        }
        // Things on the desk: a monitor on a foot, a keyboard, a paper stack and a mug (varies by desk).
        {
            const uint32_t hb = hash2(idx, 77);
            const float u0 = alongX ? x0 : y0, u1 = alongX ? x1 : y1, w0 = alongX ? y0 : x0, w1 = alongX ? y1 : x1;
            const float um = u0 + (u1 - u0) * (0.25f + 0.2f * ((hb & 3) / 3.0f)), wm = (w0 + w1) * 0.5f;
            auto on = [&](float ua0, float wa0, float za0, float ua1, float wa1, float za1, uint32_t c, Mat mt) {
                if (alongX) {
                    m.box(ua0, wa0, za0, ua1, wa1, za1, c, mt, 0, false);
                } else {
                    m.box(wa0, ua0, za0, wa1, ua1, za1, c, mt, 0, false);
                }
            };
            if (w1 - w0 > 30 && (hb & 12) != 12) {
                on(um - 1.5f, wm - 3, top, um + 1.5f, wm + 3, top + 1.2f, 0x2a2b2e, kPlastic);   // foot
                on(um - 0.8f, wm - 0.8f, top + 1, um + 0.8f, wm + 0.8f, top + 5, 0x2a2b2e, kPlastic);   // neck
                on(um - 1, wm - 8, top + 4, um + 1, wm + 8, top + 14, 0x1a1c20, kPlastic);   // screen
                on(um - 1.2f, wm - 8.8f, top + 3.4f, um - 0.9f, wm + 8.8f, top + 14.6f, 0x2e3036, kPlastic);   // bezel
                on(um + 6, wm - 6, top, um + 11, wm + 6, top + 0.9f, 0x3a3c40, kPlastic);   // keyboard
            }
            if ((hb & 48) != 0 && u1 - u0 > 50) {
                const float pu = u0 + (u1 - u0) * 0.78f;
                on(pu, wm - 3, top, pu + 5, wm + 3, top + 1.4f, 0xe8e6de, kPlastic);   // paper
                on(pu + 8, wm + 3, top, pu + 11, wm + 6, top + 4, 0xc23a30, kPlastic);   // mug
            }
        }
    }

    void appendPlanter() const {
        using namespace w3d;
        if (scanned((idx & 1) ? "planter_box_01" : "planter_box_02",
                    x0, y0, 0, x1, y1, top * 0.8f)) {
            // The scan provides the container; keep foliage above its collision height.
            const float rr = std::min(x1 - x0, y1 - y0) * 0.32f;
            for (float a = A0 + 12; a < A1 - 8; a += 24) {
                if (alongX) m.ellipsoid(a, cyw, top * 0.95f, rr, rr, top * 0.25f, 8, 5, 0x4f8f3a, kLeaves);
                else m.ellipsoid(cxw, a, top * 0.95f, rr, rr, top * 0.25f, 8, 5, 0x4f8f3a, kLeaves);
            }
            return;
        }
        m.box(x0, y0, 0, x1, y1, top * 0.8f, 0xb0a99c, kConcrete);
        m.box(x0 - 1, y0 - 1, top * 0.74f, x1 + 1, y1 + 1, top * 0.8f, 0xc6c0b4, kConcrete);   // coping
        m.box(x0 + 3, y0 + 3, top * 0.8f, x1 - 3, y1 - 3, top * 0.84f, 0x4a3a2a, kGravel);   // soil
        // A bank of rounded foliage, a few lumps of different size.
        {
            const float wlen = A1 - A0, thick = alongX ? y1 - y0 : x1 - x0;
            const int lumps = std::max(1, static_cast<int>(wlen / 24));
            for (int k = 0; k < lumps; k++) {
                const uint32_t hb = hash2(idx * 5 + k, 91);
                const float ac = A0 + wlen * (k + 0.5f) / lumps;
                const float rr = thick * (0.36f + 0.12f * ((hb & 7) / 7.0f)), hh = top * (0.28f + 0.14f * (((hb >> 3) & 7) / 7.0f));
                const uint32_t leaf = ((hb >> 6) & 1) ? 0x4f8f3a : 0x5f9f44;
                if (alongX) {
                    m.ellipsoid(ac, cyw, top * 0.84f + hh * 0.5f, rr * 1.15f, rr, hh, 8, 5, leaf, kLeaves);
                } else {
                    m.ellipsoid(cxw, ac, top * 0.84f + hh * 0.5f, rr, rr * 1.15f, hh, 8, 5, leaf, kLeaves);
                }
            }
        }
    }

    void appendBarrier() const {
        using namespace w3d;
        if (std::max(x1 - x0, y1 - y0) < 180 && top < 70 &&
            scanned("concrete_road_barrier", x0, y0, 0, x1, y1, top)) return;
        // Sloped faces: a foot, a haunch and a narrower top (inset across the barrier's thin side).
        const float t = alongX ? y1 - y0 : x1 - x0, sh = t * 0.18f, tp = t * 0.3f;
        m.box(x0, y0, 0, x1, y1, top * 0.18f, 0xc2beb4, kConcrete);
        const float lo = top * 0.18f, mid = top * 0.55f;
        auto slope = [&](float zA, float zB, float inA, float inB) {
            const float ax = alongX ? 0 : 1, ay = alongX ? 1 : 0;
            const float c[8][3] = {{x0 + ax * inA, y0 + ay * inA, zA}, {x1 - ax * inA, y0 + ay * inA, zA},
                                   {x1 - ax * inA, y1 - ay * inA, zA}, {x0 + ax * inA, y1 - ay * inA, zA},
                                   {x0 + ax * inB, y0 + ay * inB, zB}, {x1 - ax * inB, y0 + ay * inB, zB},
                                   {x1 - ax * inB, y1 - ay * inB, zB}, {x0 + ax * inB, y1 - ay * inB, zB}};
            hexa(m, c, 0xc2beb4, kConcrete);
        };
        slope(lo, mid, 0, sh);
        slope(mid, top, sh, tp);
        m.box(x0 + (alongX ? 0 : sh * 0.8f), y0 + (alongX ? sh * 0.8f : 0), top * 0.42f, x1 - (alongX ? 0 : sh * 0.8f),
              y1 - (alongX ? sh * 0.8f : 0), top * 0.52f, 0xe2a62a, kPlastic);   // hazard stripe
    }

    void appendLamp() const {
        using namespace w3d;
        const bool on = game.envLook.lampsOn && !(game.wallLight[i] >= 0 && game.lights[static_cast<size_t>(game.wallLight[i])].broken);
        if (tint & 1) {
            // A floodlight mast: a thicker pole on a footing, a cross arm with two square lamp heads.
            m.box(cxw - 9, cyw - 9, 0, cxw + 9, cyw + 9, 6, 0x9a968c, kConcrete);
            m.cylinder(cxw, cyw, 6, top, 5.0f, 12, 0x5a5c60, kPlastic);
            m.box(cxw - 22, cyw - 3, top - 3, cxw + 22, cyw + 3, top + 1, 0x4a4c50, kPlastic);
            for (float sx : {-14.0f, 14.0f}) {
                m.box(cxw + sx - 8, cyw - 8, top + 1, cxw + sx + 8, cyw + 8, top + 13, 0x34363a, kPlastic);
                m.box(cxw + sx - 6.5f, cyw - 6.5f, top + 0.4f, cxw + sx + 6.5f, cyw + 6.5f, top + 1.2f,
                      on ? 0xf4f6ff : 0xd8d8cc, kPlastic, on ? 1.0f : 0.0f, false);
            }
            return;
        }
        if (scanned("street_lamp_01", x0, y0, 0, x1, y1, top)) {
            if (on) m.box(cxw - 8, cyw - 8, top - 4, cxw + 8, cyw + 8, top + 2,
                          0xffe6a8, kPlastic, 0.8f);
            return;
        }
        m.cylinder(cxw, cyw, 0, top, 3.5f, 10, 0x46484e, kPlastic);
        m.box(cxw - 10, cyw - 10, top - 2, cxw + 10, cyw + 10, top + 4, 0x3a3c42, kPlastic);
        m.box(cxw - 8, cyw - 8, top - 5, cxw + 8, cyw + 8, top - 2, on ? 0xffe6a8 : 0xd8d8cc, kPlastic, on ? 1.0f : 0.0f,
              false);
    }

    void appendBarrel() const {
        using namespace w3d;
        static const uint32_t kDrums[] = {0xc03a2e, 0x2c58a8, 0x3a8a4a, 0xd89a26, 0x7a7c80};

        if (scanned(materials::explosive(WallMat::Barrel, tint) ? "barrel_01" :
                    (idx & 1) ? "barrel_02" : "barrel_03",
                    x0, y0, 0, x1, y1, top)) return;
        const uint32_t c = pickColour(kDrums, 5, tint % 5);
        const float rad = std::min(x1 - x0, y1 - y0) * 0.48f;
        m.cylinder(cxw, cyw, 0, top, rad, 20, c, kPlastic);
        if (materials::explosive(WallMat::Barrel, tint)) {
            m.cylinder(cxw, cyw, top * 0.27f, top * 0.41f, rad + 0.4f, 20, 0xf0c430, kPlastic);
        }
        for (float hz : {0.16f, 0.5f, 0.84f}) {
            m.cylinder(cxw, cyw, top * hz - 1.5f, top * hz + 1.5f, rad + 0.8f, 20, 0x505258, kPlastic);
        }
        // Rolled rims at both ends, a lid with two bungs.
        m.frustum(cxw, cyw, top - 1.5f, top + 1.2f, rad + 0.9f, rad + 0.3f, 20, 0x5c5e64, kPlastic);
        m.frustum(cxw, cyw, 0.3f, 2.0f, rad + 0.9f, rad + 0.9f, 20, 0x5c5e64, kPlastic);
        m.cylinder(cxw - rad * 0.4f, cyw, top + 0.2f, top + 1.6f, rad * 0.14f, 8, 0x2a2b2e, kPlastic);
        m.cylinder(cxw + rad * 0.3f, cyw + rad * 0.2f, top + 0.2f, top + 1.4f, rad * 0.1f, 8, 0x2a2b2e, kPlastic);
    }

    void appendDumpster() const {
        using namespace w3d;
        const uint32_t c = (tint & 1) ? 0x2e5288 : 0x2f6e40;
        m.box(x0, y0, 6, x1, y1, top - 5, c, kCorrugated);
        m.box(x0 + 3, y0 + 3, 2, x1 - 3, y1 - 3, 6.5f, 0x1e2022, kPlastic);   // chassis
        m.box(x0 - 2, y0 - 2, top - 5, x1 + 2, y1 + 2, top - 1, 0x222426, kPlastic);   // lid rim
        m.box(x0 - 1, y0 - 1, top - 1.2f, x1 + 1, y1 + 1, top, 0x2b2d30, kDiamond);
        // Fork pockets on the sides, wheels under the corners.
        for (float fa : {0.22f, 0.78f}) {
            const float at = A0 + (A1 - A0) * fa;
            seg(at - 4, at + 4, 8, 14, 0x161719, kPlastic, 0.8f);
        }
        for (int wv = 0; wv < 4; wv++) {
            const float wa = (wv & 1) ? A1 - 6 : A0 + 6, wc = (wv & 2) ? (alongX ? y1 : x1) - 2 : (alongX ? y0 : x0) + 2;
            if (alongX) {
                m.wheel(wa, wc, 3.2f, 3.2f, 1.4f, true, 10, 0x111214, kRubber);
            } else {
                m.wheel(wc, wa, 3.2f, 3.2f, 1.4f, false, 10, 0x111214, kRubber);
            }
        }
    }

    void appendHedge() const {
        using namespace w3d;
        const float wlen = A1 - A0, thick = alongX ? y1 - y0 : x1 - x0;
        if (tint == 1) {
            // Field scrub: a low dark mass rooted in the ground, woody stems rising out of it, a crown of
            // leaves on each stem and leaf cards breaking up the outline. (It used to be balls of leaves
            // with nothing under them: the bush hung in the air over its own shadow.)
            const float rx = (x1 - x0) * 0.5f, ry = (y1 - y0) * 0.5f;
            m.ellipsoid(cxw, cyw, top * 0.20f, rx * 0.72f, ry * 0.72f, top * 0.30f,
                        8, 4, 0x293b29, kLeaves);   // (its lower third is under the ground)
            for (int k = 0; k < 7; k++) {
                const uint32_t h = hash2(idx * 17 + k, 211);
                const float a = 6.2831853f * (k + ((h & 255) / 255.0f) * 0.5f) / 7.0f;
                const float d = 0.48f + (((h >> 8) & 255) / 255.0f) * 0.30f;
                const float x = cxw + std::cos(a) * rx * d;
                const float y = cyw + std::sin(a) * ry * d;
                const float crown = 0.40f + (((h >> 16) & 255) / 255.0f) * 0.27f;
                const uint32_t leaf = (h & 1) ? 0x3b5432 : ((h & 2) ? 0x52623b : 0x455c36);
                const float crx = rx * (0.37f + 0.12f * d), cry = ry * (0.37f + 0.12f * d);
                const float crz = top * (0.16f + 0.08f * d);
                // The stem: out of the ground near the middle, leaning out to its crown.
                const float p0[3] = {cxw + std::cos(a) * rx * 0.12f, cyw + std::sin(a) * ry * 0.12f, 0};
                const float p1[3] = {x, y, top * crown};
                if ((k & 1) == 0) {   // (every other crown: the rest are hidden behind the leaves anyway)
                    m.limb(p0, p1, std::max(0.9f, rx * 0.035f), std::max(0.4f, rx * 0.015f), 3, 0x6a5a48, kBark);
                }
                m.ellipsoid(x, y, top * crown, crx, cry, crz, 7, 4, leaf, kLeaves);
                // Leaf cards standing out of the crown: a ragged edge instead of a smooth ball.
                for (int c = 0; c < 1; c++) {   // (one a crown: the world mesh has a triangle budget)
                    const uint32_t hc = hash2(idx * 29 + k * 5 + c, 61);
                    const float ca = a + (((hc & 255) / 255.0f) - 0.5f) * 1.2f;   // on the crown's outer side
                    const float lift = (((hc >> 8) & 255) / 255.0f - 0.3f) * crz;
                    const float s = std::max(4.0f, crx * 0.55f);
                    const float cc[3] = {x + std::cos(ca) * crx * 0.85f, y + std::sin(ca) * cry * 0.85f,
                                         top * crown + lift};
                    const float u[3] = {-std::sin(ca) * s, std::cos(ca) * s, 0};
                    const float v[3] = {std::cos(ca) * s * 0.35f, std::sin(ca) * s * 0.35f, s * 0.9f};
                    m.card(cc, u, v, leaf);
                }
            }
            return;
        }
        m.box(x0, y0, 0, x1, y1, top * 0.28f, 0x2b4929, kLeaves);   // shaded interior, hidden by rounded foliage
        // Its outside: leaf cards all over the sides and top, so the edge is leaves, not a box.
        {
            const int n = std::max(2, static_cast<int>(wlen / 9));
            // Its two ends too (the bare core would show there).
            for (int e = 0; e < 2; e++) {
                const float ea = e == 0 ? A0 - 1.5f : A1 + 1.5f;
                for (int row = 0; row < 3; row++) {
                    const float z = top * (0.14f + 0.27f * row);
                    const float c[3] = {alongX ? ea : cxw, alongX ? cyw : ea, z};
                    const float u[3] = {alongX ? 0 : thick * 0.6f, alongX ? thick * 0.6f : 0, 0};
                    const float v[3] = {0, 0, 8.0f};
                    m.card(c, u, v, 0x3d6535);
                }
            }
            for (int k = 0; k < n; k++) {
                const float ac = A0 + wlen * (k + 0.5f) / n;
                for (int side = -1; side <= 1; side += 2) {
                    for (int row = 0; row < 3; row++) {
                        const uint32_t hb = hash2(idx * 7 + k * 5 + row, 41 + side);
                        const float off = thick * 0.5f + 1.5f + ((hb & 15) / 15.0f) * 2.5f;
                        const float z = top * (0.14f + 0.27f * row) + ((hb >> 4) & 15) * 0.6f;
                        const float s = 7.5f + ((hb >> 8) & 7) * 0.6f;
                        const float tilt = (((hb >> 12) & 15) / 15.0f - 0.5f) * 0.7f;
                        const float c[3] = {alongX ? ac : cxw + side * off, alongX ? cyw + side * off : ac, z};
                        const float u[3] = {alongX ? s : 0, alongX ? 0 : s, 0};
                        const float v[3] = {alongX ? 0 : side * std::sin(tilt) * s, alongX ? side * std::sin(tilt) * s : 0,
                                            std::cos(tilt) * s};
                        m.card(c, u, v, ((hb >> 16) & 1) ? 0x4a7040 : 0x3d6535);
                    }
                }
                const uint32_t ht = hash2(idx * 11 + k, 77);
                const float c[3] = {alongX ? ac : cxw, alongX ? cyw : ac, top * 0.86f + (ht & 7) * 0.6f};
                const float u[3] = {alongX ? 7.0f : thick * 0.7f, alongX ? thick * 0.7f : 7.0f, 0};
                const float v[3] = {0, 0, 5.0f};
                m.card(c, u, v, 0x4b7340);
                const float v2[3] = {alongX ? 0 : 3.0f, alongX ? 3.0f : 0, 0};
                const float u2[3] = {alongX ? 8.0f : 0, alongX ? 0 : 8.0f, 0};
                m.card(c, u2, v2, 0x4b7340);
            }
        }
        const int lumps = std::max(1, static_cast<int>(wlen / 16));
        for (int k = 0; k < lumps; k++) {
            const uint32_t hb = hash2(idx * 3 + k, 123);
            const float ac = A0 + wlen * (k + 0.5f) / lumps;
            const float rr = thick * 0.72f, hh = top * (0.46f + 0.06f * ((hb & 7) / 7.0f));
            const uint32_t leaf = ((hb >> 4) & 1) ? 0x4a7040 : 0x3d6535;
            if (alongX) {
                m.ellipsoid(ac, cyw, top * 0.53f, wlen / lumps * 0.68f, rr, hh, 8, 4, leaf, kLeaves);
            } else {
                m.ellipsoid(cxw, ac, top * 0.53f, rr, wlen / lumps * 0.68f, hh, 8, 4, leaf, kLeaves);
            }
        }
    }

    void appendCardboard() const {
        using namespace w3d;
        if (scanned("cardboard_box_01", x0, y0, 0, x1, y1, top)) return;
        m.box(x0, y0, 0, x1, y1, top, 0xc29a62, kPlastic);
        m.box(x0 - 0.3f, y0 - 0.3f, top * 0.5f - 2, x1 + 0.3f, y1 + 0.3f, top * 0.5f + 2, 0xd9c08a, kPlastic);   // packing tape
        seg(A0 - 0.3f, A1 + 0.3f, top - 0.1f, top + 0.4f, 0xe0c890, kPlastic, -(alongX ? (y1 - y0) : (x1 - x0)) * 0.4f);
    }

    void appendCooler() const {
        using namespace w3d;
        const float cr = std::min(x1 - x0, y1 - y0) * 0.36f;
        m.box(x0, y0, 0, x1, y1, top * 0.6f, 0xe6eaec, kPlastic);
        m.box(x0 + 1.5f, y0 + 1.5f, 0, x1 - 1.5f, y1 - 1.5f, 3, 0x9aa0a4, kPlastic);   // plinth
        m.box(cxw - 3, y0 - 0.5f, top * 0.34f, cxw + 3, y0 + 0.4f, top * 0.4f, 0x2a6ac8, kPlastic);   // cold tap
        m.box(cxw + 5, y0 - 0.5f, top * 0.34f, cxw + 11, y0 + 0.4f, top * 0.4f, 0xc83a2a, kPlastic);   // hot tap
        m.frustum(cxw, cyw, top * 0.6f, top * 0.64f, cr * 1.05f, cr * 1.05f, 16, 0xcfd4d8, kPlastic);   // collar
        m.cylinder(cxw, cyw, top * 0.64f, top * 0.86f, cr, 16, 0x6aa6e0, kGlass);
        m.ellipsoid(cxw, cyw, top * 0.86f, cr, cr, top * 0.1f, 14, 4, 0x6aa6e0, kGlass);   // rounded bottle shoulder
    }

    void appendWater() const {
        using namespace w3d;
        m.box(x0, y0, 0, x1, y1, std::max(2.0f, top), 0x3a7aa4, kWater);
    }

    void appendRock() const {
        using namespace w3d;
        if (game.isSlope(i)) {
            // A hill (#188): one smooth mound over its foot, from the foot ring; the inner rings draw nothing.
            if (game.hillBase(i)) {
                const int n = bal::HILL_GRID;
                std::vector<float> z = game.hillField(i, n);
                for (float& h : z) {
                    h *= kH;
                }
                m.heightfield(x0, y0, x1, y1, n, n, z.data(), 0x8c7a5e, kRockSoil);
            }
            return;
        }
        if (hgt >= 1.4f && top > 130 && std::max(x1 - x0, y1 - y0) > 250) {
            // The map's solid outer wall stays authoritative for collision. Its
            // visible cliff face uses a photographed, irregular rock mesh.
            const char* mountain = r.y == 0 ? "mountainside_n" :
                                   r.y + r.height == game.mapH ? "mountainside_s" :
                                   r.x == 0 ? "mountainside_w" :
                                   r.x + r.width == game.mapW ? "mountainside_e" : nullptr;
            if (mountain && worldmodel::append(m, game.assetsDir + "/models/world/" + mountain + ".mdl",
                                   x0, y0, 0, x1, y1, top, true)) return;
            // The perimeter collision is a continuous wall; render its long face as
            // overlapping crags with unequal peaks so the skyline is not a row of slabs.
            const bool xLong = x1 - x0 > y1 - y0;
            const float length = xLong ? x1 - x0 : y1 - y0;
            const int pieces = std::max(3, static_cast<int>(length / 125.0f));
            for (int k = 0; k < pieces; ++k) {
                const uint32_t h = hash2(idx * 41 + k, 127);
                const float a = static_cast<float>(k) / pieces;
                const float b = static_cast<float>(k + 1) / pieces;
                const float peak = top * (0.73f + ((h >> 8) & 255) / 255.0f * 0.44f);
                const uint32_t stone = (h & 1) ? 0xa5a39c : 0x979791;
                if (xLong) {
                    m.rock(x0 + length * a - 12, y0, 0, x0 + length * b + 12,
                           y1, peak, stone, kRockSoil, h, false);
                } else {
                    m.rock(x0, y0 + length * a - 12, 0, x1,
                           y0 + length * b + 12, peak, stone, kRockSoil, h, false);
                }
            }
            return;
        }
        if (tint == 7 && std::max(x1 - x0, y1 - y0) > 160 &&
            std::min(x1 - x0, y1 - y0) < 80) {
            // Earth banks are broken ridges, not one long tapered slab.
            const bool xLong = x1 - x0 > y1 - y0;
            const float length = xLong ? x1 - x0 : y1 - y0;
            const int pieces = std::max(3, static_cast<int>(length / 65.0f));
            for (int k = 0; k < pieces; k++) {
                const uint32_t h = hash2(idx * 23 + k, 67);
                const float a = static_cast<float>(k) / pieces;
                const float b = static_cast<float>(k + 1) / pieces;
                const float inset = 0.06f + ((h & 15) / 15.0f) * 0.06f;
                const float z = top * (0.73f + ((h >> 4) & 15) / 15.0f * 0.27f);
                if (xLong) {
                    m.rock(x0 + length * a - 4, y0 + (y1 - y0) * inset, 0,
                           x0 + length * b + 4, y1 - (y1 - y0) * inset, z,
                           (h & 1) ? 0x8f785c : 0xa48a66, kRockSoil, h, false);
                } else {
                    m.rock(x0 + (x1 - x0) * inset, y0 + length * a - 4, 0,
                           x1 - (x1 - x0) * inset, y0 + length * b + 4, z,
                           (h & 1) ? 0x8f785c : 0xa48a66, kRockSoil, h, false);
                }
            }
            return;
        }
        if ((tint & 7) < 6 && hgt >= 0.2f && top < 90 &&
            std::max(x1 - x0, y1 - y0) < 160) {
            const char* model = (idx & 3) == 0 ? "boulder_01" : (idx & 3) == 1 ? "rock_07" :
                                (idx & 3) == 2 ? "namaqualand_boulder_03" : "rock_moss_set_01";
            if (scanned(model, x0, y0, 0, x1, y1, top)) return;
        }
        // Collision stays rectangular; the visible mass has fractured sides and an uneven crown.
        // Walkable ledges retain a flat top at the collision height.
        static const uint32_t kStone[6] = {0xbab2a2, 0xa8a090, 0xc6bca8, 0x9a9488, 0xb4a68c, 0xccc4b4};
        const uint32_t h = hash2(idx, 77);
        const uint8_t tn = tint & 7;
        const uint32_t rgb = tn == 7 ? 0x9a7c54 : tn == 6 ? 0xbcb09a : kStone[tn % 6];
        m.rock(x0, y0, 0, x1, y1, top, rgb, kRockSoil, h, tn >= 6 || hgt < 0.7f);
    }

    void appendTree() const {
        using namespace w3d;
        if (tint & 4) {
            // Outdoor pines: a tapered trunk and staggered, drooping whorls of dark needles.
            const float r = (x1 - x0) * 0.5f;
            const uint32_t bark = 0x625b4e;
            m.frustum(cxw, cyw, 0, top * 0.08f, r * 1.18f, r * 0.82f, 10, bark, kBark);
            m.frustum(cxw, cyw, top * 0.07f, top, r * 0.82f, r * 0.12f, 10, bark, kBark);
            for (int tier = 0; tier < 10; tier++) {
                const float height = top * (0.24f + tier * 0.075f);
                const float reach = top * (0.23f - tier * 0.019f);
                for (int branch = 0; branch < 5; branch++) {
                    const uint32_t b = hash2(idx * 37 + tier * 5 + branch, 149);
                    const float angle = 6.2831853f * (branch + (tier & 1) * 0.5f + (b & 31) * 0.006f) / 5.0f;
                    const float len = reach * (0.72f + ((b >> 6) & 31) / 100.0f);
                    const float ex = cxw + std::cos(angle) * len * 0.80f, ey = cyw + std::sin(angle) * len * 0.80f;
                    const float ez = height - top * (0.025f + ((b >> 12) & 15) / 700.0f);
                    const float start[3] = {cxw, cyw, height}, end[3] = {ex, ey, ez};
                    m.limb(start, end, std::max(1.5f, r * 0.15f), 0.7f, 5, bark, kBark);
                    const uint32_t leaf = (b & 1) ? 0x2e4835 : 0x3b5138;
                    const float c[3] = {cxw + std::cos(angle) * len * 0.60f,
                                        cyw + std::sin(angle) * len * 0.60f, ez + top * 0.023f};
                    const float u[3] = {std::cos(angle) * len * 0.43f,
                                        std::sin(angle) * len * 0.43f, 0};
                    const float v[3] = {0, 0, top * (0.043f + 0.012f * (b & 3))};
                    m.card(c, u, v, leaf);
                    const float cross[3] = {-std::sin(angle) * len * 0.22f,
                                            std::cos(angle) * len * 0.22f, 0};
                    m.card(c, cross, v, leaf);
                }
            }
            return;
        }
        if (scanned(idx % 3 == 0 ? "jacaranda_tree" : idx % 3 == 1 ? "island_tree_02" :
                    "searsia_lucida",
                    cxw - top * 0.65f, cyw - top * 0.5f, 0,
                    cxw + top * 0.65f, cyw + top * 0.5f, top, idx % 3 == 2)) return;
        // A real tree: a bark trunk flaring at the roots and tapering as it rises (with a slight lean),
        // limbs reaching up and out, and a crown of leaf clusters at their ends, see-through and ragged at
        // the edge. Only the trunk blocks.
        const uint32_t h = hash2(idx, 91);
        auto fr = [h](int sh) { return ((h >> sh) & 255) / 255.0f; };
        const float r = (x1 - x0) * 0.5f;
        const uint32_t bark = 0x8a7a68;
        const float lean = (fr(0) - 0.5f) * r * 0.3f, leanY = (fr(8) - 0.5f) * r * 0.3f;   // (inside its square)
        const float trunkTop = top * (0.5f + 0.12f * fr(16));
        m.frustum(cxw, cyw, 0, top * 0.05f, r * 1.45f, r * 1.05f, 12, bark, kBark);   // root flare
        {
            const float p0[3] = {cxw, cyw, top * 0.04f}, p1[3] = {cxw + lean * 0.5f, cyw + leanY * 0.5f, trunkTop * 0.55f};
            const float p2[3] = {cxw + lean, cyw + leanY, trunkTop};
            m.limb(p0, p1, r * 1.05f, r * 0.85f, 12, bark, kBark);
            m.limb(p1, p2, r * 0.85f, r * 0.6f, 10, bark, kBark);
        }
        static const uint32_t kLeaf[4] = {0x334c31, 0x3c5335, 0x344932, 0x43583a};
        const uint32_t leaf = kLeaf[tint & 3];
        const float cr = r * (3.6f + fr(24) * 1.4f);   // the crown's radius (as before)
        const float crownZ = top * 0.7f;
        // A dark inner mass so the crown is never empty in the middle (smaller than the leaves round it).
        m.ellipsoid(cxw + lean, cyw + leanY, crownZ, cr * 0.55f, cr * 0.55f, top * 0.16f, 9, 5,
                    (leaf & 0xfcfcfc) >> 1, kLeaves);
        const int limbs = 5 + static_cast<int>(h % 3);
        for (int k = 0; k < limbs; k++) {
            const uint32_t hk = hash2(idx * 13 + k, 57);
            const float a = 6.2831853f * (k + ((hk & 255) / 255.0f) * 0.6f) / limbs;
            const float z0 = trunkTop * (0.62f + 0.38f * (((hk >> 8) & 255) / 255.0f));
            const float reach = cr * (0.65f + 0.3f * (((hk >> 16) & 255) / 255.0f));
            const float bx = cxw + lean * z0 / trunkTop, by = cyw + leanY * z0 / trunkTop;
            const float p0[3] = {bx, by, z0};
            const float p1[3] = {bx + std::cos(a) * reach, by + std::sin(a) * reach,
                                 z0 + top * (0.14f + 0.12f * (((hk >> 24) & 255) / 255.0f))};
            m.limb(p0, p1, r * 0.42f, r * 0.12f, 6, bark, kBark);
            leafCluster(m, p1[0], p1[1], p1[2], cr * 0.45f, cr * 0.32f, 9, idx * 31 + k * 101, leaf, cxw, cyw,
                        cr * 1.1f, 150.0f);
        }
        // The crown's top and middle.
        leafCluster(m, cxw + lean, cyw + leanY, crownZ + top * 0.14f, cr * 0.55f, cr * 0.34f, 12, idx * 97, leaf,
                    cxw, cyw, cr * 1.1f, 150.0f);
        leafCluster(m, cxw + lean, cyw + leanY, crownZ, cr * 0.75f, cr * 0.3f, 12, idx * 89 + 5, leaf, cxw, cyw,
                    cr * 1.1f, 150.0f);
    }

    bool appendWarehouseBays() const {
        // Repeated bays share a low-detail shelf model to limit geometry along a whole aisle.
        const float run = A1 - A0;
        const int bays = std::max(1, static_cast<int>(std::round(run / 155)));
        const std::string dir = game.assetsDir + "/models/world/";
        const std::string shelf = dir + "steel_frame_shelves_01.mdl";
        for (int bay = 0; bay < bays; ++bay) {
            const float a = A0 + run * bay / bays, b = A0 + run * (bay + 1) / bays;
            auto model = [&](const std::string& path, float start, float end, float inset, float z, float height) {
                return worldmodel::append(m, path, alongX ? start : x0 + inset, alongX ? y0 + inset : start, z,
                                          alongX ? end : x1 - inset, alongX ? y1 - inset : end, z + height, true);
            };
            if (!model(shelf, a, b, 0, 0, top)) return false;
            // Deck heights measured from the shelf model. Leave at least two levels open per bay.
            const uint32_t h = hash2(idx, bay);
            const char* cargo[] = {"cardboard_box_01.mdl", "plastic_crate_01.mdl", "wooden_crate_01.mdl"};
            for (int slot = 0; slot < 2; ++slot) {
                const int deck = slot * 2 + ((h >> slot) & 1);
                const float left = a + (b - a) * (0.10f + 0.32f * ((h >> (slot + 2)) & 1));
                model(dir + cargo[(h / (slot + 1)) % 3], left, left + (b - a) * 0.34f,
                      (alongX ? y1 - y0 : x1 - x0) * 0.12f, top * (0.05f + deck * 0.238f), top * 0.16f);
            }
        }
        return true;
    }

    void appendRack() const {
        using namespace w3d;
        if (std::max(x1 - x0, y1 - y0) < 200 &&
            scanned((idx & 3) == 0 ? "steel_frame_shelves_01" :
                    (idx & 1) ? "steel_frame_shelves_02" : "worn_metal_rack",
                    x0, y0, 0, x1, y1, top)) return;
        const bool warehouseRow = A1 - A0 >= 200 && game.zoneAt(cxw, cyw) == ZoneType::Warehouse;
        const float dx = cxw - static_cast<float>(game.player.x), dy = cyw - static_cast<float>(game.player.y);
        if (warehouseRow && dx * dx + dy * dy < 700 * 700 && appendWarehouseBays()) return;
        const float post = 6;
        const uint32_t postColor = warehouseRow ? 0x89674a : 0xd8781e;
        const uint32_t beamColor = warehouseRow ? 0x546372 : 0x2c56a6;
        for (int c = 0; c < 4; c++) {
            const float px = (c & 1) ? x1 - post : x0, py = (c & 2) ? y1 - post : y0;
            m.box(px, py, 0, px + post, py + post, top, postColor, kPlastic);
        }
        // Middle uprights every 170 units along.
        for (float a = A0 + 170; a < A1 - 40; a += 170) {
            seg(a, a + post, 0, top, postColor, kPlastic, 0);
        }
        const int levels = 4;
        for (int lv = 0; lv < levels; lv++) {
            const float z = lv * top / levels + 8;
            seg(A0, A1, z - 4, z, beamColor, kPlastic);
            seg(A0 + 2, A1 - 2, z, z + 1, 0x9a7a52, kPlanks, -1);
            // Cartons on the shelf.
            for (float a = A0 + 8; a < A1 - 50; a += 52) {
                const uint32_t hb = hash2(static_cast<int>(a), lv * 31 + idx);
                if ((hb & 3) == 0) {
                    continue;
                }
                const float bh = (top / levels - 14) * (0.55f + 0.4f * ((hb >> 4) & 7) / 7.0f);
                const float inset = 3 + static_cast<float>((hb >> 8) & 3);
                seg(a, a + 44, z + 1, z + 1 + bh, 0xbc9460, kPlastic, -inset);
                if (warehouseRow)
                    seg(a + 19, a + 25, z + 1, z + 1.3f + bh, 0xd9c08a, kPlastic, 0.3f - inset);
            }
        }
    }

    void append() const {
        appendPerimeter();
        switch (game.wallMat[i]) {
            case WallMat::Concrete:
            case WallMat::Brick:
            case WallMat::Plaster: appendFacade(); break;
            case WallMat::Container: appendContainer(); break;
            case WallMat::Crate: appendCrate(); break;
            case WallMat::Car: appendCar(); break;
            case WallMat::Sandbag: appendSandbag(); break;
            case WallMat::Desk: appendDesk(); break;
            case WallMat::Planter: appendPlanter(); break;
            case WallMat::Barrier: appendBarrier(); break;
            case WallMat::Lamp: appendLamp(); break;
            case WallMat::Barrel: appendBarrel(); break;
            case WallMat::Dumpster: appendDumpster(); break;
            case WallMat::Hedge: appendHedge(); break;
            case WallMat::Cardboard: appendCardboard(); break;
            case WallMat::Cooler: appendCooler(); break;
            case WallMat::Water: appendWater(); break;
            case WallMat::Rock: appendRock(); break;
            case WallMat::Tree: appendTree(); break;
            case WallMat::Rack: appendRack(); break;
        }
    }
};

void Game::appendWorldWall(w3d::MeshData& m, size_t i, int hiddenUpper) const {
    if (wallHeight[i] <= 0 || (wallTint[i] & kTintVoid)) return;
    const size_t first = m.v.size();
    WallMeshBuilder{*this, m, i, hiddenUpper}.append();
    const IRect& r = walls[i];
    const bool tread = (wallTint[i] & kTintStep) && std::any_of(stairs.begin(), stairs.end(), [&](const Stair& st) {
        return st.up && st.rect.contains(r.x + r.width/2, r.y + r.height/2);
    });
    if (isSlope(i) || tread)
        for (size_t j = first; j < m.v.size(); ++j) m.v[j].paintSurface = w3d::PaintSurface::Floor;
}

void Game::appendWorldOpenings(w3d::MeshData& m, int hiddenUpper) const {
    using namespace w3d;
    // Paint distant windows from the upstairs walls, including those spanning a ground-floor doorway.
    if (curLevel == 0 && levelKind == 0) {
        for (const UpperFacadeRow& facade : upperFacadeRows_) {
            if (facade.level == hiddenUpper || (otherDz > 0 && facade.level == otherLevel)) continue;
            const IRect& w = facade.wall;
            if (upperDrawnOver(w.x + w.width * 0.5, w.y + w.height * 0.5)) continue;
            const bool alongX = w.width >= w.height;
            auto strip = [&](float a, float b, float z0, float z1, float grow, uint32_t color, Mat mat, float glow = 0) {
                m.box(alongX ? a : w.x - grow, alongX ? w.y - grow : a, z0,
                      alongX ? b : w.x + w.width + grow, alongX ? w.y + w.height + grow : b, z1, color, mat, glow);
            };
            const float bottom = kH * (1 + windows::kLow), top = kH * (1 + windows::kHigh);
            for (int k = 0; k < facade.row.count; ++k) {
                if (!facade.row.has(k)) continue;
                const float a = facade.row.windowStart(k), b = a + windows::kWidth, mid = (a + b) / 2;
                const float glow = envLook.lampsOn && (hash2(k, w.x + w.y) & 1) ? 0.5f : 0;
                strip(a - 4, b + 4, bottom - 5, bottom, 4, 0xd6d0c4, kConcrete);
                strip(a + windows::kFrame, b - windows::kFrame, bottom, top, 1, glow ? 0xffd28a : 0x7d9ab4, kGlass, glow);
                strip(a, a + windows::kFrame, bottom, top, 1.5f, 0xece8e0, kPlastic);
                strip(b - windows::kFrame, b, bottom, top, 1.5f, 0xece8e0, kPlastic);
                strip(mid - 3, mid + 3, bottom, top, 1.5f, 0xece8e0, kPlastic);
            }
        }
    }
    // The gutter carried across a doorway or an opening in a building's facade: on the open-air face of the
    // neighbouring wall, under its coping, so the gutter does not stop either side of the gap.
    auto gutterAcross = [&](const IRect& gap, bool alongX, size_t wi) {
        const int face = outdoorFace(wi);
        const WallMeshBuilder wall{*this, m, wi, hiddenUpper};
        if (face == 0 || ((wall.tint & kTintStorey) && !wall.storey)) {
            return;
        }
        const IRect& w = walls[wi];
        const float top = wall.top;
        const float side = face > 0 ? 1.0f : -1.0f;
        const float f = static_cast<float>(alongX ? (face > 0 ? w.y + w.height : w.y) : (face > 0 ? w.x + w.width : w.x));
        const float a0 = static_cast<float>(alongX ? gap.x : gap.y), a1 = static_cast<float>(alongX ? gap.x + gap.width : gap.y + gap.height);
        auto bar = [&](float z0, float z1, float d0, float d1, uint32_t c) {
            const float e0 = std::min(f + side * d0, f + side * d1), e1 = std::max(f + side * d0, f + side * d1);
            if (alongX) {
                m.box(a0, e0, z0, a1, e1, z1, c, kPlastic);
            } else {
                m.box(e0, a0, z0, e1, a1, z1, c, kPlastic);
            }
        };
        bar(top - 10, top - 5, 0, 5, 0x55595e);
        bar(top - 7, top - 5, 5, 6, 0x6a6e72);
    };

    // ---- every doorway (the leaves move, see buildDynamicMesh): the wall over it in the neighbouring wall's own
    // material and colour, a stone lintel over it on a street face of brick or concrete, a threshold, and a casing
    // round the opening (two jambs and a head standing proud of both faces, lining the reveals).
    for (const Door& d : doors) {
        const IRect dr{static_cast<int>(d.x), static_cast<int>(d.y), static_cast<int>(d.w), static_cast<int>(d.h)};   // (closed)
        const bool alongX = d.w > d.h;
        const int cx = dr.x + dr.width / 2, cy = dr.y + dr.height / 2;
        const int probe[2][2] = {{alongX ? dr.x - 6 : cx, alongX ? cy : dr.y - 6},
                                 {alongX ? dr.x + dr.width + 6 : cx, alongX ? cy : dr.y + dr.height + 6}};
        int nb = -1;
        for (const auto& pr : probe) {
            const int wi = wallAt(pr[0], pr[1], 0.99);
            if (wi >= 0 && (wallMat[static_cast<size_t>(wi)] == WallMat::Brick || wallMat[static_cast<size_t>(wi)] == WallMat::Concrete
                            || wallMat[static_cast<size_t>(wi)] == WallMat::Plaster)) {
                nb = wi;
                break;
            }
        }
        const DoorwayLook look = doorwayLook(d.sealed, nb);
        const float x0 = static_cast<float>(d.x), y0 = static_cast<float>(d.y);
        const float x1 = static_cast<float>(d.x + d.w), y1 = static_cast<float>(d.y + d.h);
        m.box(x0, y0, kDoorH, x1, y1, kH, look.rgb, look.mat);
        // In an outside wall the panel over the door is plastered on the room side like the rest of that wall's
        // inside (its skin stops at the doorway), not left in the street's brick (#412).
        if (nb >= 0 && look.mat != kPlaster) {
            const int face = outdoorFace(static_cast<size_t>(nb));
            if (face != 0) {
                const float c0 = alongX ? y0 : x0, c1 = alongX ? y1 : x1;
                const float room = face > 0 ? c0 - 24 : c1 + 24;   // a point in the room beside the doorway
                const float ax = alongX ? (x0 + x1) * 0.5f : room, ay = alongX ? room : (y0 + y1) * 0.5f;
                if (zoneAt(ax, ay) != ZoneType::Warehouse && !outdoor(zoneAt(ax, ay))) {
                    const float s0 = face > 0 ? c0 - 0.3f : c1, s1 = face > 0 ? c0 : c1 + 0.3f;
                    if (alongX) m.box(x0, s0, kDoorH, x1, s1, kH, roomPaint(wallTint[static_cast<size_t>(nb)]), kPlaster);
                    else m.box(s0, y0, kDoorH, s1, y1, kH, roomPaint(wallTint[static_cast<size_t>(nb)]), kPlaster);
                }
            }
        }
        if (!d.sealed) {
            // (along, across) to world: a box spanning a0..a1 along the doorway, e0..e1 across it.
            auto put = [&](float a0, float a1, float e0, float e1, float z0, float z1, uint32_t c, Mat mt) {
                if (alongX) m.box(a0, e0, z0, a1, e1, z1, c, mt);
                else m.box(e0, a0, z0, e1, a1, z1, c, mt);
            };
            const float A0 = alongX ? x0 : y0, A1 = alongX ? x1 : y1, c0 = alongX ? y0 : x0, c1 = alongX ? y1 : x1;
            const float w = kDoorCasingW, p = kDoorCasingProud;
            put(A0 - w, A0 + 0.5f, c0 - p, c1 + p, 0, kDoorH + w, look.trim, look.trimMat);       // jambs
            put(A1 - 0.5f, A1 + w, c0 - p, c1 + p, 0, kDoorH + w, look.trim, look.trimMat);
            put(A0 - w, A1 + w, c0 - p, c1 + p, kDoorH - 0.5f, kDoorH + w, look.trim, look.trimMat);   // head
            put(A0 + 0.5f, A1 - 0.5f, c0 - p, c1 + p, 0, 0.6f, 0x8a8478, kConcrete);   // threshold
            const int face = nb >= 0 && look.mat != kPlaster ? outdoorFace(static_cast<size_t>(nb)) : 0;
            if (face != 0) {
                const float f = face > 0 ? c1 + p : c0 - p - 1.5f;
                put(A0 - w - 5, A1 + w + 5, f, f + 1.5f, kDoorH + w, kDoorH + w + 6,
                    look.mat == kBrick ? 0xb8b0a2 : 0xd6d0c4, kConcrete);   // lintel
            }
        }
        // In a two-storey facade the storey above the doorway is the neighbouring wall's.
        for (const auto& pr : probe) {
            const int wi = wallAt(pr[0], pr[1], 0.99);
            if (wi >= 0 && WallMeshBuilder{*this, m, static_cast<size_t>(wi), hiddenUpper}.storey) {
                Mat mat;
                uint32_t rgb;
                wallLook(static_cast<size_t>(wi), mat, rgb);
                m.box(x0, y0, kH, x1, y1, 2 * kH, rgb, mat);
                break;
            }
        }
        for (const auto& pr : probe) {
            const int wi = wallAt(pr[0], pr[1], 0.99);
            if (wi >= 0) {
                gutterAcross(dr, alongX, static_cast<size_t>(wi));
                break;
            }
        }
    }

    // ---- the wall over every doorless opening: without it the gap runs to the roof and the building looks
    // as if a piece of its wall were missing. The neighbouring wall is carried across (two storeys of it on a
    // two-storey facade).
    for (const IRect& r : arches) {
        const bool alongX = r.width > r.height;
        const int cx = r.x + r.width / 2, cy = r.y + r.height / 2;
        const int probe[2][2] = {{alongX ? r.x - 6 : cx, alongX ? cy : r.y - 6},
                                 {alongX ? r.x + r.width + 6 : cx, alongX ? cy : r.y + r.height + 6}};
        for (const auto& pr : probe) {
            const int wi = wallAt(pr[0], pr[1], 0.99);
            if (wi < 0) {
                continue;
            }
            Mat mat;
            uint32_t rgb;
            wallLook(static_cast<size_t>(wi), mat, rgb);
            const float top = WallMeshBuilder{*this, m, static_cast<size_t>(wi), hiddenUpper}.storey ? 2 * kH : kH;
            m.box(static_cast<float>(r.x), static_cast<float>(r.y), kH * 0.78f, static_cast<float>(r.x + r.width),
                  static_cast<float>(r.y + r.height), top, rgb, mat);
            gutterAcross(r, alongX, static_cast<size_t>(wi));
            break;
        }
    }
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
            case DecorKind::Plant:
                m.cylinder(cx, cy, 0, 16, half * 0.8f, 10, (hb & 2) ? 0xb06a44 : 0xd8d4cc, kPlastic);
                m.cylinder(cx, cy, 15, 16.5f, half * 0.72f, 10, 0x4a3a2a, kGravel);
                m.ellipsoid(cx, cy, 34, half * 1.1f, half * 1.1f, 20, 8, 5, (hb & 4) ? 0x4f8f3a : 0x3f7a34, kLeaves);
                m.ellipsoid(cx + half * 0.3f, cy - half * 0.2f, 50, half * 0.7f, half * 0.7f, 10, 8, 5, 0x5f9f44, kLeaves);
                break;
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
        const float x0 = static_cast<float>(r.x) + (thinX ? 0.75f : 0), y0 = static_cast<float>(r.y) + (thinX ? 0 : 0.75f);
        const float x1 = static_cast<float>(r.x + r.width) - (thinX ? 0.75f : 0), y1 = static_cast<float>(r.y + r.height) - (thinX ? 0 : 0.75f);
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
            // A lever handle on both faces: a round rose on the stile and a lever reaching back toward the middle.
            const float hz = dz + kDoorH * 0.5f;
            if (alongX) {
                m.box(x1 - 9, y0 - 1.2f, hz - 2.5f, x1 - 5, y1 + 1.2f, hz + 2.5f, 0xb8b8b0, w3d::kPlastic);
                m.box(x1 - 17, y0 - 3, hz - 0.8f, x1 - 6, y1 + 3, hz + 0.8f, 0xd0d0c8, w3d::kPlastic);
            } else {
                m.box(x0 - 1.2f, y1 - 9, hz - 2.5f, x1 + 1.2f, y1 - 5, hz + 2.5f, 0xb8b8b0, w3d::kPlastic);
                m.box(x0 - 3, y1 - 17, hz - 0.8f, x1 + 3, y1 - 6, hz + 0.8f, 0xd0d0c8, w3d::kPlastic);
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
            // Layers, thinner and smaller as they rise, each drifting its rim on its own.
            static const float kZ[4] = {3, 14, 28, 44};
            static const float kR[4] = {1.0f, 0.92f, 0.78f, 0.58f};
            static const uint8_t kA[4] = {95, 78, 60, 40};
            for (int k = 0; k < 4; k++) {
                const float drift = std::sin(t * 0.07f + static_cast<float>(i) * 1.7f + static_cast<float>(k)) * 18.0f;
                m.veilDisc(static_cast<float>(b.x) + drift, static_cast<float>(b.y) - drift * 0.6f, kZ[k],
                           static_cast<float>(b.r) * kR[k], 20, rgb, kA[k], 0.12f, t * 0.05f + static_cast<float>(i * 3 + k));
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
        const uint32_t key = (rgb << 1) | (c.glassOut ? 1u : 0u);
        auto it = bodies.find(key);
        if (it == bodies.end()) {
            w3d::MeshData car;
            carBody(car, static_cast<float>(bal::CAR_LEN), static_cast<float>(bal::CAR_WID), kH * 0.36f, rgb, c.glassOut);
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
    // Bullet holes: a dark pit in a ring of chipped surface, coloured by what was struck (#126), each square turned
    // by its own angle and doubled at 45 degrees so the ring reads as round, not as a square sticker.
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
        const uint32_t hs = hash2(static_cast<int>(h.x * 7), static_cast<int>(h.z * 13));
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
            ring(7.0f + (hs & 3) * 0.8f, 0.35f, 0x5a0d0d, w3d::kConcrete);
            ring(4.0f + ((hs >> 3) & 3) * 0.6f, 0.6f, 0x7a1010, w3d::kConcrete);
            continue;
        }
        const HoleLook look = holeLook(h.mat);
        ring(3.2f + (hs & 3) * 0.4f, 0.35f, look.rim, look.surface);
        ring(1.5f + ((hs >> 3) & 1) * 0.3f, 0.6f, look.pit, look.surface);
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
    const uint64_t sig = worldSignature();
    if (belowLevel != curLevel || wantedOtherFloor().first != otherLevel) {
        buildBelowMesh();
        gpuSignature = 0;
    }
    if (refreshUpperMeshes()) {
        gpuSignature = 0;
    }
    if (sig == gpuSignature) {
        return false;
    }
    PERF_SCOPE("gpu static mesh rebuild");
    gpuSignature = sig;
    if (sink.wantsModelInstances()) {
        // W10: scanned models as placements for an instancing renderer, left out of the static mesh.
        std::vector<w3d::ModelPlacement> placed;
        {
            worldmodel::Recorder record(&placed);
            buildWorldMesh(gpuStatic);
        }
        sink.setModels(placed);
    } else {
        buildWorldMesh(gpuStatic);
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
    std::vector<RainDrop> drops;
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
    std::vector<RainRing> rings;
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
            fx.puff({x, y, h * kH}, radius, {grey, grey + 2, grey + 6}, alpha, 0.86);
        });
    }
    for (const auto& f : fireballs) {
        mark(f.x, f.y, 0.22 * kH);
        fx.blast(f.x, f.y, f.t, f.size, f.seed);
    }
    for (const auto& p : particles) {
        mark(p.x, p.y, p.height01 * kH);
        fx.particle(p);
    }
    for (const auto& hit : impacts) {
        const double f = std::clamp(1 - hit.age / 0.25, 0.0, 1.0);
        const m3::V3 center{hit.x, hit.y, hit.height01 * kH};
        mark(center.x, center.y, center.z);
        fx.puff(center, 2 + 8 * f, pal::TracerCore, f);
        fx.ring(center, 10 + 10 * (1 - f), pal::TracerGlow, f, false);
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

void Game::appendSoldiers(std::vector<w3d::SkinActor>& actors, w3d::MeshData& dynamic, bool skins, double reach,
                          bool bodies) const {
    // The bind mesh lives on the GPU. Only each soldier's small bone palette changes each frame.
    const double px = player.x, py = player.y;
    // One soldier, `drop` storeys below this floor (legacy drawEnemies' drop: + below, - above). own: one of this
    // floor's `enemies` (stands on its hills, listed in gpuSoldierActors); else from another floor or a stair flight.
    auto put = [&](const Enemy& enemy, double drop, bool own) {
        if (std::hypot(enemy.x - px, enemy.y - py) > (own ? reach : std::min(reach, kOtherFloorReach))) return;
        // On another floor he stands on that floor's own ground, a storey (half a unit over, as belowMesh) away;
        // this floor's hills (standZ) are not under him (legacy: lift only when drop == 0).
        const float dz = static_cast<float>(-drop * (kH + 0.5));
        SoldierLook look = lookForEnemy(enemy);
        if (enemy.flash > 0) {
            look.skin = pal::White;
        }
        if (enemy.dead) {
            // C04: the body lies where its physics skeleton lies, as the same skinned body he wore alive. #211: the
            // legacy GPU renderer too, for this floor's bodies, so a soldier no longer turns into the procedural
            // figure as he dies. Legacy has no blended skinned pass, so there a body fading out (its last
            // BODY_FADE_TIME seconds) is left to drawSoldier3D, and so are the other floors' bodies (drawEnemies).
            if ((bodies || own) && skins && enemy.rag.active) {
                // C09b: it fades out over its last seconds (legacy pose.alpha); gone, it is not sent.
                const float alpha = static_cast<float>(bal::bodyFade(enemy.deathT, enemy.bodyLife));
                if (alpha <= 0 || (!bodies && alpha < 1)) return;
                const double tall = 0.52 * WALL_WORLD_HEIGHT;
                // The floor under him, so the body's bounds (bind space, from its feet) stay around it on a hill.
                const float floorZ = own ? static_cast<float>(standZ(enemy) * WALL_WORLD_HEIGHT) : 0.0f;
                w3d::SkinActor body = soldiergpu::ragdoll(enemy.rag.p, look, static_cast<float>(enemy.x),
                                                          static_cast<float>(enemy.y), floorZ, static_cast<float>(tall));
                body.z += dz;   // the ragdoll's own points are on its floor
                body.alpha = alpha;
                actors.push_back(body);
                // His rifle where it fell (soldiergpu::append at facing 0 undoes ragdollToModel).
                m3::V3 joints[rag::POINT_COUNT];
                ragdollToModel(enemy.rag, enemy.x, enemy.y, tall, joints);
                soldiergpu::append(dynamic, buildRagdollRifle(joints, 1, static_cast<int>(enemy.type)),
                                   static_cast<float>(enemy.x), static_cast<float>(enemy.y), dz, 0, static_cast<float>(tall));
                if (own) gpuSoldierActors.push_back(&enemy);
            }
            return;
        }
        const double speed = std::hypot(enemy.vx, enemy.vy);
        SoldierPose pose;
        pose.walk = enemy.walk;
        pose.speed01 = std::clamp(speed / 120.0, 0.0, 1.0);
        pose.run = runBlend(speed);
        pose.idle = timeNow + enemy.id * 7.31;
        pose.raise = std::max(enemy.raise, enemy.aw.state == AwareState::Combat ? 1.0 : 0.0);
        pose.muzzle = enemy.muzzleT > 0;
        pose.weapon = static_cast<int>(enemy.type);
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
        const float ez=own ? static_cast<float>(standZ(enemy) * WALL_WORLD_HEIGHT) : dz, ef=static_cast<float>(enemy.facing);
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
                if (outsideBuilding(enemy.x, enemy.y)) put(enemy, 1.0, false);
        }
        // The floor up or down the stairwell beside you, near the well.
        if (otherLevel >= 0 && otherLevel < static_cast<int>(levels.size()) && belowLevel == curLevel) {
            for (const Enemy& enemy : levels[static_cast<size_t>(otherLevel)].enemies) {
                const bool inThisBuilding = levelKind != 1 || levelFootprint.contains(enemy.x, enemy.y);
                bool nearWell = false;
                for (const Stair& st : stairs)
                    nearWell = nearWell || std::hypot(enemy.x - stairCentre(st).x, enemy.y - stairCentre(st).y) < 1100;
                if (inThisBuilding && nearWell) put(enemy, -static_cast<double>(otherDz), false);
            }
        }
        // In the street: the upper floors drawn for real (refreshUpperMeshes), a storey up.
        if (curLevel == 0) {
            for (const UpperMesh& u : uppers_) {
                if (u.level == otherLevel && otherDz > 0) continue;
                for (const Enemy& enemy : levels[static_cast<size_t>(u.level)].enemies) put(enemy, -1.0, false);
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
        pose.speed01 = std::clamp(std::hypot(velX,velY)/bal::WALK_SPEED,0.0,1.0);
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
        actors.push_back(soldiergpu::actor(pose,lookFromProfile(profile_),px,py,pz,pf,ph));
        if (pose.armed) {
            soldiergpu::append(dynamic,buildSoldierWeapon(pose,1),px,py,pz,pf,ph);
        }
    }
}

// C08d: the soldiers sliding down the fast ropes (legacy drawRopes), for the OGRE sink only (the legacy renderers draw
// them in drawRopes). Both hands up on the rope is a pose of the CPU soldier model only (SoldierModel handsUp), so they
// come as that mesh in the dynamic geometry.
void Game::appendRopers(w3d::MeshData& dynamic) const {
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
            soldiergpu::append(dynamic, buildSoldierModel(pose, look, 1), static_cast<float>(at.x),
                               static_cast<float>(at.y), static_cast<float>(feetZ),
                               static_cast<float>(heli_.heading + r.side * kPi / 2),
                               static_cast<float>(0.52 * WALL_WORLD_HEIGHT));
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

// C10b: see Game.h. A look is the colours appendSoldiers sends (lookForEnemy, skin white while enemy.flash > 0).
std::vector<std::array<float, 18>> Game::soldierLooks() const {
    std::vector<std::array<float, 18>> out;
    auto add = [&out](const Enemy& enemy) {
        SoldierLook look = lookForEnemy(enemy);
        for (int flash = 0; flash < 2; ++flash) {
            if (flash) look.skin = pal::White;
            const auto c = soldiergpu::colors(look);
            if (std::find(out.begin(), out.end(), c) == out.end()) out.push_back(c);
        }
    };
    for (const Enemy& enemy : enemies) add(enemy);
    for (const LevelData& level : levels)
        for (const Enemy& enemy : level.enemies) add(enemy);
    if (options.reinforcements) {
        Rng spare(1);
        Enemy probe(0, 0, spare);
        for (int type = 0; type <= static_cast<int>(EnemyType::Sniper); ++type)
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
            sink.prewarmSoldiers(soldierLooks());
        }
        gpuSoldierActors.clear();
        skinScratch_.clear();
        appendSoldiers(skinScratch_, gpuDynamic, true, VIEW_DIST, true);   // no CPU sprites to fall back to
        appendRopers(gpuDynamic);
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
    const bool upperPaint = sink.wantsWorldSprites() && curLevel == 0 && !uppers_.empty();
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
            const int dim = z == ZoneType::Basement ? 205 : 255;
            gpuZones[offset + i] = 0xFF000000u | static_cast<uint32_t>(dim) << 16 | static_cast<uint32_t>(lit) << 8
                                 | (open ? 0u : 255u);
        }
    };
    zoneFill(zoneGrid, darkGrid, 0);
    if (othZones) {
        zoneFill(oth->zoneGrid, oth->darkGrid, cells);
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
    v.rainSheet = static_cast<float>(v.rain * std::max(0.0, 1.0 - 2.0 * rainIndoor));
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

    for (size_t i = 0; i < lights.size(); ++i) {
        const LightFixture& l = lights[i];
        if (l.broken || (l.street && !E.lampsOn)) {
            continue;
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

        // Base score: distance minus radius (same as before)
        const double dx = l.x - v.ex;
        const double dy = l.y - v.ey;
        double score = std::hypot(dx, dy) - l.radius;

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

        candidates.push_back({score, p, static_cast<int>(i), 1.0f});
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
    if (lightFade.size() < lights.size()) {
        lightFade.resize(lights.size(), 0.0f);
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
        p.z = static_cast<float>(bl.z);
        p.radius = static_cast<float>(outdoor(zoneAt(f.x, f.y)) ? bl.radius : -bl.radius);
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
