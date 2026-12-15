#include "gfx/SoldierGpu.h"
#include "game/SoldierTypes.h"
#include "core/Ragdoll.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace soldiergpu {

namespace {
struct M4 { float m[16]{}; };
M4 identity() { M4 r; for (int i=0;i<4;i++) r.m[i*5]=1; return r; }
M4 mul(const M4& a,const M4& b) {
    M4 r;
    for (int c=0;c<4;c++) for (int row=0;row<4;row++)
        for (int k=0;k<4;k++) r.m[c*4+row]+=a.m[k*4+row]*b.m[c*4+k];
    return r;
}
M4 trans(float x,float y,float z) { M4 r=identity(); r.m[12]=x;r.m[13]=y;r.m[14]=z;return r; }
M4 rotX(float a) { M4 r=identity();float c=std::cos(a),s=std::sin(a);r.m[5]=c;r.m[6]=s;r.m[9]=-s;r.m[10]=c;return r; }
M4 rotY(float a) { M4 r=identity();float c=std::cos(a),s=std::sin(a);r.m[0]=c;r.m[2]=-s;r.m[8]=s;r.m[10]=c;return r; }
M4 rotZ(float a) { M4 r=identity();float c=std::cos(a),s=std::sin(a);r.m[0]=c;r.m[1]=s;r.m[4]=-s;r.m[5]=c;return r; }
M4 pivot(const M4& r,float x,float y,float z) { return mul(mul(trans(x,y,z),r),trans(-x,-y,-z)); }
}

constexpr float HU_S = 1.8f, HU_E = 0.9f;   // hands up: shoulder and elbow swing (#507)
w3d::SkinActor actor(const SoldierPose& pose, const SoldierLook& look, float x, float y,
                     float floorZ, float facing, float height) {
    w3d::SkinActor a;
    a.x=x; a.y=y; a.z=floorZ; a.facing=facing; a.height=height/1.66f;
    const float gait=static_cast<float>(pose.walk), run=static_cast<float>(pose.run);
    const float crouch=static_cast<float>(pose.crouch), raise=static_cast<float>(pose.raise);
    const float stride=(0.35f+0.25f*run)*static_cast<float>(pose.speed01);
    M4 b[w3d::kSoldierBones];
    b[0]=mul(trans(0,0,-0.10f*crouch+0.004f*std::sin(static_cast<float>(pose.idle)*2.4f)),
             mul(rotX(-0.08f*run),rotY(0.09f*static_cast<float>(pose.lean))));
    b[1]=mul(b[0],pivot(rotZ(0.025f*std::sin(gait)+0.018f*std::sin(static_cast<float>(pose.idle))),0,0,1.03f));
    b[2]=mul(b[1],pivot(rotZ(-0.03f*std::sin(gait)),0,0,1.52f));
    for (int side=0;side<2;side++) {
        const float sign=side==0?1.0f:-1.0f;
        const int arm=side==0?3:6, leg=side==0?9:12;
        const float legSwing=sign*std::sin(gait)*stride;
        b[leg]=mul(b[0],pivot(rotX(legSwing+0.28f*crouch),sign*0.101f,0.005f,0.866f));
        b[leg+1]=mul(b[leg],pivot(rotX(-std::max(0.0f,-legSwing)*0.65f-0.55f*crouch),sign*0.143f,0.037f,0.474f));
        b[leg+2]=mul(b[leg+1],pivot(rotX(-legSwing*0.15f),sign*0.181f,0.022f,0.069f));
        const float armSwing=-legSwing*0.25f;
        // Hands up (#507): the arms swung up from the bind pose's slant, the forearms bent up from the elbow.
        const M4 shoulder=pose.handsUp ? rotY(-sign*HU_S)
            : pose.armed
            ? mul(rotZ(sign*(0.83f+0.12f*raise)),rotX(armSwing+0.20f+0.30f*raise+0.20f*static_cast<float>(pose.aimPitch)))
            : rotY(sign*0.48f);
        b[arm]=mul(b[1],pivot(shoulder,sign*0.17f,0.019f,1.32f));
        const M4 elbow=pose.handsUp ? rotY(-sign*HU_E)
            : pose.armed ? mul(rotZ(sign*0.32f),rotX(-0.38f-0.25f*raise)) : rotY(sign*0.16f);
        b[arm+1]=mul(b[arm],pivot(elbow,sign*0.331f,0.020f,1.14f));
        b[arm+2]=b[arm+1];
    }
    for (int i=0;i<w3d::kSoldierBones;i++)
        std::copy(b[i].m,b[i].m+16,a.bones.begin()+i*16);
    a.style = style(look);
    a.colors=colors(look);
    return a;
}

