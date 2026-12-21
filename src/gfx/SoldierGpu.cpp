#include "gfx/SoldierGpu.h"
#include "game/SoldierTypes.h"
#include "game/PoseMotion.h"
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

namespace {
M4 rootFrame(const SoldierPose& p);
void poseLegs(float* bones, const SoldierPose& p);
M4 spineFrame(const SoldierPose& p, const M4& root) {
    return mul(root, pivot(rotZ(.025f*std::sin(float(p.walk)) + .018f*std::sin(float(p.idle))), 0,0,1.03f));
}
void poseHands(float* bones, const SoldierPose& pose);
void openHands(float* bones);
}

constexpr float HU_S = 1.8f, HU_E = 0.9f;   // hands up: shoulder and elbow swing (#507)
w3d::SkinActor actor(const SoldierPose& pose, const SoldierLook& look, float x, float y,
                     float floorZ, float facing, float height) {
    w3d::SkinActor a;
    a.x=x; a.y=y; a.z=floorZ; a.facing=facing; a.height=height/1.66f;
    const float gait = float(pose.walk);
    M4 b[w3d::kSoldierBones];
    b[0] = rootFrame(pose);
    b[1] = spineFrame(pose, b[0]);
    b[2]=mul(b[1],pivot(rotZ(-0.03f*std::sin(gait)),0,0,1.52f));
    for (int side=0;side<2;side++) {
        const float sign=side==0?1.0f:-1.0f;
        const int arm=side==0?3:6;
        // Carried poses are solved from the attachment after the torso is posed.
        const M4 shoulder = rotY(sign * (pose.handsUp ? -HU_S : 0.48f));
        b[arm]=mul(b[1],pivot(shoulder,sign*0.17f,0.019f,1.32f));
        const M4 elbow = rotY(sign * (pose.handsUp ? -HU_E : 0.16f));
        b[arm+1]=mul(b[arm],pivot(elbow,sign*0.331f,0.020f,1.14f));
        b[arm+2]=b[arm+1];
    }
    for (int i=0;i<w3d::kSoldierBones;i++)
        std::copy(b[i].m,b[i].m+16,a.bones.begin()+i*16);
    poseLegs(a.bones.data(), pose);
    if (pose.armed && !pose.handsUp) poseHands(a.bones.data(), pose);
    else openHands(a.bones.data());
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

void openHands(float* bones) {
    for (int i = 0; i < 4; ++i)
        std::copy_n(bones + 16 * (i < 2 ? 5 : 8), 16, bones + 16 * (w3d::kBindBones + i));
}

// Bind-space metres, axes right / forward / up. Each wrist sits one palm
// length behind its contact, leaving the fingers room to curl around it.
constexpr V wristOffset[] = {{.039f, .202f, -.111f}, {-.062f, .404f, -.086f}};
V add(V a, V b) { return {a.x+b.x, a.y+b.y, a.z+b.z}; }
V mirror(V v, int side) { return {side ? -v.x : v.x, v.y, v.z}; }
V ankleTarget(const SoldierPose& p, int side) {
    const auto foot = motion::step(p.walk + (side ? 0 : cfg::kPi), p.speed01, p.run);
    return add(mirror(kAnkle, side), {float(1.66 * foot.travel * p.stepRight),
                                      float(1.66 * foot.travel * p.stepForward), float(1.66 * foot.lift)});
}

M4 rootFrame(const SoldierPose& p) {
    const M4 tilt = pivot(mul(rotX(-.08f*float(p.run)), rotY(.09f*float(p.lean))), 0, 0, kHip.z);
    float drop = -.10f*float(p.crouch) + .004f*std::sin(float(p.idle)*2.4f);
    drop -= float(p.speed01 * (.018 + .024*p.run) * (1 - .5*std::cos(2*p.walk)));
    const float reach = len(sub(kKnee,kHip)) + len(sub(kAnkle,kKnee)) - .001f;
    for (int side = 0; side < 2; ++side) {
        const V d = sub(ankleTarget(p,side), through(tilt.m,mirror(kHip,side)));
        drop = std::min(drop, d.z + std::sqrt(std::max(0.f, reach*reach - d.x*d.x - d.y*d.y)));
    }
    return mul(trans(0,0,drop), tilt);
}

// Rigid two-link IK in bind metres. Keep each sole level through stance.
void poseLegs(float* bones, const SoldierPose& p) {
    for (int side = 0; side < 2; ++side) {
        const int leg = side ? 12 : 9;
        const V h = mirror(kHip,side), k = mirror(kKnee,side), a = mirror(kAnkle,side);
        const V hip = through(bones,h), ankle = ankleTarget(p,side);
        const V d = sub(ankle,hip), dir = unit(d);
        const float thigh = len(sub(k,h)), shin = len(sub(a,k));
        const float along = (thigh*thigh - shin*shin + dot(d,d)) / std::max(.0001f,2*len(d));
        const V pole = mirror({.12f,1,0},side);
        const V bend = unit(sub(pole,scale(dir,dot(dir,pole))));
        const V knee = add(add(hip,scale(dir,along)),scale(bend,std::sqrt(std::max(0.f,thigh*thigh-along*along))));
        bone(bones+16*leg,h,hip,between(unit(sub(k,h)),unit(sub(knee,hip))));
        bone(bones+16*(leg+1),k,knee,between(unit(sub(a,k)),unit(sub(ankle,knee))));
        const M4 foot = trans(ankle.x-a.x,ankle.y-a.y,ankle.z-a.z);
        std::copy_n(foot.m,16,bones+16*(leg+2));
    }
}

M4 carry(const SoldierPose& p) {
    const float raise = std::clamp(float(p.raise), 0.f, 1.f);
    const float sp = std::clamp(float(p.speed01), 0.f, 1.f);
    const float run = sp * float(p.run), gait = float(p.walk), idle = float(p.idle);
    const float down = (.55f - .23f*run)*(1-raise) - float(p.aimPitch)*raise
                     + .012f*std::sin(idle*1.3f) + .025f*sp*std::cos(2*gait);
    const float yaw = (.42f+.2f*run)*(1-raise) + .05f*raise + .016f*std::sin(idle*.9f)
                    + .04f*sp*std::sin(gait);
    M4 local = mul(trans(.065f, .105f, 1.19f + .116f*raise + .012f*sp*std::cos(2*gait)),
                   mul(rotZ(yaw), rotX(-down)));
    // Project the shared prop translation into both arms' reach. Clamping
    // just the wrists would leave the support hand floating at full extension.
    const float reach = len(sub(kElbow,kShoulder)) + len(sub(kWrist,kElbow)) - .002f;
    for (int pass = 0; pass < 4; ++pass) {
        for (int side = 0; side < 2; ++side) {
            const V delta = sub(through(local.m, wristOffset[side]), mirror(kShoulder,side));
            if (len(delta) <= reach) continue;
            const V correction = scale(unit(delta), reach - len(delta));
            local.m[12] += correction.x;
            local.m[13] += correction.y;
            local.m[14] += correction.z;
        }
    }
    return mul(spineFrame(p, rootFrame(p)), local);
}

void poseHands(float* b, const SoldierPose& pose) {
    const M4 prop = carry(pose);
    const auto axis = [&](int i) { return V{prop.m[i], prop.m[i+1], prop.m[i+2]}; };
    const V palm{0,.8f,-.6f};
    for (int side = 0; side < 2; ++side) {
        const int arm = side ? 6 : 3;
        const V s = mirror(kShoulder,side), e = mirror(kElbow,side), w = mirror(kWrist,side);
        const V shoulder = through(b+16,s), wrist = through(prop.m,wristOffset[side]);
        const V d = sub(wrist,shoulder), dir = unit(d);
        const float l1 = len(sub(e,s)), l2 = len(sub(w,e));
        const float along = (l1*l1-l2*l2+dot(d,d)) / std::max(.0001f,2*len(d));
        const V pole = mirror({.65f,-.15f,-1},side);
        const V bend = unit(sub(pole,scale(dir,dot(dir,pole))));
        const V elbow = add(add(shoulder,scale(dir,along)),scale(bend,std::sqrt(std::max(0.f,l1*l1-along*along))));
        bone(b+16*arm,s,shoulder,between(unit(sub(e,s)),unit(sub(elbow,shoulder))));
        bone(b+16*(arm+1),e,elbow,between(unit(sub(w,e)),unit(sub(wrist,elbow))));

        const V forward = side ? axis(0) : axis(4);
        const V inward = side ? axis(8) : scale(axis(0),-1);
        const R3 hand = mulR(frame(forward,inward),transpose(frame(palm,mirror({-1,0,0},side))));
        bone(b+16*(arm+2),w,wrist,hand);
        const int finger = w3d::kBindBones + 2*side;
        const V base = add(w,scale(palm,.078f)), tip = add(w,scale(palm,.118f));
        const R3 curl = mulR(between(forward,inward),hand);
        bone(b+16*finger,base,through(b+16*(arm+2),base),curl);
        bone(b+16*(finger+1),tip,through(b+16*finger,tip),mulR(between(inward,scale(forward,-1)),curl));
    }
}
} // namespace

m3::Xform carryFrame(const SoldierPose& pose) {
    const auto m = carry(pose);
    // The dynamic model is right / up / forward in fractions of actor height.
    m3::Xform frame;
    constexpr int order[] = {0,2,1};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            frame.r.m[3*i+j] = m.m[4*order[j]+order[i]];
    frame.t = {m.m[12]/1.66, m.m[14]/1.66, m.m[13]/1.66};
    return frame;
}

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
    openHands(b);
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
