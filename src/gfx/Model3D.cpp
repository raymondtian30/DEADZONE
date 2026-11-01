#include "gfx/Model3D.h"

#include <algorithm>
#include <cmath>

namespace m3 {

V3 cross(V3 a, V3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

double length(V3 v) { return std::sqrt(dot(v, v)); }

V3 normalized(V3 v) {
    double l = length(v);
    return l < 1e-12 ? V3{0, 0, 0} : v * (1.0 / l);
}

V3 Mat3::mul(V3 v) const {
    return {m[0] * v.x + m[1] * v.y + m[2] * v.z, m[3] * v.x + m[4] * v.y + m[5] * v.z,
            m[6] * v.x + m[7] * v.y + m[8] * v.z};
}

Mat3 Mat3::operator*(const Mat3& o) const {
    Mat3 r;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            r.m[i * 3 + j] = m[i * 3] * o.m[j] + m[i * 3 + 1] * o.m[3 + j] + m[i * 3 + 2] * o.m[6 + j];
        }
    }
    return r;
}

// Positive rotX tips +z toward -y (the muzzle drops); positive rotY turns +z toward +x.
Mat3 Mat3::rotX(double a) {
    Mat3 r;
    double c = std::cos(a), s = std::sin(a);
    r.m[4] = c;  r.m[5] = s;
    r.m[7] = -s; r.m[8] = c;
    return r;
}

Mat3 Mat3::rotY(double a) {
    Mat3 r;
    double c = std::cos(a), s = std::sin(a);
    r.m[0] = c;  r.m[2] = s;
    r.m[6] = -s; r.m[8] = c;
    return r;
}

Mat3 Mat3::rotZ(double a) {
    Mat3 r;
    double c = std::cos(a), s = std::sin(a);
    r.m[0] = c;  r.m[1] = -s;
    r.m[3] = s;  r.m[4] = c;
    return r;
}

Mat3 Mat3::scale(double sx, double sy, double sz) {
    Mat3 r;
    r.m[0] = sx;
    r.m[4] = sy;
    r.m[8] = sz;
    return r;
}

namespace {

Poly3 makeQuad(V3 a, V3 b, V3 c, V3 d, V3 outward, RGBA col, int layer) {
    Poly3 p;
    p.n = 4;
    p.p[0] = a;
    p.p[1] = b;
    p.p[2] = c;
    p.p[3] = d;
    p.normal = normalized(outward);
    p.color = col;
    p.layer = layer;
    return p;
}

} // namespace

void Model::add(Poly3 p) {
    for (int i = 0; i < p.n; i++) {
        p.uv[i] = p.p[i];
    }
    if (pattern != 0) {
        p.pattern = pattern;
        p.color2 = patternA;
        p.color3 = patternB;
    }
    polys.push_back(p);
}

void Model::box(V3 mn, V3 mx, RGBA c, int layer) {
    const V3 p000{mn.x, mn.y, mn.z}, p100{mx.x, mn.y, mn.z}, p110{mx.x, mx.y, mn.z}, p010{mn.x, mx.y, mn.z};
    const V3 p001{mn.x, mn.y, mx.z}, p101{mx.x, mn.y, mx.z}, p111{mx.x, mx.y, mx.z}, p011{mn.x, mx.y, mx.z};
    add(makeQuad(p001, p101, p111, p011, {0, 0, 1}, c, layer));    // front (+z)
    add(makeQuad(p100, p000, p010, p110, {0, 0, -1}, c, layer));   // back
    add(makeQuad(p101, p100, p110, p111, {1, 0, 0}, c, layer));    // right
    add(makeQuad(p000, p001, p011, p010, {-1, 0, 0}, c, layer));   // left
    add(makeQuad(p011, p111, p110, p010, {0, 1, 0}, c, layer));    // top
    add(makeQuad(p000, p100, p101, p001, {0, -1, 0}, c, layer));   // bottom
}

void Model::boxRot(V3 center, V3 half, const Mat3& rot, RGBA c, int layer) {
    Model local;
    local.box({-half.x, -half.y, -half.z}, {half.x, half.y, half.z}, c, layer);
    for (Poly3& p : local.polys) {
        for (int i = 0; i < p.n; i++) {
            p.p[i] = rot.mul(p.p[i]) + center;
        }
        p.normal = rot.mul(p.normal);
        add(p);
    }
}

void Model::ellipsoid(V3 c, V3 r, int nLon, int nLat, RGBA col, double lat0, double lat1) {
    auto at = [&](int i, int j, V3* nrm) {
        const double lon = 6.283185307179586 * i / nLon;
        const double lat = lat0 + (lat1 - lat0) * j / nLat;
        const V3 u{std::cos(lat) * std::sin(lon), std::sin(lat), std::cos(lat) * std::cos(lon)};
        *nrm = normalized({u.x / r.x, u.y / r.y, u.z / r.z});
        return V3{c.x + u.x * r.x, c.y + u.y * r.y, c.z + u.z * r.z};
    };
    for (int j = 0; j < nLat; j++) {
        for (int i = 0; i < nLon; i++) {
            Poly3 p;
            p.n = 4;
            // Counter-clockwise seen from outside, like the box faces.
            p.p[0] = at(i, j, &p.vn[0]);
            p.p[1] = at(i + 1, j, &p.vn[1]);
            p.p[2] = at(i + 1, j + 1, &p.vn[2]);
            p.p[3] = at(i, j + 1, &p.vn[3]);
            p.normal = normalized(p.vn[0] + p.vn[1] + p.vn[2] + p.vn[3]);
            p.smooth = true;
            p.color = col;
            add(p);
        }
    }
}

