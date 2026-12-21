#pragma once

// Load-time clean-up of the MHSK body: bind weights, normals, curvature, painted skin and eyes. Everything works in
// bind space (metres, +y forward, +z up) and runs once per process, so it costs nothing per frame.
// Included by SoldierSkin.h, which defines SkinVert.
#include "core/Rgba.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <vector>

namespace w3d::soldierdetail {

using P3 = std::array<float, 3>;
using Key = std::array<int, 3>;
inline P3 sub(P3 a, P3 b) { return {a[0]-b[0], a[1]-b[1], a[2]-b[2]}; }
inline P3 madd(P3 a, P3 b, float k) { return {a[0]+b[0]*k, a[1]+b[1]*k, a[2]+b[2]*k}; }
inline float dot(P3 a, P3 b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; }
inline P3 cross(P3 a, P3 b) { return {a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]}; }
inline P3 unit(P3 a, P3 fallback) {
    const float l = std::sqrt(dot(a, a));
    return l > 1e-12f ? P3{a[0]/l, a[1]/l, a[2]/l} : fallback;
}
inline P3 at(const SkinVert& v) { return {v.x, v.y, v.z}; }
inline P3 normal(const SkinVert& v) { return {v.nx, v.ny, v.nz}; }
inline void setNormal(SkinVert& v, P3 n) { v.nx = n[0]; v.ny = n[1]; v.nz = n[2]; }
inline Key key(P3 p) {
    return {int(std::lround(p[0]*20000)), int(std::lround(p[1]*20000)), int(std::lround(p[2]*20000))};
}
inline float smooth(float a, float b, float t) {
    t = std::clamp((t-a)/(b-a), 0.f, 1.f);
    return t*t*(3-2*t);
}
inline int region(const SkinVert& v) { return int(v.mat + .5f) / 128; }
inline bool fabric(const SkinVert& v) { return int(v.mat + .5f) % 64 == kFabric; }

