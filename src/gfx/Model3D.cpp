#include "gfx/Model3D.h"

#include <algorithm>
#include <cmath>

namespace m3 {

V3 cross(V3 a, V3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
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
    if (gloss > 0 && p.gloss == 0) {
        p.gloss = gloss;
    }
    if (pattern != 0) {
        p.pattern = pattern;
        p.color2 = patternA;
        p.color3 = patternB;
    }
    polys.push_back(p);
}

void Model::box(V3 mn, V3 mx, RGBA c, int layer) {
    if (bevel > 0) {
        const double b = std::min(bevel, std::min({mx.x - mn.x, mx.y - mn.y, mx.z - mn.z}) / 3.0);
        if (b > bevel * 0.2) {
            bevelBox(mn, mx, b, c, layer);
            return;
        }
    }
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
    local.bevel = bevel;
    local.box({-half.x, -half.y, -half.z}, {half.x, half.y, half.z}, c, layer);
    for (Poly3& p : local.polys) {
        for (int i = 0; i < p.n; i++) {
            p.p[i] = rot.mul(p.p[i]) + center;
            p.vn[i] = rot.mul(p.vn[i]);
        }
        p.normal = rot.mul(p.normal);
        add(p);
    }
}

void Model::bevelBox(V3 mn, V3 mx, double b, RGBA c, int layer) {
    const double lo[3] = {mn.x, mn.y, mn.z}, hi[3] = {mx.x, mx.y, mx.z};
    // The point of corner (sx, sy, sz) that lies on the face square to `axis`: on that face, pulled in by b along
    // the other two axes.
    auto pt = [&](int s[3], int axis) {
        double q[3];
        for (int k = 0; k < 3; k++) {
            q[k] = s[k] > 0 ? hi[k] : lo[k];
            if (k != axis) {
                q[k] += s[k] > 0 ? -b : b;
            }
        }
        return V3{q[0], q[1], q[2]};
    };
    auto axisN = [](int axis, int sign) {
        V3 n{0, 0, 0};
        (axis == 0 ? n.x : axis == 1 ? n.y : n.z) = sign;
        return n;
    };
    auto emit = [&](int n, const V3* p, const V3* vn) {
        Poly3 q;
        q.n = n;
        V3 avg{0, 0, 0}, mid{0, 0, 0};
        for (int i = 0; i < n; i++) {
            q.p[i] = p[i];
            q.vn[i] = vn[i];
            avg = avg + vn[i];
            mid = mid + p[i];
        }
        q.normal = normalized(avg);
        // Wind counter-clockwise seen from outside (the side the normal points to).
        const V3 f = cross(p[1] - p[0], p[2] - p[0]);
        if (dot(f, q.normal) < 0) {
            for (int i = 0; i < n / 2; i++) {
                std::swap(q.p[i], q.p[n - 1 - i]);
                std::swap(q.vn[i], q.vn[n - 1 - i]);
            }
        }
        q.smooth = true;
        q.color = c;
        q.layer = layer;
        add(q);
    };
    // Six faces.
    for (int axis = 0; axis < 3; axis++) {
        const int u = (axis + 1) % 3, v = (axis + 2) % 3;
        for (int sign = -1; sign <= 1; sign += 2) {
            const int su[4] = {-1, 1, 1, -1}, sv[4] = {-1, -1, 1, 1};
            V3 p[4], vn[4];
            for (int i = 0; i < 4; i++) {
                int s[3];
                s[axis] = sign;
                s[u] = su[i];
                s[v] = sv[i];
                p[i] = pt(s, axis);
                vn[i] = axisN(axis, sign);
            }
            emit(4, p, vn);
        }
    }
    // Twelve edge chamfers: between the faces square to axes a and b2, running along the third.
    for (int a = 0; a < 3; a++) {
        const int b2 = (a + 1) % 3, run = (a + 2) % 3;
        for (int sa = -1; sa <= 1; sa += 2) {
            for (int sb = -1; sb <= 1; sb += 2) {
                int s0[3], s1[3];
                s0[a] = s1[a] = sa;
                s0[b2] = s1[b2] = sb;
                s0[run] = -1;
                s1[run] = 1;
                const V3 p[4] = {pt(s0, a), pt(s1, a), pt(s1, b2), pt(s0, b2)};
                const V3 vn[4] = {axisN(a, sa), axisN(a, sa), axisN(b2, sb), axisN(b2, sb)};
                emit(4, p, vn);
            }
        }
    }
    // Eight corner triangles.
    for (int k = 0; k < 8; k++) {
        int s[3] = {k & 1 ? 1 : -1, k & 2 ? 1 : -1, k & 4 ? 1 : -1};
        const V3 p[3] = {pt(s, 0), pt(s, 1), pt(s, 2)};
        const V3 vn[3] = {axisN(0, s[0]), axisN(1, s[1]), axisN(2, s[2])};
        emit(3, p, vn);
    }
}

void Model::ellipsoid(V3 c, V3 r, int nLon, int nLat, RGBA col, double lat0, double lat1, int layer) {
    nLon *= detail;
    nLat *= detail;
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
            p.layer = layer;
            add(p);
        }
    }
}

