#include <cmath>

#include "gfx/World3D.h"

// Mesh building only: no GPU needed, so the level's geometry can be built and tested headless.

namespace w3d {

namespace {

Vert makeVert(float x, float y, float z, const float* n, uint32_t rgb, uint8_t alpha, Mat m, float glow) {
    Vert v;
    v.x = x;
    v.y = y;
    v.z = z;
    v.nx = n[0];
    v.ny = n[1];
    v.nz = n[2];
    v.r = static_cast<uint8_t>((rgb >> 16) & 255);
    v.g = static_cast<uint8_t>((rgb >> 8) & 255);
    v.b = static_cast<uint8_t>(rgb & 255);
    v.a = alpha;
    v.mat = static_cast<float>(m);
    v.glow = glow;
    return v;
}

} // namespace

void MeshData::card(const float* c, const float* u, const float* vv, uint32_t rgb) {
    float n[3] = {u[1] * vv[2] - u[2] * vv[1], u[2] * vv[0] - u[0] * vv[2], u[0] * vv[1] - u[1] * vv[0]};
    const float l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (l < 1e-6f) {
        return;
    }
    for (float& k : n) {
        k /= l;
    }
    const uint32_t base = static_cast<uint32_t>(v.size());
    const float su[4] = {-1, 1, 1, -1}, sv[4] = {-1, -1, 1, 1};
    for (int i = 0; i < 4; i++) {
        v.push_back(makeVert(c[0] + u[0] * su[i] + vv[0] * sv[i], c[1] + u[1] * su[i] + vv[1] * sv[i],
                             c[2] + u[2] * su[i] + vv[2] * sv[i], n, rgb, static_cast<uint8_t>(sv[i] > 0 ? 255 : 0),
                             kFoliage, su[i] > 0 ? 1.0f : 0.0f));
    }
    idx.insert(idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}

void MeshData::limb(const float* p0, const float* p1, float r0, float r1, int n, uint32_t rgb, Mat m) {
    float d[3] = {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]};
    const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (len < 1e-4f || n < 3) {
        return;
    }
    for (float& k : d) {
        k /= len;
    }
    // Two axes across the limb.
    float a[3] = {std::fabs(d[2]) < 0.9f ? 0.0f : 1.0f, 0, std::fabs(d[2]) < 0.9f ? 1.0f : 0.0f};
    float e1[3] = {d[1] * a[2] - d[2] * a[1], d[2] * a[0] - d[0] * a[2], d[0] * a[1] - d[1] * a[0]};
    const float l1 = std::sqrt(e1[0] * e1[0] + e1[1] * e1[1] + e1[2] * e1[2]);
    for (float& k : e1) {
        k /= l1;
    }
    const float e2[3] = {d[1] * e1[2] - d[2] * e1[1], d[2] * e1[0] - d[0] * e1[2], d[0] * e1[1] - d[1] * e1[0]};
    const float slope = (r0 - r1) / len;
    const uint32_t base = static_cast<uint32_t>(v.size());
    for (int i = 0; i <= n; i++) {
        const float t = 6.2831853f * i / n, c = std::cos(t), s = std::sin(t);
        const float rad[3] = {e1[0] * c + e2[0] * s, e1[1] * c + e2[1] * s, e1[2] * c + e2[2] * s};
        float nr[3] = {rad[0] + d[0] * slope, rad[1] + d[1] * slope, rad[2] + d[2] * slope};
        const float ln = std::sqrt(nr[0] * nr[0] + nr[1] * nr[1] + nr[2] * nr[2]);
        for (float& k : nr) {
            k /= ln;
        }
        v.push_back(makeVert(p0[0] + rad[0] * r0, p0[1] + rad[1] * r0, p0[2] + rad[2] * r0, nr, rgb, 255, m, 0));
        v.push_back(makeVert(p1[0] + rad[0] * r1, p1[1] + rad[1] * r1, p1[2] + rad[2] * r1, nr, rgb, 255, m, 0));
    }
    for (int i = 0; i < n; i++) {
        const uint32_t q = base + static_cast<uint32_t>(i) * 2;
        idx.insert(idx.end(), {q, q + 2, q + 3, q, q + 3, q + 1});
    }
}

void MeshData::quad(const float* p0, const float* p1, const float* p2, const float* p3, const float* n, uint32_t rgb,
                    Mat m, float glow, uint8_t alpha) {
    const uint32_t base = static_cast<uint32_t>(v.size());
    v.push_back(makeVert(p0[0], p0[1], p0[2], n, rgb, alpha, m, glow));
    v.push_back(makeVert(p1[0], p1[1], p1[2], n, rgb, alpha, m, glow));
    v.push_back(makeVert(p2[0], p2[1], p2[2], n, rgb, alpha, m, glow));
    v.push_back(makeVert(p3[0], p3[1], p3[2], n, rgb, alpha, m, glow));
    for (uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) {
        idx.push_back(base + k);
    }
}

void MeshData::veilDisc(float cx, float cy, float z, float r, int n, uint32_t rgb, uint8_t alpha, float wobble,
                        float phase) {
    if (n < 3 || r <= 0 || alpha == 0) {
        return;
    }
    const float up[3] = {0, 0, 1};
    const uint32_t base = static_cast<uint32_t>(v.size());
    v.push_back(makeVert(cx, cy, z, up, rgb, alpha, kPlastic, 0));
    for (int k = 0; k < n; k++) {
        const float a = 6.2831853f * static_cast<float>(k) / static_cast<float>(n);
        const float rr = r * (1.0f + wobble * std::sin(a * 3.0f + phase) * std::cos(a * 2.0f - phase * 0.7f));
        // The inner ring keeps the full cover; the rim fades it out.
        v.push_back(makeVert(cx + std::cos(a) * rr * 0.55f, cy + std::sin(a) * rr * 0.55f, z, up, rgb, alpha, kPlastic, 0));
        v.push_back(makeVert(cx + std::cos(a) * rr, cy + std::sin(a) * rr, z, up, rgb, 0, kPlastic, 0));
    }
    for (int k = 0; k < n; k++) {
        const uint32_t i0 = base + 1 + static_cast<uint32_t>(k) * 2, o0 = i0 + 1;
        const uint32_t i1 = base + 1 + static_cast<uint32_t>((k + 1) % n) * 2, o1 = i1 + 1;
        idx.insert(idx.end(), {base, i0, i1, i0, o0, o1, i0, o1, i1});
    }
}

void MeshData::box(float x0, float y0, float z0, float x1, float y1, float z1, uint32_t rgb, Mat m, float glow,
                   bool skipBottom) {
    if (x1 <= x0 || y1 <= y0 || z1 <= z0) {
        return;
    }
    const float c[8][3] = {{x0, y0, z0}, {x1, y0, z0}, {x1, y1, z0}, {x0, y1, z0},
                           {x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}};
    const float nx0[3] = {-1, 0, 0}, nx1[3] = {1, 0, 0}, ny0[3] = {0, -1, 0}, ny1[3] = {0, 1, 0};
    const float nz0[3] = {0, 0, -1}, nz1[3] = {0, 0, 1};
    quad(c[0], c[3], c[7], c[4], nx0, rgb, m, glow);
    quad(c[1], c[2], c[6], c[5], nx1, rgb, m, glow);
    quad(c[0], c[1], c[5], c[4], ny0, rgb, m, glow);
    quad(c[3], c[2], c[6], c[7], ny1, rgb, m, glow);
    quad(c[4], c[5], c[6], c[7], nz1, rgb, m, glow);
    if (!skipBottom || z0 > 0.5f) {
        quad(c[0], c[1], c[2], c[3], nz0, rgb, m, glow);
    }
}

void MeshData::cylinder(float cx, float cy, float z0, float z1, float r, int n, uint32_t rgb, Mat m, float glow) {
    if (n < 3 || r <= 0 || z1 <= z0) {
        return;
    }
    const float up[3] = {0, 0, 1};
    const float kTwoPi = 6.2831853f;
    for (int i = 0; i < n; i++) {
        const float a0 = kTwoPi * i / n, a1 = kTwoPi * (i + 1) / n;
        const float c0 = std::cos(a0), s0 = std::sin(a0), c1 = std::cos(a1), s1 = std::sin(a1);
        const float p0[3] = {cx + r * c0, cy + r * s0, z0}, p1[3] = {cx + r * c1, cy + r * s1, z0};
        const float p2[3] = {cx + r * c1, cy + r * s1, z1}, p3[3] = {cx + r * c0, cy + r * s0, z1};
        // Smooth sides: each corner keeps its own radial normal.
        const uint32_t base = static_cast<uint32_t>(v.size());
        const float n0[3] = {c0, s0, 0}, n1[3] = {c1, s1, 0};
        v.push_back(makeVert(p0[0], p0[1], p0[2], n0, rgb, 255, m, glow));
        v.push_back(makeVert(p1[0], p1[1], p1[2], n1, rgb, 255, m, glow));
        v.push_back(makeVert(p2[0], p2[1], p2[2], n1, rgb, 255, m, glow));
        v.push_back(makeVert(p3[0], p3[1], p3[2], n0, rgb, 255, m, glow));
        for (uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) {
            idx.push_back(base + k);
        }
    }
    const uint32_t centre = static_cast<uint32_t>(v.size());
    v.push_back(makeVert(cx, cy, z1, up, rgb, 255, m, glow));
    for (int i = 0; i < n; i++) {
        const float a = kTwoPi * i / n;
        v.push_back(makeVert(cx + r * std::cos(a), cy + r * std::sin(a), z1, up, rgb, 255, m, glow));
    }
    for (int i = 0; i < n; i++) {
        idx.push_back(centre);
        idx.push_back(centre + 1 + static_cast<uint32_t>(i));
        idx.push_back(centre + 1 + static_cast<uint32_t>((i + 1) % n));
    }
}

void MeshData::ellipsoid(float cx, float cy, float cz, float rx, float ry, float rz, int seg, int rings, uint32_t rgb, Mat m,
                         float glow) {
    if (seg < 3 || rings < 2 || rx <= 0 || ry <= 0 || rz <= 0) {
        return;
    }
    const float kPi = 3.14159265f;
    const uint32_t base = static_cast<uint32_t>(v.size());
    for (int j = 0; j <= rings; j++) {
        for (int i = 0; i <= seg; i++) {
            const float th = kPi * j / rings, ph = 2 * kPi * i / seg;
            const float nx = std::sin(th) * std::cos(ph), ny = std::sin(th) * std::sin(ph), nz = std::cos(th);
            // The normal of an ellipsoid follows the gradient: the unit normal over the radii.
            float g[3] = {nx / rx, ny / ry, nz / rz};
            const float gl = std::sqrt(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]);
            for (float& c : g) {
                c /= gl;
            }
            v.push_back(makeVert(cx + rx * nx, cy + ry * ny, cz + rz * nz, g, rgb, 255, m, glow));
        }
    }
    const uint32_t row = static_cast<uint32_t>(seg + 1);
    for (int j = 0; j < rings; j++) {
        for (int i = 0; i < seg; i++) {
            const uint32_t a = base + static_cast<uint32_t>(j) * row + static_cast<uint32_t>(i), b = a + 1, c = a + row, d = c + 1;
            if (j > 0) {
                idx.insert(idx.end(), {a, c, b});
            }
            if (j < rings - 1) {
                idx.insert(idx.end(), {b, c, d});
            }
        }
    }
}

