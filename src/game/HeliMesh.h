#pragma once

// C08c: the reinforcement helicopter and its fast ropes as world geometry for the OGRE sink (scene depth hides and
// orders them, as E03 did for doors and pickups). Plain C++: shared by Game::syncDynamicMesh, the Metal fixture
// (--heli-check) and the headless suite. The legacy drawing (GameHeliRender.cpp) stays as it is.
//
// The model's polygons are in game units in the legacy render frame (x right, y up, z forward when the heading is
// the view direction): drawHeli turns them by rotY(heading - view angle), so on the map the model's +z is the
// heading (cos h, sin h) and its +x is (-sin h, cos h), whatever the view.

#include "game/HeliModel.h"
#include "gfx/World3D.h"

#include <cmath>

namespace helimesh {

struct State {
    double x = 0, y = 0, z = 0;   // the model's origin: under the mast, at wheel height
    double heading = 0;
    double pitch = 0, roll = 0;   // nose down under way; rolled while falling and as a wreck
    double rotor = 0, tail = 0;   // blade angles
    bool wreck = false;
};

// A model-frame point (or normal, without the offset) on the map.
struct Frame {
    m3::Mat3 att;   // the attitude: rotX(-pitch) * rotZ(roll), as drawHeli
    double fx, fy, rx, ry;
    double ox, oy, oz;
    m3::V3 dir(const m3::V3& p) const {
        const m3::V3 q = att.mul(p);
        return {q.x * rx + q.z * fx, q.x * ry + q.z * fy, q.y};
    }
    m3::V3 point(const m3::V3& p) const {
        const m3::V3 d = dir(p);
        return {ox + d.x, oy + d.y, oz + d.z};
    }
};

inline Frame frame(const State& s) {
    Frame f;
    f.att = m3::Mat3::rotX(-s.pitch) * m3::Mat3::rotZ(s.roll);
    f.fx = std::cos(s.heading);
    f.fy = std::sin(s.heading);
    f.rx = -f.fy;
    f.ry = f.fx;
    f.ox = s.x;
    f.oy = s.y;
    f.oz = s.z;
    return f;
}

// One part of the model, turned by r and moved by t inside the model frame first (the rotors), as triangle fans.
inline void appendPart(w3d::MeshData& m, const m3::Model& part, const Frame& f, const m3::Mat3& r, m3::V3 t,
                       bool darken) {
    for (const m3::Poly3& p : part.polys) {
        const uint32_t base = uint32_t(m.v.size());
        for (int c = 0; c < p.n; ++c) {
            const m3::V3 at = f.point(r.mul(p.p[c]) + t);
            const m3::V3 n = f.dir(r.mul(p.smooth ? p.vn[c] : p.normal));
            w3d::Vert v{};
            v.x = float(at.x);
            v.y = float(at.y);
            v.z = float(at.z);
            v.nx = float(n.x);
            v.ny = float(n.y);
            v.nz = float(n.z);
            const RGBA col = darken ? RGBA(20, 19, 18) : p.color;
            v.r = col.r;
            v.g = col.g;
            v.b = col.b;
            v.a = 255;
            v.mat = w3d::kPlastic;
            v.glow = p.emissive ? 1.0f : 0.0f;
            m.v.push_back(v);
        }
        for (int c = 1; c + 1 < p.n; ++c) m.idx.insert(m.idx.end(), {base, base + uint32_t(c), base + uint32_t(c + 1)});
    }
}

// Hull (or wreck) and both rotors at this frame's angles, as drawHeli builds its scene.
inline void append(w3d::MeshData& m, const helimodel::HeliModel& hm, const State& s, double scale) {
    const Frame f = frame(s);
    appendPart(m, s.wreck ? hm.wreck : hm.body, f, m3::Mat3{}, {}, false);
    const double rotorA = s.wreck ? 0.4 : s.rotor, tailA = s.wreck ? 0.3 : s.tail;
    appendPart(m, hm.rotor, f, m3::Mat3::rotY(rotorA), {0, hm.rotorZ * scale, hm.rotorX * scale}, s.wreck);
    appendPart(m, hm.tail, f, m3::Mat3::rotX(tailA), {-hm.tailY * scale, hm.tailZ * scale, hm.tailX * scale}, s.wreck);
}

// A rope point on the map from the model's (forward, left) metres (Game::heliLocal).
inline void local(const State& s, double scale, double fwd, double left, double& x, double& y) {
    const double c = std::cos(s.heading), n = std::sin(s.heading);
    x = s.x + (fwd * c + left * n) * scale;
    y = s.y + (fwd * n - left * c) * scale;
}

// The two fast ropes from the door points to the ground, swaying as drawRopes draws them (12 pieces), each piece two
// crossed strips `width` wide so it reads from any side.
inline void ropes(w3d::MeshData& m, const helimodel::HeliModel& hm, const State& s, double scale, double time,
                  float width = 1.6f) {
    for (int side : {1, -1}) {
        double tx, ty;
        local(s, scale, hm.ropeX, side * hm.ropeY, tx, ty);
        const double topZ = s.z + hm.ropeZ * scale;
        const int n = 12;
        auto at = [&](int i, double& x, double& y, double& z) {
            const double k = i / double(n);
            x = tx + std::sin(time * 2.3 + k * 3.0) * 6.0 * k;
            y = ty;
            z = topZ * (1 - k);
        };
        for (int i = 0; i < n; ++i) {
            double x0, y0, z0, x1, y1, z1;
            at(i, x0, y0, z0);
            at(i + 1, x1, y1, z1);
            for (int strip = 0; strip < 2; ++strip) {
                const double ux = strip ? width * 0.5 : 0, uy = strip ? 0 : width * 0.5;
                const uint32_t b = uint32_t(m.v.size());
                const double corners[4][3] = {{x0 - ux, y0 - uy, z0}, {x0 + ux, y0 + uy, z0},
                                              {x1 + ux, y1 + uy, z1}, {x1 - ux, y1 - uy, z1}};
                for (const auto& c : corners) {
                    w3d::Vert v{};
                    v.x = float(c[0]);
                    v.y = float(c[1]);
                    v.z = float(c[2]);
                    v.nx = float(strip ? 0 : 1);
                    v.ny = float(strip ? 1 : 0);
                    v.r = 40;
                    v.g = 34;
                    v.b = 26;
                    v.a = 255;
                    v.mat = w3d::kFabric;
                    m.v.push_back(v);
                }
                m.idx.insert(m.idx.end(), {b, b + 1, b + 2, b, b + 2, b + 3});
            }
        }
    }
}

} // namespace helimesh