void Model::cylinder(V3 a, V3 b, double ra, double rb, int n, RGBA c, int layer, bool caps) {
    n *= detail;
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
            const std::vector<V3>& ring = end == 0 ? ca : cb;
            if (n > 6) {
                // A fan of slices from the centre, so the cap meets every side exactly.
                const V3 centre = end == 0 ? a : b;
                for (int i = 0; i < n; i++) {
                    Poly3 p;
                    p.n = 3;
                    p.p[0] = centre;
                    p.p[1] = ring[static_cast<size_t>(i)];
                    p.p[2] = ring[static_cast<size_t>((i + 1) % n)];
                    p.normal = end == 0 ? axis * -1.0 : axis;
                    p.color = c;
                    p.layer = layer;
                    add(p);
                }
                continue;
            }
            Poly3 p;
            p.n = n;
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

void Model::prism(const std::vector<std::pair<double, double>>& in, double x0, double x1, RGBA c, int layer) {
    const size_t n = in.size();
    if (n < 3) {
        return;
    }
    // Make the outline counter-clockwise in (z, y) - seen from +x - so the triangulation and normals agree.
    std::vector<std::pair<double, double>> pts(in);
    double area = 0;
    for (size_t i = 0; i < n; i++) {
        const auto& p = pts[i];
        const auto& q = pts[(i + 1) % n];
        area += p.second * q.first - q.second * p.first;   // z * y' - z' * y
    }
    if (area < 0) {
        std::reverse(pts.begin(), pts.end());
    }
    auto P = [&](size_t i, double x) { return V3{x, pts[i].first, pts[i].second}; };
    // Side walls. The outward normal of edge i (in z, y): rotate the edge direction clockwise.
    std::vector<V3> en(n);
    for (size_t i = 0; i < n; i++) {
        const auto& p = pts[i];
        const auto& q = pts[(i + 1) % n];
        const double dz = q.second - p.second, dy = q.first - p.first;
        en[i] = normalized(V3{0, -dz, dy});
    }
    for (size_t i = 0; i < n; i++) {
        const size_t j = (i + 1) % n;
        const V3 nPrev = en[(i + n - 1) % n], nNext = en[j];
        // Corner normals: blended with the neighbouring edge when the bend is gentle (under ~35 degrees).
        const V3 ni = dot(nPrev, en[i]) > 0.82 ? normalized(nPrev + en[i]) : en[i];
        const V3 nj = dot(nNext, en[i]) > 0.82 ? normalized(nNext + en[i]) : en[i];
        Poly3 s = makeQuad(P(i, x0), P(j, x0), P(j, x1), P(i, x1), en[i], c, layer);
        s.smooth = true;
        s.vn[0] = s.vn[3] = ni;
        s.vn[1] = s.vn[2] = nj;
        add(s);
    }
    // Faces: ear clipping on the counter-clockwise outline.
    std::vector<size_t> idx(n);
    for (size_t i = 0; i < n; i++) {
        idx[i] = i;
    }
    auto cr = [&](size_t a, size_t b, size_t d) {
        const double az = pts[a].second, ay = pts[a].first;
        return (pts[b].second - az) * (pts[d].first - ay) - (pts[b].first - ay) * (pts[d].second - az);
    };
    auto inside = [&](size_t a, size_t b, size_t d, size_t p) {
        return cr(a, b, p) >= 0 && cr(b, d, p) >= 0 && cr(d, a, p) >= 0;
    };
    int guard = 0;
    while (idx.size() > 3 && guard++ < 4000) {
        bool cut = false;
        for (size_t k = 0; k < idx.size(); k++) {
            const size_t a = idx[(k + idx.size() - 1) % idx.size()], b = idx[k], d = idx[(k + 1) % idx.size()];
            if (cr(a, b, d) <= 1e-12) {
                continue;
            }
            bool ear = true;
            for (size_t m : idx) {
                if (m != a && m != b && m != d && inside(a, b, d, m)) {
                    ear = false;
                    break;
                }
            }
            if (!ear) {
                continue;
            }
            Poly3 r = makeQuad(P(a, x1), P(b, x1), P(d, x1), P(d, x1), {1, 0, 0}, c, layer);
            r.n = 3;
            add(r);
            Poly3 l = makeQuad(P(d, x0), P(b, x0), P(a, x0), P(a, x0), {-1, 0, 0}, c, layer);
            l.n = 3;
            add(l);
            idx.erase(idx.begin() + static_cast<long>(k));
            cut = true;
            break;
        }
        if (!cut) {
            break;   // degenerate outline: leave the rest open rather than loop
        }
    }
    if (idx.size() == 3) {
        Poly3 r = makeQuad(P(idx[0], x1), P(idx[1], x1), P(idx[2], x1), P(idx[2], x1), {1, 0, 0}, c, layer);
        r.n = 3;
        add(r);
        Poly3 l = makeQuad(P(idx[2], x0), P(idx[1], x0), P(idx[0], x0), P(idx[0], x0), {-1, 0, 0}, c, layer);
        l.n = 3;
        add(l);
    }
}

void Model::quad(V3 a, V3 b, V3 c, V3 d, RGBA col, int layer, bool twoSided, bool emissive) {
    Poly3 p = makeQuad(a, b, c, d, cross(b - a, d - a), col, layer);
    p.twoSided = twoSided;
    p.emissive = emissive;
    add(p);
}

void Model::face(int n, const V3* p, const V3* vn, RGBA col, int layer) {
    Poly3 q;
    q.n = std::max(3, std::min(6, n));
    V3 sum{0, 0, 0};
    for (int i = 0; i < q.n; i++) {
        q.p[i] = p[i];
        q.vn[i] = vn[i];
        sum = sum + vn[i];
    }
    q.normal = normalized(sum);
    q.smooth = true;
    q.color = col;
    q.layer = layer;
    add(q);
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
        double shade[3] = {1.0, 1.0, 1.0};
        if (!p.emissive) {
            double d = p.twoSided ? std::fabs(dot(nrm, L)) : std::max(0.0, dot(nrm, L));
            for (int k = 0; k < 3; k++) {
                shade[k] = (light.ambient * light.ambCol[k] + (1.15 - light.ambient) * d * light.key[k]) * light.brightness;
            }
        }
        Poly2 q;
        q.n = cnt;
        for (int i = 0; i < cnt; i++) {
            V3 s = project(poly[i], cam);
            q.x[i] = s.x;
            q.y[i] = s.y;
        }
        q.color = RGBA(static_cast<int>(p.color.r * shade[0]), static_cast<int>(p.color.g * shade[1]),
                       static_cast<int>(p.color.b * shade[2]), p.color.a);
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

bool lightsMatch(const Light& a, const Light& b) {
    constexpr double eps = 1e-3;   // a quarter of one 8-bit step on a fully lit surface
    auto near = [](double x, double y) { return std::fabs(x - y) <= eps; };
    for (int i = 0; i < 3; ++i) {
        if (!near(a.key[i], b.key[i]) || !near(a.ambCol[i], b.ambCol[i])) return false;
    }
    return near(a.dir.x, b.dir.x) && near(a.dir.y, b.dir.y) && near(a.dir.z, b.dir.z) && near(a.ambient, b.ambient)
           && near(a.brightness, b.brightness) && near(a.flash, b.flash) && a.perPixel == b.perPixel;
}

} // namespace m3