void MeshData::frustum(float cx, float cy, float z0, float z1, float r0, float r1, int n, uint32_t rgb, Mat m, float glow) {
    if (n < 3 || z1 <= z0 || (r0 <= 0 && r1 <= 0)) {
        return;
    }
    const float kTwoPi = 6.2831853f;
    const float slope = (r0 - r1) / (z1 - z0);   // the side normal tilts up as the cone narrows
    const float l = std::sqrt(1 + slope * slope);
    const uint32_t base = static_cast<uint32_t>(v.size());
    for (int i = 0; i <= n; i++) {
        const float a = kTwoPi * i / n, c = std::cos(a), s = std::sin(a);
        const float nr[3] = {c / l, s / l, slope / l};
        v.push_back(makeVert(cx + r0 * c, cy + r0 * s, z0, nr, rgb, 255, m, glow));
        v.push_back(makeVert(cx + r1 * c, cy + r1 * s, z1, nr, rgb, 255, m, glow));
    }
    for (int i = 0; i < n; i++) {
        const uint32_t a = base + static_cast<uint32_t>(i) * 2;
        idx.insert(idx.end(), {a, a + 2, a + 3, a, a + 3, a + 1});
    }
    auto cap = [&](float z, float r, bool up) {
        if (r <= 0) {
            return;
        }
        const float nr[3] = {0, 0, up ? 1.0f : -1.0f};
        const uint32_t centre = static_cast<uint32_t>(v.size());
        v.push_back(makeVert(cx, cy, z, nr, rgb, 255, m, glow));
        for (int i = 0; i < n; i++) {
            const float a = kTwoPi * i / n;
            v.push_back(makeVert(cx + r * std::cos(a), cy + r * std::sin(a), z, nr, rgb, 255, m, glow));
        }
        for (int i = 0; i < n; i++) {
            const uint32_t p = centre + 1 + static_cast<uint32_t>(i), q = centre + 1 + static_cast<uint32_t>((i + 1) % n);
            if (up) {
                idx.insert(idx.end(), {centre, p, q});
            } else {
                idx.insert(idx.end(), {centre, q, p});
            }
        }
    };
    cap(z1, r1, true);
    if (z0 > 0.5f) {
        cap(z0, r0, false);
    }
}

