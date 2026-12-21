#include "gfx/Raster3D.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

#include "core/Parallel.h"

namespace m3 {

namespace {

constexpr int kSS = 2;          // samples per pixel along each axis
constexpr int kSSMaxPixels = 160000;   // bigger on screen than this: one sample per pixel
constexpr long kParallelSamples = 60000;
constexpr int kCamoN = 32;      // camouflage table cells per side; one cell is 0.01 model units

struct Vtx {
    V3 v, n, uv;
};

// A projected corner. Shade and pattern coordinates are stored divided by depth for perspective-correct blending.
struct SV {
    double x, y, iz;
    double s[3];   // per-channel shade over depth (key and ambient colours differ per channel)
    V3 uvz;
    V3 nz, pz;   // normal and view-space position over depth (per-pixel lighting)
};

struct Prepared {
    SV v[10];
    int n = 0;
    const Poly3* src = nullptr;
};

// A triangle ready to fill: barycentric weights as linear functions of the sample position.
struct Tri {
    const SV* v[3];
    const Poly3* p;
    double a[3], b[3], c[3];   // w_i = a_i * px + b_i * py + c_i
    int miny, maxy, minx, maxx;
    bool blend;
};

thread_local std::vector<Prepared> tPrepared;
thread_local std::vector<Tri> tTris;
thread_local std::vector<float> tDepth;
thread_local std::vector<uint32_t> tColor;
thread_local std::vector<uint8_t> tAlpha;

// Tileable blotch fields (integer frequencies over the table, so the pattern wraps without a seam), stored as
// two signed values per cell and blended between cells so blotch edges are smooth curves, not steps.
struct CamoCell {
    int8_t a, b;
};

const std::array<CamoCell, kCamoN * kCamoN * kCamoN>& camoTable() {
    static const auto table = [] {
        std::array<CamoCell, kCamoN * kCamoN * kCamoN> t{};
        const double k = 6.283185307179586 / kCamoN;
        for (int z = 0; z < kCamoN; z++) {
            for (int y = 0; y < kCamoN; y++) {
                for (int x = 0; x < kCamoN; x++) {
                    const double a = std::sin(k * (3 * x + y) + 1.8 * std::sin(k * (2 * y + z)))
                            + std::sin(k * (3 * y - z) + 1.6 * std::sin(k * (2 * z + x)))
                            + std::sin(k * (3 * z + x) + 1.7 * std::sin(k * (2 * x - y)));
                    const double b = std::sin(k * (5 * x + 2 * z) + 1.5 * std::sin(k * 4 * y))
                            + std::sin(k * (5 * y - 2 * x) + 1.4 * std::sin(k * 4 * z));
                    t[static_cast<size_t>((z * kCamoN + y) * kCamoN + x)] = {static_cast<int8_t>(a * 40), static_cast<int8_t>(b * 50)};
                }
            }
        }
        return t;
    }();
    return table;
}

void shadeOf(V3 n, const Poly3& p, V3 L, const Light& light, double out[3]) {
    if (p.emissive) {
        out[0] = out[1] = out[2] = 1.0;
        return;
    }
    double d = dot(n, L);
    d = p.twoSided ? std::fabs(d) : std::max(0.0, d);
    // Key light plus a little sky from above, so undersides stay darker than tops.
    for (int c = 0; c < 3; c++) {
        // Ambient and sky take the ambient colour; the key light's diffuse takes the key colour.
        const double s = light.ambient * light.ambCol[c] + (1.15 - light.ambient) * d * light.key[c]
                + 0.08 * n.y * light.ambCol[c];
        out[c] = std::max(0.0, s) * light.brightness;
    }
}

int clamp255(double v) { return std::max(0, std::min(255, static_cast<int>(v))); }

// Normals turn by the inverse transpose, so a squashed figure is still lit and culled right. Only the direction
// matters, so the cofactor matrix is enough.
Mat3 normalMatrix(const Mat3& a) {
    const double* m = a.m;
    Mat3 c;
    c.m[0] = m[4] * m[8] - m[5] * m[7];
    c.m[1] = m[5] * m[6] - m[3] * m[8];
    c.m[2] = m[3] * m[7] - m[4] * m[6];
    c.m[3] = m[2] * m[7] - m[1] * m[8];
    c.m[4] = m[0] * m[8] - m[2] * m[6];
    c.m[5] = m[1] * m[6] - m[0] * m[7];
    c.m[6] = m[1] * m[5] - m[2] * m[4];
    c.m[7] = m[2] * m[3] - m[0] * m[5];
    c.m[8] = m[0] * m[4] - m[1] * m[3];
    return c;
}

} // namespace

// Surface texture: a brightness factor near 1 for a point on a part (uv: model space, metres; the bore along z).
inline uint32_t hash3(int x, int y, int z) {
    uint32_t h = static_cast<uint32_t>(x) * 0x8da6b343u ^ static_cast<uint32_t>(y) * 0xd8163841u ^ static_cast<uint32_t>(z) * 0xcb1ab31fu;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    return h ^ (h >> 15);
}
inline double rnd(int x, int y, int z) { return (hash3(x, y, z) & 1023) / 1023.0; }
inline double smoothNoise3(double x, double y, double z) {
    const int ix = static_cast<int>(std::floor(x));
    const int iy = static_cast<int>(std::floor(y));
    const int iz = static_cast<int>(std::floor(z));
    double fx = x - ix, fy = y - iy, fz = z - iz;
    fx = fx * fx * (3.0 - 2.0 * fx);
    fy = fy * fy * (3.0 - 2.0 * fy);
    fz = fz * fz * (3.0 - 2.0 * fz);
    const double n000 = rnd(ix, iy, iz), n100 = rnd(ix + 1, iy, iz);
    const double n010 = rnd(ix, iy + 1, iz), n110 = rnd(ix + 1, iy + 1, iz);
    const double n001 = rnd(ix, iy, iz + 1), n101 = rnd(ix + 1, iy, iz + 1);
    const double n011 = rnd(ix, iy + 1, iz + 1), n111 = rnd(ix + 1, iy + 1, iz + 1);
    const double nx00 = n000 + (n100 - n000) * fx;
    const double nx10 = n010 + (n110 - n010) * fx;
    const double nx01 = n001 + (n101 - n001) * fx;
    const double nx11 = n011 + (n111 - n011) * fx;
    const double nxy0 = nx00 + (nx10 - nx00) * fy;
    const double nxy1 = nx01 + (nx11 - nx01) * fy;
    return nxy0 + (nxy1 - nxy0) * fz;
}
double surfaceShade(int surface, V3 uv) {
    switch (surface) {
        case 1: {   // brushed metal: fine satin grain along Z, no blocky horizontal bars
            const double fine = smoothNoise3(uv.x * 900.0, uv.y * 900.0, uv.z * 160.0);
            const double micro = smoothNoise3(uv.x * 2200.0, uv.y * 2200.0, uv.z * 420.0);
            return 0.965 + 0.045 * fine + 0.025 * micro;
        }
        case 2: {   // stippled polymer: fine, low-contrast matte micro-grain
            const double n = smoothNoise3(uv.x * 1600.0, uv.y * 1600.0, uv.z * 1600.0);
            const double macro = smoothNoise3(uv.x * 320.0, uv.y * 320.0, uv.z * 320.0);
            return 0.96 + 0.05 * n + 0.03 * macro;
        }
        case 3: {   // wood: smooth multi-frequency longitudinal walnut/laminated grain
            const double warp = smoothNoise3(uv.x * 60.0, uv.y * 60.0, uv.z * 18.0) * 3.5;
            const double rings = 0.5 + 0.5 * std::sin((uv.y * 320.0 + uv.x * 180.0) + warp + uv.z * 14.0);
            const double pore = smoothNoise3(uv.x * 700.0, uv.y * 700.0, uv.z * 90.0);
            return 0.90 + 0.11 * rings + 0.05 * pore;
        }
        case 4: {   // anodised: subtle matte micro-finish
            const double n = smoothNoise3(uv.x * 1100.0, uv.y * 1100.0, uv.z * 1100.0);
            return 0.97 + 0.06 * n;
        }
        default: return 1.0;
    }
}

int camoBand(V3 uv) {
    const double gx = uv.x * 100, gy = uv.y * 100, gz = uv.z * 100;
    const double fx = std::floor(gx), fy = std::floor(gy), fz = std::floor(gz);
    const double tx = gx - fx, ty = gy - fy, tz = gz - fz;
    const int x0 = static_cast<int>(fx), y0 = static_cast<int>(fy), z0 = static_cast<int>(fz);
    const auto& t = camoTable();
    double a = 0, b = 0;
    for (int k = 0; k < 8; k++) {
        const int dx = k & 1, dy = (k >> 1) & 1, dz = k >> 2;
        const double w = (dx ? tx : 1 - tx) * (dy ? ty : 1 - ty) * (dz ? tz : 1 - tz);
        const CamoCell& c = t[static_cast<size_t>((((z0 + dz) & (kCamoN - 1)) * kCamoN + ((y0 + dy) & (kCamoN - 1))) * kCamoN
                                                  + ((x0 + dx) & (kCamoN - 1)))];
        a += c.a * w;
        b += c.b * w;
    }
    return a > 40 ? 1 : b > 60 ? 2 : 0;
}

bool rasterize(const Model& m, const Xform& xf, const Camera& cam, const Light& light, int screenW, int screenH,
               const float* sceneDepth, double depthScale, RasterOut& out, RasterClip clip) {
    out.w = out.h = 0;
    out.rgba.clear();
    std::vector<Prepared>& prepared = tPrepared;
    prepared.clear();
    const V3 L = normalized(light.dir);
    const Mat3 nm = normalMatrix(xf.r);
    double minX = 1e18, minY = 1e18, maxX = -1e18, maxY = -1e18;

    for (const Poly3& p : m.polys) {
        if (clip.depthOnly && p.color.a < 250) continue;
        Vtx v[8];
        V3 centroid{0, 0, 0};
        for (int i = 0; i < p.n; i++) {
            v[i].v = xf.apply(p.p[i]);
            centroid = centroid + v[i].v;
        }
        centroid = centroid * (1.0 / p.n);
        const V3 nrm = normalized(nm.mul(p.normal));
        if (!p.twoSided && dot(nrm, centroid * -1.0) <= 0) {
            continue;
        }
        for (int i = 0; i < p.n; i++) {
            v[i].n = p.smooth ? normalized(nm.mul(p.vn[i])) : nrm;
            v[i].uv = p.uv[i];
        }
        // Clip against the near plane.
        Vtx c[10];
        int cn = 0;
        for (int i = 0; i < p.n; i++) {
            const Vtx& a = v[i];
            const Vtx& b = v[(i + 1) % p.n];
            const bool ain = a.v.z > cam.nearZ;
            const bool bin = b.v.z > cam.nearZ;
            if (ain) {
                c[cn++] = a;
            }
            if (ain != bin) {
                const double t = (cam.nearZ - a.v.z) / (b.v.z - a.v.z);
                c[cn++] = Vtx{a.v + (b.v - a.v) * t, normalized(a.n + (b.n - a.n) * t), a.uv + (b.uv - a.uv) * t};
            }
        }
        if (cn < 3) {
            continue;
        }
        Prepared pr;
        pr.n = cn;
        pr.src = &p;
        for (int k = 0; k < cn; k++) {
            SV& s = pr.v[k];
            s.iz = 1.0 / c[k].v.z;
            s.x = cam.cx + cam.f * c[k].v.x * s.iz;
            s.y = cam.cy - cam.f * c[k].v.y * s.iz;
            if (!clip.depthOnly) {
                shadeOf(c[k].n, p, L, light, s.s);
                s.s[0] *= s.iz;
                s.s[1] *= s.iz;
                s.s[2] *= s.iz;
                s.uvz = c[k].uv * s.iz;
                s.nz = c[k].n * s.iz;
                s.pz = c[k].v * s.iz;
            }
            minX = std::min(minX, s.x);
            maxX = std::max(maxX, s.x);
            minY = std::min(minY, s.y);
            maxY = std::max(maxY, s.y);
        }
        prepared.push_back(pr);
    }
    if (prepared.empty()) {
        return false;
    }
    const int x0 = std::max({0, clip.x0, static_cast<int>(std::max(-1e9, std::floor(minX)))});
    const int y0 = std::max({0, clip.y0, static_cast<int>(std::max(-1e9, std::floor(minY)))});
    const int x1 = std::min({screenW, clip.x1, static_cast<int>(std::min(1e9, std::ceil(maxX))) + 1});
    const int y1 = std::min({screenH, clip.y1, static_cast<int>(std::min(1e9, std::ceil(maxY))) + 1});
    if (x1 <= x0 || y1 <= y0) {
        return false;
    }
    const int ss = (x1 - x0) * (y1 - y0) > kSSMaxPixels && !clip.alwaysSupersample ? 1 : kSS;
    const int sw = (x1 - x0) * ss;
    const int sh = (y1 - y0) * ss;
    const double flash = std::max(0.0, std::min(1.0, light.flash));
    std::vector<float>& zbuf = tDepth;
    std::vector<uint32_t>& cbuf = tColor;
    std::vector<uint8_t>& abuf = tAlpha;
    zbuf.assign(static_cast<size_t>(sw) * sh, 0.0f);   // 1/z: bigger is nearer
    if (!clip.depthOnly) {
        cbuf.resize(static_cast<size_t>(sw) * sh);   // no clear: a sample is read only once abuf marks it written
        abuf.assign(static_cast<size_t>(sw) * sh, 0);
    }

    // Each triangle is set up once, so every row can be cut to exactly the samples the triangle covers.
    std::vector<Tri>& tris = tTris;
    tris.clear();
    for (int pass = 0; pass < 2; pass++) {   // solid surfaces first, then see-through ones blended over them
        for (const Prepared& pr : prepared) {
            const bool translucent = pr.src->color.a < 250;
            if (translucent != (pass == 1)) {
                continue;
            }
            for (int k = 1; k + 1 < pr.n; k++) {
                Tri t;
                t.v[0] = &pr.v[0];
                t.v[1] = &pr.v[k];
                t.v[2] = &pr.v[k + 1];
                t.p = pr.src;
                t.blend = translucent;
                double X[3], Y[3];
                for (int i = 0; i < 3; i++) {
                    X[i] = (t.v[i]->x - x0) * ss;
                    Y[i] = (t.v[i]->y - y0) * ss;
                }
                const double area = (X[1] - X[0]) * (Y[2] - Y[0]) - (Y[1] - Y[0]) * (X[2] - X[0]);
                if (std::fabs(area) < 1e-9) {
                    continue;
                }
                const double inv = 1.0 / area;
                for (int i = 0; i < 3; i++) {
                    // w_i is the signed area of the edge opposite corner i with the sample point, over the whole.
                    const int j = (i + 1) % 3, l = (i + 2) % 3;
                    t.a[i] = (Y[j] - Y[l]) * inv;
                    t.b[i] = (X[l] - X[j]) * inv;
                    t.c[i] = (X[j] * Y[l] - X[l] * Y[j]) * inv;
                }
                t.minx = std::max(0, static_cast<int>(std::floor(std::min({X[0], X[1], X[2]}))));
                t.maxx = std::min(sw - 1, static_cast<int>(std::ceil(std::max({X[0], X[1], X[2]}))));
                t.miny = std::max(0, static_cast<int>(std::floor(std::min({Y[0], Y[1], Y[2]}))));
                t.maxy = std::min(sh - 1, static_cast<int>(std::ceil(std::max({Y[0], Y[1], Y[2]}))));
                if (t.minx > t.maxx || t.miny > t.maxy) {
                    continue;
                }
                tris.push_back(t);
            }
        }
        if (pass == 0) {
            // Nearest first, so the depth test turns hidden samples away before they are shaded.
            std::sort(tris.begin(), tris.end(), [](const Tri& l, const Tri& r) {
                return l.v[0]->iz + l.v[1]->iz + l.v[2]->iz > r.v[0]->iz + r.v[1]->iz + r.v[2]->iz;
            });
        }
    }

    auto drawRows = [&](int rowBegin, int rowEnd) {
        for (const Tri& t : tris) {
            const int ya = std::max(t.miny, rowBegin), yb = std::min(t.maxy, rowEnd - 1);
            if (ya > yb) {
                continue;
            }
            const SV& a = *t.v[0];
            const SV& b = *t.v[1];
            const SV& c = *t.v[2];
            const Poly3& p = *t.p;
            for (int y = ya; y <= yb; y++) {
                const double py = y + 0.5;
                double lo = t.minx + 0.5, hi = t.maxx + 0.5;
                bool empty = false;
                for (int i = 0; i < 3 && !empty; i++) {
                    const double ci = t.b[i] * py + t.c[i];
                    if (t.a[i] > 1e-12) {
                        lo = std::max(lo, -ci / t.a[i]);
                    } else if (t.a[i] < -1e-12) {
                        hi = std::min(hi, -ci / t.a[i]);
                    } else if (ci < 0) {
                        empty = true;
                    }
                }
                if (empty || lo > hi) {
                    continue;
                }
                const int xa = std::max(t.minx, static_cast<int>(std::ceil(lo - 0.5)));
                const int xb = std::min(t.maxx, static_cast<int>(std::floor(hi - 0.5)));
                double w0 = t.a[0] * (xa + 0.5) + t.b[0] * py + t.c[0] - t.a[0];
                double w1 = t.a[1] * (xa + 0.5) + t.b[1] * py + t.c[1] - t.a[1];
                for (int x = xa; x <= xb; x++) {
                    w0 += t.a[0];
                    w1 += t.a[1];
                    const double w2 = 1.0 - w0 - w1;
                    if (w0 < -1e-9 || w1 < -1e-9 || w2 < -1e-9) {
                        continue;
                    }
                    const double iz = w0 * a.iz + w1 * b.iz + w2 * c.iz;
                    const size_t idx = static_cast<size_t>(y) * sw + x;
                    if (iz <= zbuf[idx]) {
                        continue;
                    }
                    const double z = 1.0 / iz;
                    if (sceneDepth != nullptr) {
                        const int sx = x0 + x / ss, sy = y0 + y / ss;
                        const double sz = z * depthScale;
                        if (sz > sceneDepth[static_cast<size_t>(sy) * screenW + sx] + std::max(1.5, 0.01 * sz)) {
                            continue;
                        }
                    }
                    if (clip.depthOnly) {
                        zbuf[idx] = static_cast<float>(iz);
                        continue;
                    }
                    RGBA base = p.color;
                    if (p.pattern == 1) {
                        const int band = camoBand((a.uvz * w0 + b.uvz * w1 + c.uvz * w2) * z);
                        base = band == 1 ? p.color2 : band == 2 ? p.color3 : p.color;
                    }
                    if (p.surface != 0 && light.perPixel) {
                        const double k = surfaceShade(p.surface, (a.uvz * w0 + b.uvz * w1 + c.uvz * w2) * z);
                        base = RGBA(static_cast<int>(clamp255(base.r * k)), static_cast<int>(clamp255(base.g * k)),
                                    static_cast<int>(clamp255(base.b * k)), base.a);
                    }
                    double cr, cg, cb;
                    if (light.perPixel && !p.emissive) {
                        V3 n = normalized((a.nz * w0 + b.nz * w1 + c.nz * w2) * z);
                        const V3 view = normalized((a.pz * w0 + b.pz * w1 + c.pz * w2) * -z);
                        if (p.twoSided && dot(n, view) < 0) {
                            n = n * -1.0;
                        }
                        const double nv = std::max(0.0, dot(n, view));
                        const double diff = std::max(0.0, dot(n, L));
                        double sc[3];
                        for (int k = 0; k < 3; k++) {
                            sc[k] = std::max(0.0, light.ambient * light.ambCol[k] + (1.15 - light.ambient) * diff * light.key[k]
                                    + 0.10 * n.y * light.ambCol[k]) * light.brightness;
                        }
                        double spec = 0, fres = 0;
                        if (p.gloss > 0) {
                            const double nh = diff > 0 ? dot(n, normalized(L + view)) : 0.0;
                            if (nh > 0.6) {   // below this the highlight is invisible: skip the pow
                                const double e = 10.0 + p.gloss * 70.0;
                                spec = p.gloss * std::pow(nh, e) * (0.6 + 0.6 * p.gloss) * diff * light.brightness * 255.0;
                            }
                            const double rim = 1.0 - nv;
                            fres = p.gloss * rim * rim * rim * 0.45 * light.brightness * (0.5 + 0.5 * std::max(0.0, n.y + 0.4));
                        }
                        cr = base.r * sc[0] + spec * light.key[0] + fres * 175 * light.ambCol[0];
                        cg = base.g * sc[1] + spec * light.key[1] + fres * 190 * light.ambCol[1];
                        cb = base.b * sc[2] + spec * light.key[2] + fres * 210 * light.ambCol[2];
                    } else {
                        cr = base.r * ((w0 * a.s[0] + w1 * b.s[0] + w2 * c.s[0]) * z);
                        cg = base.g * ((w0 * a.s[1] + w1 * b.s[1] + w2 * c.s[1]) * z);
                        cb = base.b * ((w0 * a.s[2] + w1 * b.s[2] + w2 * c.s[2]) * z);
                    }
                    const uint32_t r = static_cast<uint32_t>(clamp255(cr + (255 - cr) * flash));
                    const uint32_t g = static_cast<uint32_t>(clamp255(cg + (255 - cg) * flash));
                    const uint32_t bl = static_cast<uint32_t>(clamp255(cb + (255 - cb) * flash));
                    if (!t.blend) {
                        zbuf[idx] = static_cast<float>(iz);
                        cbuf[idx] = (r << 16) | (g << 8) | bl;
                        abuf[idx] = 255;
                    } else if (abuf[idx] == 0) {
                        cbuf[idx] = (r << 16) | (g << 8) | bl;
                        abuf[idx] = static_cast<uint8_t>(p.color.a);
                    } else {
                        const uint32_t al = static_cast<uint32_t>(p.color.a);
                        const uint32_t old = cbuf[idx];
                        const uint32_t orr = (old >> 16) & 255, og = (old >> 8) & 255, ob = old & 255;
                        cbuf[idx] = (((r * al + orr * (255 - al)) / 255) << 16) | (((g * al + og * (255 - al)) / 255) << 8)
                                | ((bl * al + ob * (255 - al)) / 255);
                        abuf[idx] = static_cast<uint8_t>(abuf[idx] + (255 - abuf[idx]) * al / 255);
                    }
                }
            }
        }
    };
    // Bands of rows are independent, so a big figure is split across cores; a small one is not worth the threads.
    if (static_cast<long>(sw) * sh > kParallelSamples) {
        parallelFor(0, sh, drawRows);
    } else {
        drawRows(0, sh);
    }

    out.x0 = x0;
    out.y0 = y0;
    out.w = x1 - x0;
    out.h = y1 - y0;
    out.invZ.clear();
    if (out.keepDepth || clip.depthOnly) {
        // The nearest solid surface in each pixel (see-through glass does not write depth).
        out.invZ.assign(static_cast<size_t>(out.w) * out.h, 0.0f);
        for (int y = 0; y < out.h; y++) {
            for (int x = 0; x < out.w; x++) {
                float nearest = 0.0f;
                for (int sy = 0; sy < ss; sy++) {
                    const float* row = &zbuf[static_cast<size_t>(y * ss + sy) * sw + static_cast<size_t>(x) * ss];
                    for (int sx = 0; sx < ss; sx++) {
                        nearest = std::max(nearest, row[sx]);
                    }
                }
                out.invZ[static_cast<size_t>(y) * out.w + x] = nearest;
            }
        }
    }
    if (clip.depthOnly) {
        out.rgba.clear();
        return std::any_of(out.invZ.begin(), out.invZ.end(), [](float z) { return z > 0; });
    }
    out.rgba.assign(static_cast<size_t>(out.w) * out.h, 0u);
    std::atomic<bool> any{false};
    auto resolveRows = [&](int rowBegin, int rowEnd) {
    bool found = false;
    for (int y = rowBegin; y < rowEnd; y++) {
        for (int x = 0; x < out.w; x++) {
            if (ss == 2) {
                // Most of the box is empty: skip a pixel whose four samples are all uncovered in one test.
                const size_t i0 = static_cast<size_t>(y * 2) * sw + x * 2;
                if ((abuf[i0] | abuf[i0 + 1] | abuf[i0 + sw] | abuf[i0 + sw + 1]) == 0) {
                    continue;
                }
            }
            uint32_t ra = 0, ga = 0, ba = 0, asum = 0;
            for (int sy = 0; sy < ss; sy++) {
                for (int sx = 0; sx < ss; sx++) {
                    const size_t idx = static_cast<size_t>(y * ss + sy) * sw + x * ss + sx;
                    const uint32_t al = abuf[idx];
                    if (al == 0) {
                        continue;
                    }
                    const uint32_t c = cbuf[idx];
                    ra += ((c >> 16) & 255) * al;
                    ga += ((c >> 8) & 255) * al;
                    ba += (c & 255) * al;
                    asum += al;
                }
            }
            if (asum == 0) {
                continue;
            }
            const uint32_t r = ra / asum, g = ga / asum, b = ba / asum;
            const uint32_t alpha = asum / static_cast<uint32_t>(ss * ss);
            out.rgba[static_cast<size_t>(y) * out.w + x] = (alpha << 24) | (b << 16) | (g << 8) | r;
            found = true;
        }
    }
    if (found) {
        any = true;
    }
    };
    if (static_cast<long>(sw) * sh > kParallelSamples) {
        parallelFor(0, out.h, resolveRows);
    } else {
        resolveRows(0, out.h);
    }
    return any.load();
}

std::vector<std::pair<double, double>> visibleRuns(const RasterOut& out, double x0, double y0, double iz0, double x1,
                                                   double y1, double iz1) {
    std::vector<std::pair<double, double>> runs;
    const double len = std::hypot(x1 - x0, y1 - y0);
    const int steps = std::max(1, static_cast<int>(std::ceil(len)));
    const bool haveDepth = out.invZ.size() == static_cast<size_t>(out.w) * out.h && out.w > 0;
    // The line starts on the figure's own surface (the laser's lens): a few per cent of slack keeps it from
    // flickering against the face it leaves.
    constexpr double kSlack = 1.04;
    double runStart = -1;
    for (int i = 0; i <= steps; i++) {
        const double t = static_cast<double>(i) / steps;
        const int px = static_cast<int>(std::floor(x0 + (x1 - x0) * t)) - out.x0;
        const int py = static_cast<int>(std::floor(y0 + (y1 - y0) * t)) - out.y0;
        bool shown = true;
        if (haveDepth && px >= 0 && py >= 0 && px < out.w && py < out.h) {
            const double iz = iz0 + (iz1 - iz0) * t;
            shown = iz * kSlack >= out.invZ[static_cast<size_t>(py) * out.w + px];
        }
        if (shown && runStart < 0) {
            runStart = t;
        } else if (!shown && runStart >= 0) {
            runs.emplace_back(runStart, static_cast<double>(i - 1) / steps);
            runStart = -1;
        }
    }
    if (runStart >= 0) {
        runs.emplace_back(runStart, 1.0);
    }
    return runs;
}

void fogPixels(std::vector<uint32_t>& rgba, double amount, uint8_t fogR, uint8_t fogG, uint8_t fogB) {
    const int k = static_cast<int>(std::lround(std::max(0.0, std::min(1.0, amount)) * 256));
    if (k <= 0) {
        return;
    }
    const int keep = 256 - k;
    for (uint32_t& px : rgba) {
        if ((px >> 24) == 0) {
            continue;
        }
        const uint32_t r = ((px & 0xFF) * keep + fogR * k) >> 8;
        const uint32_t g = (((px >> 8) & 0xFF) * keep + fogG * k) >> 8;
        const uint32_t b = (((px >> 16) & 0xFF) * keep + fogB * k) >> 8;
        px = (px & 0xFF000000u) | (b << 16) | (g << 8) | r;
    }
}

} // namespace m3
