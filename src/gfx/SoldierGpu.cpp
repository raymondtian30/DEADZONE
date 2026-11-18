#include "gfx/SoldierGpu.h"
#include "game/SoldierTypes.h"

#include <algorithm>
#include <cmath>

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
        const M4 shoulder=pose.armed
            ? mul(rotZ(sign*(0.83f+0.12f*raise)),rotX(armSwing+0.20f+0.30f*raise+0.20f*static_cast<float>(pose.aimPitch)))
            : rotY(sign*0.48f);
        b[arm]=mul(b[1],pivot(shoulder,sign*0.17f,0.019f,1.32f));
        const M4 elbow=pose.armed ? mul(rotZ(sign*0.32f),rotX(-0.38f-0.25f*raise)) : rotY(sign*0.16f);
        b[arm+1]=mul(b[arm],pivot(elbow,sign*0.331f,0.020f,1.14f));
        b[arm+2]=b[arm+1];
    }
    for (int i=0;i<w3d::kSoldierBones;i++)
        std::copy(b[i].m,b[i].m+16,a.bones.begin()+i*16);
    const RGBA palette[6]={look.uniform,look.pants,look.vest,look.helmet,look.gear,look.skin};
    for (int i=0;i<6;i++) {
        a.colors[i*3]=palette[i].r/255.0f;
        a.colors[i*3+1]=palette[i].g/255.0f;
        a.colors[i*3+2]=palette[i].b/255.0f;
    }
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