void MeshData::wheel(float cx, float cy, float cz, float r, float halfWidth, bool alongX, int n, uint32_t rgb, Mat m) {
    const float kTwoPi = 6.2831853f;
    // The axle runs across the car: along y for a car lying along x.
    auto at = [&](float a, float side, float* p, float* nrm) {
        const float c = std::cos(a), s = std::sin(a);
        if (alongX) {
            p[0] = cx + r * c; p[1] = cy + side; p[2] = cz + r * s;
            nrm[0] = c; nrm[1] = 0; nrm[2] = s;
        } else {
            p[0] = cx + side; p[1] = cy + r * c; p[2] = cz + r * s;
            nrm[0] = 0; nrm[1] = c; nrm[2] = s;
        }
    };
    for (int i = 0; i < n; i++) {
        float p[4][3], nr[4][3];
        at(kTwoPi * i / n, -halfWidth, p[0], nr[0]);
        at(kTwoPi * (i + 1) / n, -halfWidth, p[1], nr[1]);
        at(kTwoPi * (i + 1) / n, halfWidth, p[2], nr[2]);
        at(kTwoPi * i / n, halfWidth, p[3], nr[3]);
        const uint32_t base = static_cast<uint32_t>(v.size());
        for (int k = 0; k < 4; k++) {
            v.push_back(makeVert(p[k][0], p[k][1], p[k][2], nr[k], rgb, 255, m, 0));
        }
        for (uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) {
            idx.push_back(base + k);
        }
    }
    for (float side : {-halfWidth, halfWidth}) {
        const float sn[3] = {alongX ? 0.0f : (side < 0 ? -1.0f : 1.0f), alongX ? (side < 0 ? -1.0f : 1.0f) : 0.0f, 0};
        const uint32_t centre = static_cast<uint32_t>(v.size());
        float p[3], nr[3];
        at(0, side, p, nr);
        const float hub[3] = {alongX ? cx : cx + side, alongX ? cy + side : cy, cz};
        v.push_back(makeVert(hub[0], hub[1], hub[2], sn, 0x8c8c90, 255, kPlastic, 0));
        for (int i = 0; i < n; i++) {
            at(kTwoPi * i / n, side, p, nr);
            v.push_back(makeVert(p[0], p[1], p[2], sn, rgb, 255, m, 0));
        }
        for (int i = 0; i < n; i++) {
            idx.push_back(centre);
            idx.push_back(centre + 1 + static_cast<uint32_t>(i));
            idx.push_back(centre + 1 + static_cast<uint32_t>((i + 1) % n));
        }
    }
}

} // namespace w3d