w3d::SkinStyle style(const SoldierLook& look) {
    return {std::clamp(look.helmetStyle, 0, 5), std::clamp(look.face, 0, 4),
            std::clamp(look.pack, 0, 3), std::clamp(look.nvgType, 0, 2), look.nvgDown};
}

std::array<float, 18> colors(const SoldierLook& look) {
    std::array<float, 18> c{};
    const RGBA palette[6]={look.uniform,look.pants,look.vest,look.helmet,look.gear,look.skin};
    for (int i=0;i<6;i++) {
        c[i*3]=palette[i].r/255.0f;
        c[i*3+1]=palette[i].g/255.0f;
        c[i*3+2]=palette[i].b/255.0f;
    }
    return c;
}

namespace {
// Bind-space joints (the MHSK v1 header pivots, metres; +x is the body's right as the ragdoll sees it, +y forward,
// +z up): the skin's "L" slots lie on +x, which is the ragdoll's R side.
struct V { float x, y, z; };
V sub(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
V scale(V a, float k) { return {a.x * k, a.y * k, a.z * k}; }
float len(V a) { return std::sqrt(dot(a, a)); }
V unit(V a) { const float l = len(a); return l > 1e-6f ? scale(a, 1 / l) : V{0, 0, 1}; }

constexpr V kPelvis{0, 0.012f, 0.866f}, kNeck{0, 0.016f, 1.39f}, kHead{0, 0.016f, 1.515f};
constexpr V kShoulder{0.168f, 0.015f, 1.342f}, kElbow{0.313f, 0.013f, 1.167f}, kWrist{0.431f, 0.176f, 1.063f};
constexpr V kHip{0.110f, 0.012f, 0.866f}, kKnee{0.158f, 0.032f, 0.448f}, kAnkle{0.220f, -0.001f, 0.073f};

// A rotation as three columns.
struct R3 { V c[3]; };
V apply(const R3& r, V v) { return {r.c[0].x * v.x + r.c[1].x * v.y + r.c[2].x * v.z, r.c[0].y * v.x + r.c[1].y * v.y + r.c[2].y * v.z,
                                     r.c[0].z * v.x + r.c[1].z * v.y + r.c[2].z * v.z}; }
R3 mulR(const R3& a, const R3& b) { return {{apply(a, b.c[0]), apply(a, b.c[1]), apply(a, b.c[2])}}; }
// Right-handed frame with z along `up` and x as near `right` as it can be.
R3 frame(V up, V right) {
    const V z = unit(up);
    V x = sub(right, scale(z, dot(right, z)));
    x = len(x) > 1e-6f ? unit(x) : unit(cross(V{0, 1, 0}, z));
    return {{x, cross(z, x), z}};
}
R3 transpose(const R3& r) {
    return {{{r.c[0].x, r.c[1].x, r.c[2].x}, {r.c[0].y, r.c[1].y, r.c[2].y}, {r.c[0].z, r.c[1].z, r.c[2].z}}};
}
// The shortest rotation taking unit a onto unit b.
R3 between(V a, V b) {
    const V v = cross(a, b);
    const float c = dot(a, b);
    if (c < -0.9999f) {   // opposite: half a turn about any axis square to a
        V axis = unit(cross(a, std::fabs(a.x) < 0.9f ? V{1, 0, 0} : V{0, 1, 0}));
        auto col = [&](V e) { return sub(scale(axis, 2 * dot(axis, e)), e); };
        return {{col({1, 0, 0}), col({0, 1, 0}), col({0, 0, 1})}};
    }
    const float k = 1 / (1 + c);
    auto col = [&](V e) {   // Rodrigues: e c + (v x e) + v (v . e) k
        return V{e.x * c + (v.y * e.z - v.z * e.y) + v.x * dot(v, e) * k, e.y * c + (v.z * e.x - v.x * e.z) + v.y * dot(v, e) * k,
                 e.z * c + (v.x * e.y - v.y * e.x) + v.z * dot(v, e) * k};
    };
    return {{col({1, 0, 0}), col({0, 1, 0}), col({0, 0, 1})}};
}
// Column-major T(to) * R * T(-from): `from` lands on `to`. Rigid: OGRE's bones take a rotation, a position and a
// scale along their own axes, so a stretch along a bind segment could not reach the GPU (C04).
void bone(float* m, V from, V to, const R3& r) {
    const V t = sub(to, apply(r, from));
    for (int c = 0; c < 3; ++c) {
        m[4 * c] = r.c[c].x;
        m[4 * c + 1] = r.c[c].y;
        m[4 * c + 2] = r.c[c].z;
        m[4 * c + 3] = 0;
    }
    m[12] = t.x, m[13] = t.y, m[14] = t.z, m[15] = 1;
}
V mid(V a, V b) { return scale(V{a.x + b.x, a.y + b.y, a.z + b.z}, 0.5f); }

// The bone slots laid along ragdoll segments: bind joints p0 -> p1 onto ragdoll points j0 -> j1 (the skin's +x side
// is the ragdoll's right), parents first. Slot 1 (spine) copies 0, 5/8 (wrists) and 11/14 (feet) copy the bone
// before them.
struct Segment { int slot, parent; V p0, p1; int j0, j1; };
const Segment kSegments[] = {
    {0, -1, kPelvis, kNeck, rag::PELVIS, rag::NECK},
    {2, 0, kNeck, kHead, rag::NECK, rag::HEAD},
    {3, 0, kShoulder, kElbow, rag::R_SHOULDER, rag::R_ELBOW},
    {4, 3, kElbow, kWrist, rag::R_ELBOW, rag::R_HAND},
    {6, 0, {-kShoulder.x, kShoulder.y, kShoulder.z}, {-kElbow.x, kElbow.y, kElbow.z}, rag::L_SHOULDER, rag::L_ELBOW},
    {7, 6, {-kElbow.x, kElbow.y, kElbow.z}, {-kWrist.x, kWrist.y, kWrist.z}, rag::L_ELBOW, rag::L_HAND},
    {9, 0, kHip, kKnee, rag::R_HIP, rag::R_KNEE},
    {10, 9, kKnee, kAnkle, rag::R_KNEE, rag::R_FOOT},
    {12, 0, {-kHip.x, kHip.y, kHip.z}, {-kKnee.x, kKnee.y, kKnee.z}, rag::L_HIP, rag::L_KNEE},
    {13, 12, {-kKnee.x, kKnee.y, kKnee.z}, {-kAnkle.x, kAnkle.y, kAnkle.z}, rag::L_KNEE, rag::L_FOOT},
};
V through(const float* m, V p) {
    return {m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12], m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13],
            m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]};
}
} // namespace

