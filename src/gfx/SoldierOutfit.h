#pragma once

#include "gfx/SoldierSkin.h"
#include "core/Cosmetics.h"
#include <algorithm>

namespace w3d {

// Surfaces that catch the light differently, each with its own PBS roughness.
enum class SoldierSurface { Cloth, Webbing, Hard, Skin, Gloss, Count };
inline constexpr float kSoldierRoughness[int(SoldierSurface::Count)] = {.94f, .80f, .55f, .50f, .12f};

inline SoldierSurface soldierSurface(const SkinVert& v, const SkinStyle& style) {
    using Helmet = cosmetics::HelmetStyle;
    const int mat = int(v.mat + .5f), region = mat / 128, bone = v.bone[0];
    const bool cloth = mat % 64 == kFabric;
    if (region >= 6) return SoldierSurface::Gloss;   // eyes and goggle lenses
    if (region == 5) return SoldierSurface::Skin;
    if (region == 3) {   // a helmet shell, or a soft hat
        const auto helmet = static_cast<Helmet>(style.helmet);
        return helmet == Helmet::Boonie || helmet == Helmet::Beanie ? SoldierSurface::Cloth : SoldierSurface::Hard;
    }
    if ((mat & 64) || region == 2) return SoldierSurface::Webbing;   // pack and vest nylon
    if (region == 4) {
        if (bone == 5 || bone == 8 || bone >= kBindBones) return SoldierSurface::Webbing;   // gloves
        if (bone == 2) return cloth ? SoldierSurface::Cloth : SoldierSurface::Hard;         // balaclava; goggles, rails
        if (bone == 10 || bone == 13) return SoldierSurface::Hard;                          // knee pads
        return cloth ? SoldierSurface::Webbing : SoldierSurface::Hard;
    }
    return region == 1 && (bone == 11 || bone == 14) && !cloth ? SoldierSurface::Hard : SoldierSurface::Cloth;   // boots
}

// Build once per silhouette, in MHSK bind space. The fixed issue pack and
// helmet remain intact on default bodies, including older asset bundles.
inline std::vector<SkinVert> dressSoldier(const std::vector<SkinVert>& source, const SkinStyle& style) {
    if (source.empty()) return {};
    std::vector<SkinVert> out;
    out.reserve(source.size() + 2400);
    using Helmet = cosmetics::HelmetStyle;
    const auto helmet = static_cast<Helmet>(style.helmet);
    const bool hat = helmet == Helmet::Boonie || helmet == Helmet::Beanie;
    for (size_t i = 0; i + 2 < source.size(); i += 3) {
        const auto& a = source[i];
        const int mat = int(a.mat + .5f);
        const bool pack = (mat & 64) || (mat == 512 && a.bone[0] == 1 && a.y < 0);
        if (pack && style.pack == 3) continue;
        const bool shell = mat / 128 == 3 && a.bone[0] == 2;
        if (shell && hat) continue;
        for (size_t j = i; j < i + 3; ++j) {
            auto v = source[j];
            if (pack && style.pack == 2) {
                v.x *= .8f;
                v.y = -.065f + (v.y + .065f) * .55f;
                v.z = 1.29f + (v.z - 1.29f) * .65f;
            }
            if (shell && helmet == Helmet::Fast) {
                v.x *= .92f;
                v.z = 1.70f + (v.z - 1.70f) * .83f;
            }
            if (shell && (helmet == Helmet::Ballistic || helmet == Helmet::Heavy)) {
                v.x *= 1.07f;
                v.z = 1.70f + (v.z - 1.70f) * 1.21f;
            }
            if (style.face == 1 && v.mat < 6*128 && v.bone[0] == 2 && v.z > 1.415f && !shell
                && !(v.z > 1.52f && v.z < 1.555f && v.y > .12f)) v.mat = 4*128 + kFabric;
            if (style.face == 4 && int(v.mat)/128 == 5 && std::sin(82*v.z + 40*v.x) > .2f)
                v.mat = 128 + kFabric;
            out.push_back(v);
        }
    }

    // Elliptical accessories carry rigid head or spine weights, so they
    // follow the same animation and ragdoll palette as the base mesh.
    auto oval = [&](float x, float y, float z, float rx, float ry, float rz,
                    int region, int bone = 2, RGBA tint = RGBA(255,255,255)) {
        constexpr int slices = 20, rings = 10;
        auto vertex = [&](int i, int j) {
            const float lon = i * (6.2831853f / slices), lat = (j - rings/2) * (3.14159265f / rings);
            const float u = std::cos(lat)*std::cos(lon), v = std::cos(lat)*std::sin(lon), w = std::sin(lat);
            const float length = std::hypot(u/rx, v/ry, w/rz);
            return SkinVert{x+rx*u, y+ry*v, z+rz*w, u/rx/length, v/ry/length, w/rz/length,
                            tint.r,tint.g,tint.b,255, float(region*128), {uint8_t(bone),0,0,0}, {1,0,0,0}};
        };
        for (int i = 0; i < slices; ++i) for (int j = 0; j < rings; ++j) {
            auto a = vertex(i,j), b = vertex(i+1,j), c = vertex(i+1,j+1), d = vertex(i,j+1);
            if (j) out.insert(out.end(), {a,c,b});
            if (j+1 < rings) out.insert(out.end(), {a,d,c});
        }
    };
    if (style.pack == 1) {
        oval(.089f,-.174f,1.274f,.05f,.049f,.088f,1,1);
        oval(.089f,-.174f,1.459f,.006f,.006f,.137f,4,1);
    }
    if (hat) {
        oval(0,.051f,1.601f,.098f,.121f,.087f,3);
        if (helmet == Helmet::Boonie) oval(0,.051f,1.565f,.178f,.201f,.013f,3);
        else oval(0,.051f,1.568f,.104f,.127f,.034f,1);
    }
    if (helmet == Helmet::Fast || helmet == Helmet::Ballistic || helmet == Helmet::Heavy)
        for (int side : {-1,1}) oval(side*.104f,.042f,helmet == Helmet::Fast ? 1.586f : 1.537f,
                                     .023f,.066f,helmet == Helmet::Fast ? .018f : .064f,4);
    if (helmet == Helmet::Heavy) {
        oval(0,.151f,1.525f,.102f,.04f,.072f,4);
        oval(0,.132f,1.46f,.081f,.052f,.045f,3);
    }
    if (style.face == 1) oval(0,.057f,1.47f,.079f,.111f,.062f,4);
    if (style.face == 2) oval(0,.057f,1.445f,.095f,.122f,.073f,2);
    if (style.face == 3)
        for (int side : {-1,1}) oval(side*.039f,.149f,1.539f,.042f,.025f,.024f,4);
    if (style.nvg && !hat) {
        oval(0,.145f,1.594f,.038f,.048f,.036f,4);
        for (int side : {-1,1}) {
            const float x = side*.032f;
            if (style.down) oval(x,.201f,1.55f,.027f,.062f,.028f,4);
            else oval(x,.182f,1.63f,.027f,.028f,.062f,4);
            oval(x,style.down ? .261f : .207f,style.down ? 1.55f : 1.65f,
                 .020f,.006f,.020f,6,2,cosmetics::nvg(std::clamp(style.nvg, 0, cosmetics::kNvgCount - 1)).tint);
        }
    }
    return out;
}
} // namespace w3d