// Keep the four strongest influences, strongest order preserved for equal weights, and renormalise.
inline void setWeights(SkinVert& v, std::vector<std::pair<int, float>> in) {
    std::vector<std::pair<int, float>> sum;
    for (const auto& [bone, w] : in) {
        if (w <= 0) continue;
        auto it = std::find_if(sum.begin(), sum.end(), [&, b = bone](const auto& s) { return s.first == b; });
        if (it == sum.end()) sum.push_back({bone, w});
        else it->second += w;
    }
    std::stable_sort(sum.begin(), sum.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    if (sum.size() > 4) sum.resize(4);
    float total = 0;
    for (const auto& s : sum) total += s.second;
    if (total <= 0) return;
    for (size_t i = 0; i < 4; ++i) {
        v.bone[i] = i < sum.size() ? uint8_t(sum[i].first) : 0;
        v.weight[i] = i < sum.size() ? sum[i].second / total : 0;
    }
}

// The export left up to half the weight of the fingertips, face and sleeves on the root bone. They stayed behind
// when the arm or head moved, which drew the fingertips out into spikes (#1156). Nothing up there belongs to the root.
inline void dropRootWeights(std::vector<SkinVert>& body) {
    for (auto& v : body) {
        const bool head = v.z > 1.42f, shoulders = v.z > 1.25f;
        const bool arm = std::abs(v.x) > .24f && v.z > .9f;
        if (!head && !shoulders && !arm) continue;
        std::vector<std::pair<int, float>> keep;
        float root = 0;
        for (int i = 0; i < 4; ++i) {
            if (v.bone[i] == 0) root += v.weight[i];
            else if (v.weight[i] > 0) keep.push_back({v.bone[i], v.weight[i]});
        }
        if (root <= 0) continue;
        if (keep.empty()) keep.push_back({head ? 2 : arm ? (v.x > 0 ? 5 : 8) : 1, 1.f});
        setWeights(v, keep);
    }
}

// Rounded equipment was exported with one normal per triangle, and tailoring moves cloth without turning its normals.
// Rebuild both from the triangles, keeping edges sharper than about 50 degrees. Skin and gloves keep the source's.
inline void creaseNormals(std::vector<SkinVert>& body) {
    struct Face { P3 n; float area; };
    std::vector<Face> faces(body.size()/3);
    std::map<std::pair<Key, int>, std::vector<size_t>> around;
    auto surface = [](const SkinVert& v) { return int(v.mat + .5f); };
    for (size_t f = 0; f < faces.size(); ++f) {
        const auto* t = &body[3*f];
        P3 n = cross(sub(at(t[1]), at(t[0])), sub(at(t[2]), at(t[0])));
        const P3 stored = madd(madd(normal(t[0]), normal(t[1]), 1), normal(t[2]), 1);
        if (dot(n, stored) < 0) n = {-n[0], -n[1], -n[2]};
        faces[f] = {unit(n, normal(t[0])), std::sqrt(dot(n, n))};
        for (int k = 0; k < 3; ++k) around[{key(at(t[k])), surface(t[k])}].push_back(f);
    }
    for (size_t f = 0; f < faces.size(); ++f) {
        auto* t = &body[3*f];
        const bool flat = dot(normal(t[0]), normal(t[1])) > .99999f && dot(normal(t[0]), normal(t[2])) > .99999f;
        const int joint = t[0].bone[0];
        const bool limb = fabric(t[0]) && region(t[0]) < 2 && joint >= 3;
        if (!flat && !limb) continue;
        for (int k = 0; k < 3; ++k) {
            P3 sum{};
            for (size_t other : around[{key(at(t[k])), surface(t[k])}])
                if (dot(faces[f].n, faces[other].n) > .64f) sum = madd(sum, faces[other].n, faces[other].area);
            setNormal(t[k], unit(sum, faces[f].n));
        }
    }
}

// The parts whose outline is seen close up: face and head, gloves, helmet shell.
inline bool rounded(const SkinVert* t) {
    for (int k = 0; k < 3; ++k) {
        const int r = region(t[k]), b = t[k].bone[0];
        const bool head = b == 2 && t[k].z > 1.42f && (r == 5 || r == 3 || r == 0);
        const bool glove = r == 4 && !fabric(t[k]) && (b == 5 || b == 8);
        if (!head && !glove) return false;
    }
    return true;
}

// Split each of those triangles in four and push the new points onto the curve its normals describe (Phong
// tessellation). An edge bends only where two such faces meet smoothly, and both use the same normals, so no gap opens.
inline void roundOff(std::vector<SkinVert>& body) {
    struct Edge { P3 lo{}, hi{}, firstFace{}; int faces = 0; bool smooth = true; };
    std::map<std::pair<Key, Key>, Edge> edges;
    auto faceNormal = [](const SkinVert* t) {
        const P3 n = unit(cross(sub(at(t[1]), at(t[0])), sub(at(t[2]), at(t[0]))), normal(t[0]));
        return dot(n, normal(t[0])) < 0 ? P3{-n[0], -n[1], -n[2]} : n;
    };
    for (size_t i = 0; i + 2 < body.size(); i += 3) {
        const auto* t = &body[i];
        if (!rounded(t)) continue;
        const P3 n = faceNormal(t);
        for (int k = 0; k < 3; ++k) {
            const auto *a = t + k, *b = t + (k+1)%3;
            if (key(at(*b)) < key(at(*a))) std::swap(a, b);
            Edge& e = edges[{key(at(*a)), key(at(*b))}];
            if (e.faces++ == 0) e.firstFace = n;
            else e.smooth = e.smooth && dot(e.firstFace, n) > .5f;
            e.lo = madd(e.lo, normal(*a), 1);
            e.hi = madd(e.hi, normal(*b), 1);
        }
    }
    auto middle = [&](const SkinVert& p, const SkinVert& q) {
        const bool swap = key(at(q)) < key(at(p));
        const SkinVert &a = swap ? q : p, &b = swap ? p : q;
        SkinVert v = a;
        P3 m = madd(at(a), sub(at(b), at(a)), .5f);
        const Edge& e = edges.at({key(at(a)), key(at(b))});
        if (e.faces == 2 && e.smooth) {
            const P3 na = unit(e.lo, normal(a)), nb = unit(e.hi, normal(b));
            const float da = dot(sub(m, at(a)), na), db = dot(sub(m, at(b)), nb);
            P3 push = madd(madd({}, na, -.375f*da), nb, -.375f*db);
            const float l = std::sqrt(dot(push, push));
            m = madd(m, push, l > .004f ? .004f/l : 1);
        }
        v.x = m[0]; v.y = m[1]; v.z = m[2];
        setNormal(v, unit(madd(normal(a), normal(b), 1), normal(a)));
        std::vector<std::pair<int, float>> w;
        for (int k = 0; k < 4; ++k) {
            w.push_back({a.bone[k], a.weight[k]*.5f});
            w.push_back({b.bone[k], b.weight[k]*.5f});
        }
        setWeights(v, w);
        return v;
    };
    std::vector<SkinVert> out;
    out.reserve(body.size() + 9*2000);
    for (size_t i = 0; i + 2 < body.size(); i += 3) {
        const SkinVert a = body[i], b = body[i+1], c = body[i+2];
        if (!rounded(&body[i])) {
            out.insert(out.end(), {a, b, c});
            continue;
        }
        const SkinVert ab = middle(a, b), bc = middle(b, c), ca = middle(c, a);
        out.insert(out.end(), {a, ab, ca, ab, b, bc, ca, bc, c, ab, bc, ca});
    }
    body.swap(out);
}

// Skin tone over the face, as a multiplier of the soldier's own skin colour (so it suits every tone). Landmarks were
// read off the mesh: eyes z 1.547, nose tip 1.510, mouth 1.494, chin 1.45.
inline P3 skinPaint(P3 p, P3 n) {
    P3 c{1, 1, 1};
    const float ax = std::abs(p[0]);
    auto blend = [&](float amount, P3 to) {
        for (int i = 0; i < 3; ++i) c[i] *= 1 + (to[i]-1)*std::clamp(amount, 0.f, 1.f);
    };
    auto spot = [&](float x, float z, float sx, float sz) {
        return std::exp(-.5f*((ax-x)*(ax-x)/(sx*sx) + (p[2]-z)*(p[2]-z)/(sz*sz)));
    };
    if (p[1] > .085f) {
        const float lips = smooth(.027f, .019f, ax) * smooth(.012f, .007f, std::abs(p[2]-1.4905f));
        blend(spot(.045f, 1.522f, .015f, .013f) + spot(0, 1.511f, .010f, .009f), {.98f, .87f, .84f});
        blend(smooth(1.508f, 1.488f, p[2]) * (1-lips), {.86f, .87f, .89f});                 // shaved jaw
        blend(lips, {.86f, .64f, .62f});
        blend(smooth(.026f, .018f, ax) * spot(ax, 1.494f, 1, .0025f), {.55f, .45f, .45f}); // between the lips
        blend(spot(.008f, 1.503f, .004f, .003f), {.55f, .48f, .46f});                       // nostrils
        blend(spot(.033f, 1.547f, .015f, .008f), {.68f, .58f, .57f});                       // eye sockets
        blend(smooth(.010f, .017f, ax) * smooth(.054f, .044f, ax)
              * spot(ax, 1.562f - 1.2f*std::max(0.f, ax-.036f), 1, .0035f), {.42f, .36f, .33f}); // eyebrows
    }
    blend(smooth(1.572f, 1.602f, p[2]), {.62f, .60f, .60f});   // under the helmet's rim
    blend(smooth(.25f, .85f, -n[2]), {.68f, .64f, .63f});      // under the jaw and nose
    return c;
}

// Baked shade for creases the renderer's light cannot reach, and wear near the ground.
inline void paint(std::vector<SkinVert>& body) {
    for (auto& v : body) {
        const int r = region(v);
        if (r > 5) continue;
        P3 c{1, 1, 1};
        if (r == 5) {
            c = skinPaint(at(v), normal(v));
        } else {
            float k = 1 - .28f*smooth(.2f, .9f, -v.nz);
            k *= 1 - .3f*smooth(.07f, .02f, std::abs(v.x))*smooth(.90f, .84f, v.z)*smooth(.72f, .80f, v.z);  // crotch
            if (r == 0) k *= 1 - .3f*smooth(.05f, .02f, std::hypot(std::abs(v.x)-.175f, v.z-1.255f));         // armpits
            if (v.z < .3f) k *= .74f + .26f*smooth(0, .14f, v.z);
            c = {k, k, k};
        }
        v.r = uint8_t(std::lround(std::clamp(v.r*c[0], 0.f, 255.f)));
        v.g = uint8_t(std::lround(std::clamp(v.g*c[1], 0.f, 255.f)));
        v.b = uint8_t(std::lround(std::clamp(v.b*c[2], 0.f, 255.f)));
    }
}

// The source mesh has open eye sockets and no eyes. Fill each with the front of an eyeball.
// Region 6 vertices carry their own colour in both renderers.
inline void addEyes(std::vector<SkinVert>& body) {
    struct Ring { float angle; RGBA colour; };
    const RGBA pupil(10, 9, 9), iris(74, 52, 36), limbal(38, 28, 22), white(196, 186, 178), corner(150, 118, 108);
    const Ring rings[] = {{0, pupil}, {.17f, pupil}, {.17f, iris}, {.40f, iris}, {.47f, limbal},
                          {.52f, white}, {.95f, white}, {1.5f, corner}};
    constexpr int sides = 14;
    constexpr float radius = .0132f;
    for (float cx : {-.0335f, .0335f}) {
        auto vertex = [&](const Ring& ring, int i) {
            const float a = i*(6.2831853f/sides), s = std::sin(ring.angle);
            const P3 n{s*std::cos(a), std::cos(ring.angle), s*std::sin(a)};
            return SkinVert{cx + radius*n[0], .1255f + radius*n[1], 1.547f + radius*n[2], n[0], n[1], n[2],
                            ring.colour.r, ring.colour.g, ring.colour.b, 255, float(6*128), {2, 0, 0, 0}, {1, 0, 0, 0}};
        };
        for (size_t k = 1; k < sizeof(rings)/sizeof(rings[0]); ++k) {
            if (rings[k].angle == rings[k-1].angle) continue;   // a hard colour edge
            for (int i = 0; i < sides; ++i) {
                const auto a = vertex(rings[k-1], i), b = vertex(rings[k-1], i+1);
                const auto c = vertex(rings[k], i+1), d = vertex(rings[k], i);
                if (k > 1) body.insert(body.end(), {a, c, b});
                body.insert(body.end(), {a, d, c});
            }
        }
    }
}

// MHSK v1 has one rigid hand per wrist. Share its distal vertices with the two virtual finger joints along the bind
// palm axis, easing across each knuckle so a curled finger bends instead of shearing. The virtual joints coincide
// with the wrist transform whenever the hand is open.
inline void splitFingers(std::vector<SkinVert>& body) {
    for (auto& v : body) {
        const float along = .8f*(v.y - .176f) - .6f*(v.z - 1.063f);
        const float curl = smooth(.070f, .086f, along), tip = smooth(.110f, .126f, along);
        if (curl <= 0) continue;
        std::vector<std::pair<int, float>> w;
        bool hand = false;
        for (int i = 0; i < 4; ++i) {
            const int b = v.bone[i];
            if (b != 5 && b != 8) {
                w.push_back({b, v.weight[i]});
                continue;
            }
            hand = hand || v.weight[i] > 0;
            const int finger = kBindBones + (b == 8 ? 2 : 0);
            w.push_back({b, v.weight[i]*(1-curl)});
            w.push_back({finger, v.weight[i]*curl*(1-tip)});
            w.push_back({finger + 1, v.weight[i]*curl*tip});
        }
        if (hand) setWeights(v, w);
    }
}

} // namespace w3d::soldierdetail