bool ragdollSegment(int i, float p0[3], float p1[3], int& slot, int& parent, int& j0, int& j1) {
    if (i < 0 || i >= int(std::size(kSegments))) return false;
    const Segment& g = kSegments[i];
    p0[0] = g.p0.x, p0[1] = g.p0.y, p0[2] = g.p0.z;
    p1[0] = g.p1.x, p1[1] = g.p1.y, p1[2] = g.p1.z;
    slot = g.slot, parent = g.parent, j0 = g.j0, j1 = g.j1;
    return true;
}

w3d::SkinActor ragdoll(const rag::P3* joints, const SoldierLook& look, float x, float y, float floorZ, float height) {
    w3d::SkinActor a = actor(SoldierPose{}, look, x, y, floorZ, 0, height);   // colours, placement and scale
    const float s = a.height;
    // A world point in model space at facing 0: model x is world y, model y is world x (C01).
    auto at = [&](int j) {
        return V{float(joints[j].y - y) / s, float(joints[j].x - x) / s, float(joints[j].z - floorZ) / s};
    };
    float* b = a.bones.data();
    // The torso turns as a block: up the spine, right across the shoulders.
    const R3 torso = mulR(frame(sub(at(rag::NECK), at(rag::PELVIS)), sub(at(rag::R_SHOULDER), at(rag::L_SHOULDER))),
                          transpose(frame(sub(kNeck, kPelvis), V{1, 0, 0})));
    for (const Segment& g : kSegments) {
        if (g.parent < 0) {   // the torso, centred on the pelvis-to-neck segment
            bone(b, mid(g.p0, g.p1), mid(at(g.j0), at(g.j1)), torso);
            continue;
        }
        // A limb starts where its parent bone puts its joint, so the skin does not tear there, and points at its
        // ragdoll segment's far end; bind and ragdoll length differences end up at the hands, feet and head. It
        // turns from the torso's frame, so it keeps the torso's twist.
        const V start = through(b + 16 * g.parent, g.p0);
        const V bindDir = unit(sub(g.p1, g.p0)), ragDir = unit(sub(at(g.j1), start));
        bone(b + 16 * g.slot, g.p0, start, mulR(between(apply(torso, bindDir), ragDir), torso));
    }
    std::copy(b, b + 16, b + 16);                 // the spine moves with the torso
    std::copy(b + 64, b + 80, b + 80);            // wrists follow the forearms
    std::copy(b + 112, b + 128, b + 128);
    std::copy(b + 160, b + 176, b + 176);         // feet follow the shins
    std::copy(b + 208, b + 224, b + 224);
    return a;
}

