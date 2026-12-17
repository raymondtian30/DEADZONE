#pragma once

#include "gfx/World3D.h"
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