void Model::cylinder(V3 a, V3 b, double ra, double rb, int n, RGBA c, int layer, bool caps) {
    V3 axis = normalized(b - a);
    V3 up = std::fabs(axis.y) < 0.9 ? V3{0, 1, 0} : V3{1, 0, 0};
    V3 u = normalized(cross(up, axis));
    V3 v = cross(axis, u);
    std::vector<V3> ca(static_cast<size_t>(n)), cb(static_cast<size_t>(n)), nm(static_cast<size_t>(n));
    for (int i = 0; i < n; i++) {
        double t = 6.283185307179586 * i / n;
        V3 d = u * std::cos(t) + v * std::sin(t);
        ca[static_cast<size_t>(i)] = a + d * ra;
        cb[static_cast<size_t>(i)] = b + d * rb;
        nm[static_cast<size_t>(i)] = d;
    }
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        V3 mid = normalized(nm[static_cast<size_t>(i)] + nm[static_cast<size_t>(j)]);
        // Slightly vary the side shade so a round part reads as round.
        Poly3 side = makeQuad(ca[static_cast<size_t>(i)], ca[static_cast<size_t>(j)], cb[static_cast<size_t>(j)],
                              cb[static_cast<size_t>(i)], mid, c, layer);
        side.smooth = true;
        side.vn[0] = side.vn[3] = nm[static_cast<size_t>(i)];
        side.vn[1] = side.vn[2] = nm[static_cast<size_t>(j)];
        add(side);
    }
    if (caps) {
        for (int end = 0; end < 2; end++) {
            Poly3 p;
            p.n = std::min(n, 6);
            const std::vector<V3>& ring = end == 0 ? ca : cb;
            // Cap as a polygon of up to 6 sampled corners (enough for a flat end).
            for (int i = 0; i < p.n; i++) {
                p.p[i] = ring[static_cast<size_t>(i * n / p.n)];
            }
            p.normal = end == 0 ? axis * -1.0 : axis;
            p.color = c;
            p.layer = layer;
            add(p);
        }
    }
}

void Model::quad(V3 a, V3 b, V3 c, V3 d, RGBA col, int layer, bool twoSided, bool emissive) {
    Poly3 p = makeQuad(a, b, c, d, cross(b - a, d - a), col, layer);
    p.twoSided = twoSided;
    p.emissive = emissive;
    add(p);
}

void Model::append(const Model& other) {
    polys.insert(polys.end(), other.polys.begin(), other.polys.end());
}

void Model::appendXf(const Model& other, const Mat3& r, V3 t) {
    for (Poly3 p : other.polys) {
        for (int i = 0; i < p.n; i++) {
            p.p[i] = r.mul(p.p[i]) + t;
            p.vn[i] = r.mul(p.vn[i]);
        }
        p.normal = r.mul(p.normal);
        polys.push_back(p);
    }
}

V3 project(V3 v, const Camera& cam, bool* visible) {
    if (visible) {
        *visible = v.z > cam.nearZ;
    }
    double z = std::max(v.z, cam.nearZ);
    return {cam.cx + cam.f * v.x / z, cam.cy - cam.f * v.y / z, z};
}

void render(const Model& m, const Xform& model, const Camera& cam, const Light& light, std::vector<Poly2>& out) {
    out.clear();
    out.reserve(m.polys.size());
    const V3 L = normalized(light.dir);
    for (const Poly3& p : m.polys) {
        V3 v[8];
        V3 centroid{0, 0, 0};
        for (int i = 0; i < p.n; i++) {
            v[i] = model.apply(p.p[i]);
            centroid = centroid + v[i];
        }
        centroid = centroid * (1.0 / p.n);
        V3 nrm = normalized(model.r.mul(p.normal));
        double facing = dot(nrm, centroid * -1.0);   // the camera sits at the origin
        if (!p.twoSided && facing <= 0) {
            continue;
        }
        // Clip against the near plane (Sutherland-Hodgman, one plane).
        V3 poly[8];
        int cnt = 0;
        for (int i = 0; i < p.n; i++) {
            V3 a = v[i];
            V3 b = v[(i + 1) % p.n];
            bool ain = a.z > cam.nearZ;
            bool bin = b.z > cam.nearZ;
            if (ain && cnt < 8) {
                poly[cnt++] = a;
            }
            if (ain != bin && cnt < 8) {
                double t = (cam.nearZ - a.z) / (b.z - a.z);
                poly[cnt++] = a + (b - a) * t;
            }
        }
        if (cnt < 3) {
            continue;
        }
        double shade = 1.0;
        if (!p.emissive) {
            double d = p.twoSided ? std::fabs(dot(nrm, L)) : std::max(0.0, dot(nrm, L));
            shade = light.ambient + (1.15 - light.ambient) * d;
        }
        shade *= p.emissive ? 1.0 : light.brightness;
        Poly2 q;
        q.n = cnt;
        for (int i = 0; i < cnt; i++) {
            V3 s = project(poly[i], cam);
            q.x[i] = s.x;
            q.y[i] = s.y;
        }
        q.color = RGBA(static_cast<int>(p.color.r * shade), static_cast<int>(p.color.g * shade),
                       static_cast<int>(p.color.b * shade), p.color.a);
        q.depth = centroid.z;
        q.layer = p.layer;
        out.push_back(q);
    }
    std::stable_sort(out.begin(), out.end(), [](const Poly2& a, const Poly2& b) {
        if (a.layer != b.layer) {
            return a.layer < b.layer;
        }
        return a.depth > b.depth;
    });
}

} // namespace m3