void append(w3d::MeshData& dst, const m3::Model& model, float x, float y, float floorZ,
            float facing, float height) {
    const float ca = std::cos(facing), sa = std::sin(facing);
    auto turn = [&](m3::V3 p) {
        return m3::V3{-sa * p.x + ca * p.z, ca * p.x + sa * p.z, p.y};
    };
    for (const m3::Poly3& p : model.polys) {
        if (p.n < 3 || p.n > 6 || p.color.a == 0) continue;
        const uint32_t base = static_cast<uint32_t>(dst.v.size());
        for (int k = 0; k < p.n; k++) {
            const m3::V3 at = turn(p.p[k]);
            const m3::V3 n = m3::normalized(turn(p.smooth ? p.vn[k] : p.normal));
            w3d::Vert v{};
            v.x = x + height * at.x;
            v.y = y + height * at.y;
            v.z = floorZ + height * at.z;
            v.nx = n.x; v.ny = n.y; v.nz = n.z;
            v.r = p.color.r; v.g = p.color.g; v.b = p.color.b; v.a = p.color.a;
            v.mat = static_cast<float>(p.pattern ? w3d::kFabric : w3d::kPlastic);
            v.glow = p.emissive ? 1.0f : 0.0f;
            dst.v.push_back(v);
        }
        for (int k = 1; k + 1 < p.n; k++) {
            dst.idx.insert(dst.idx.end(), {base, base + static_cast<uint32_t>(k),
                                           base + static_cast<uint32_t>(k + 1)});
        }
    }
}

} // namespace soldiergpu
