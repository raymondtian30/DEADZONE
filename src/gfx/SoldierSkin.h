#pragma once

#include "gfx/World3D.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>

namespace w3d {
struct SkinVert {
    float x,y,z,nx,ny,nz;
    uint8_t r,g,b,a;
    float mat;
    uint8_t bone[4];
    float weight[4];
};
static_assert(sizeof(SkinVert) == 52, "MHSK vertex layout changed");

// Shape the cloth once, in bind space. Distance from the bone axis is
// independent of split face normals, so duplicated triangle corners stay
// welded. Broad variation follows the pose without screen-space noise.
inline void tailorUniform(std::vector<SkinVert>& body, const float* pivots) {
    auto ridge = [](float d, float width) {
        const float t = std::max(0.f, 1.f - std::abs(d)/width);
        return t*t*(3.f - 2.f*t);
    };
    for (auto& v : body) {
        const int joint = v.bone[0];
        const bool sleeve = joint == 3 || joint == 4 || joint == 6 || joint == 7;
        const bool leg = joint == 9 || joint == 10 || joint == 12 || joint == 13;
        // Keep rigid accessories, gloves, boots and the head untouched.
        if ((!sleeve && !leg) || (v.mat != kFabric && v.mat != 128+kFabric && v.mat != 256+kFabric)) continue;
        if (leg && (v.z < .14f || v.z > .9f)) continue;
        const float* a = pivots + 3*joint;
        const float* b = a + 3;
        const float dx = b[0]-a[0], dy = b[1]-a[1], dz = b[2]-a[2];
        const float t = std::clamp(((v.x-a[0])*dx + (v.y-a[1])*dy + (v.z-a[2])*dz)
                                   / std::max(.0001f, dx*dx + dy*dy + dz*dz), 0.f, 1.f);
        const float x = v.x-a[0]-t*dx, y = v.y-a[1]-t*dy, z = v.z-a[2]-t*dz;
        const float radius = std::hypot(x,y,z);
        if (radius < .005f || radius > (sleeve ? .095f : .13f)) continue;
        const bool upper = joint == 3 || joint == 6 || joint == 9 || joint == 12;
        const float bend = upper ? t-1 : t;
        const float fold = ridge(bend + .15f + y, .12f) + ridge(bend - .19f + y, .13f);
        const float seam = sleeve && upper ? ridge(t-.21f,.12f) : 0;
        const float taper = upper ? 1.f : std::clamp((1-t)*5.f,0.f,1.f);
        const float ease = taper * ((sleeve ? .011f : .014f) + .009f*fold + .006f*seam);
        v.x += x * ease/radius;
        v.y += y * ease/radius;
        v.z += z * ease/radius;
        v.mat = float((sleeve ? 0 : 128) + kFabric);
        const float panel = std::sin(32*v.z + 14*v.x) * std::cos(22*v.y - 17*v.z);
        const float crease = ridge(bend,.12f) + seam;
        v.r = v.g = v.b = static_cast<uint8_t>(std::clamp(222.f + 24*panel - 45*crease + 9*fold, 0.f, 255.f));
    }

    // Continuous waist rings with a jacket overhang and dark inset belt.
    // The hips carry both edges of the hem, even on a crouching figure.
    struct Band { float z, width, depth; int region; uint8_t shade; };
    constexpr Band bands[] = {
        {.851f,.171f,.116f,1,224}, {.864f,.185f,.129f,4,255},
        {.902f,.183f,.126f,4,224}, {.907f,.191f,.136f,0,177},
        {.926f,.189f,.137f,0,255}, {.97f,.17f,.128f,0,214},
        {1.02f,.152f,.116f,0,236}
    };
    constexpr int sides = 16;
    auto vertex = [](const Band& band, int i, int region) {
        const float a = i * (6.2831853f / sides);
        const float x = std::cos(a), y = std::sin(a);
        const uint8_t value = band.shade;
        return SkinVert{band.width*x, .024f+band.depth*y, band.z, x, y, 0,
                        value,value,value,255, float(region*128 + kFabric), {0,0,0,0}, {1,0,0,0}};
    };
    for (size_t k = 1; k < sizeof(bands)/sizeof(bands[0]); ++k) {
        for (int i = 0; i < sides; ++i) {
            const int region = bands[k].region;
            const auto a = vertex(bands[k-1],i,region), b = vertex(bands[k-1],i+1,region);
            const auto c = vertex(bands[k],i+1,region), d = vertex(bands[k],i,region);
            body.insert(body.end(), {a,c,b,a,d,c});
        }
    }
}

inline std::vector<SkinVert> loadSoldierSkin(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    char magic[4]{}; uint32_t version=0,n=0;
    if (!f.read(magic,4) || std::memcmp(magic,"MHSK",4)!=0 ||
        !f.read(reinterpret_cast<char*>(&version),4) ||
        !f.read(reinterpret_cast<char*>(&n),4) || version!=1 || n==0 || n>300000 || n%3) return {};
    float pivots[kBindBones*3];
    if (!f.read(reinterpret_cast<char*>(pivots),sizeof(pivots))) return {};
    std::vector<SkinVert> data(n);
    if (!f.read(reinterpret_cast<char*>(data.data()),static_cast<std::streamsize>(n*sizeof(SkinVert)))) return {};
    for (const SkinVert& v : data) {
        float sum=0;
        for (int i=0;i<4;i++) {
            if (v.bone[i]>=kBindBones || !std::isfinite(v.weight[i]) || v.weight[i]<0) return {};
            sum+=v.weight[i];
        }
        if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z) ||
            !std::isfinite(v.nx) || !std::isfinite(v.ny) || !std::isfinite(v.nz) ||
            std::fabs(sum-1.0f)>0.005f) return {};
    }
    tailorUniform(data, pivots);
    // MHSK v1 has one rigid hand per wrist. Split its distal vertices
    // along the bind palm axis. The virtual joints coincide with the wrist
    // transform whenever the hand is open.
    for (SkinVert& v : data) {
        const float along = .8f * (v.y - .176f) - .6f * (v.z - 1.063f);
        for (auto& joint : v.bone) {
            if ((joint == 5 || joint == 8) && along > .078f)
                joint = kBindBones + (joint == 8 ? 2 : 0) + (along > .118f);
        }
    }
    return data;
}
} // namespace w3d
