#include "core/Flashlight.h"
#include "gfx/World3D.h"
#include "gfx/SoldierOutfit.h"
#include <map>
#include "gfx/WorldModel.h"
#include "gfx/WorldMaterialTable.h"
#include "gfx/ProceduralMaterial.h"
#include "core/Parallel.h"
#include "core/PerfStats.h"
#include "core/ToneMap.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <string>

#include "raylib.h"
#include "rlgl.h"

#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#define GL_GLEXT_PROTOTYPES
#include <GL/gl.h>
#include <GL/glext.h>
#endif

constexpr bool kGpuTimer = true;

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif

namespace w3d {

namespace {

constexpr int kSSMax = 2;         // the frame is drawn up to this many times larger each way, then averaged down (setSupersample)
using procedural::kTex;
using procedural::clamp01;
constexpr int kShadowSize = 2048;
constexpr float kShadowHalf = 1900;   // shadow map covers this far around the eye
constexpr float kShadowDepth = 3500;

// The material table (scales, photo names, painted and detile flags) is shared with the Metal build:
// gfx/WorldMaterialTable.h.
float gScale[kMatCount];   // what the shader is given: kScale, or kPhotoScale where a photo loaded
std::string gTextureDir;
std::string gSkinPath;

// ------------------------------------------------------------ shaders

const char* kMainVs = R"(#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNrm;
layout(location = 2) in vec4 aCol;
layout(location = 3) in float aMat;
layout(location = 4) in float aGlow;
layout(location = 5) in vec3 aModel;
layout(location = 6) in vec4 aBone;
layout(location = 7) in vec4 aWeight;
layout(location = 8) in uint aPaintSurface;
uniform mat4 uVP;
uniform mat4 uSunVP;
uniform vec3 uSunDir;
uniform int uSkin;
uniform mat4 uActor;
uniform mat4 uBones[19];
uniform vec3 uSkinColor[6];
out vec3 vPos;
out vec3 vNrm;
out vec4 vCol;
flat out int vMatRaw;
flat out int vUpperPaint;
out float vGlow;
out vec4 vSun;
out vec2 vModelUV;
flat out float vModelTex;
void main() {
    vec4 p = vec4(aPos, 1.0);
    vec3 n = aNrm;
    if (uSkin != 0) {
        mat4 skin = uBones[int(aBone.x)] * aWeight.x + uBones[int(aBone.y)] * aWeight.y
                  + uBones[int(aBone.z)] * aWeight.z + uBones[int(aBone.w)] * aWeight.w;
        p = uActor * skin * p;
        n = mat3(uActor * skin) * n;
    }
    vPos = p.xyz;
    vNrm = normalize(n);
    vCol = aCol;
    vMatRaw = int(aMat + 0.5);
    vUpperPaint = (uSkin == 0 && aPaintSurface == 2u) ? 1 : 0;
    if (uSkin != 0) {
        int region = clamp(vMatRaw / 128, 0, 5);
        if (vMatRaw < 768) vCol.rgb = uSkinColor[region];
        if (vMatRaw % 64 == 9) vCol.rgb *= aCol.rgb;   // bind-space cloth shading
        vMatRaw = vMatRaw % 64;
    }
    vGlow = aGlow;
    // Normal offset scaled by the surface's slope to the sun (#532): a surface the sun grazes needs the full push
    // (about a shadow texel) against acne; one facing the sun needs little, and more lifts shadows off their casters.
    float nl = clamp(dot(vNrm, normalize(uSunDir)), 0.0, 1.0);
    vSun = uSunVP * vec4(vPos + vNrm * (0.4 + 2.0 * sqrt(1.0 - nl * nl)), 1.0);
    vModelUV = aModel.xy;
    vModelTex = aModel.z;
    gl_Position = uVP * vec4(vPos, 1.0);
}
)";

// Shared by the world and sky programs (each declares its own indoorAt): one copy, so neither can lose it (the sky
// program once failed to link without it and the whole GPU world fell back to the raycaster).
const char* const kRainSheetsGlsl = R"(
// Falling rain between the eye and whatever is `dist` away along `dir`: four sheets of streaks at 90, 180, 360 and
// 720 units, fixed in the world (they part and slide by as you move and turn), each column of streaks its own
// speed and spacing. Returns how much streak covers this pixel (0..~1).
float rainSheets(vec3 eye, vec3 dir, float dist, float t) {
    float acc = 0.0;
    vec2 side = length(dir.xy) > 0.001 ? normalize(vec2(-dir.y, dir.x)) : vec2(1.0, 0.0);
    for (int k = 0; k < 4; k++) {
        float d = 90.0 * pow(2.0, float(k));
        if (d > dist) break;
        vec3 q = eye + dir * d;
        if (q.z < 0.0) continue;   // (below the ground)
        if (indoorAt(q)) continue; // (not inside a room seen through a door or window)
        float fk = float(k);
        // Columns across the view, a column every 5 units, measured in the world (so walking or strafing slides
        // them past; turning sweeps them, with no seam), slanting a little with the wind.
        float s = dot(q.xy, side) / 5.0 + q.z * 0.012;
        float column = floor(s);
        float h = fract(sin(column * 12.9898 + fk * 78.233) * 43758.5453);
        float x = abs(fract(s) - 0.5 - (h - 0.5) * 0.6);
        float speed = 330.0 * (0.85 + 0.3 * h);
        float v = (q.z + t * speed) / (48.0 + 20.0 * h) + h * 13.0;
        float cell = floor(v);
        float h2 = fract(sin(cell * 3.17 + column * 1.31 + fk * 4.1) * 1753.3);
        float f = fract(v);
        float streak = step(0.55, h2) * smoothstep(0.0, 0.25, f) * (1.0 - smoothstep(0.55, 0.85, f));
        float width = 0.05 + 0.06 / (1.0 + fk);
        float px = fwidth(s);   // a pixel, in columns: a streak never thinner than about a pixel, just fainter
        float w = max(width, px * 0.8);
        acc += streak * (1.0 - smoothstep(w * 0.4, w, x)) * (width / w) * (0.5 / (1.0 + 0.6 * fk));
    }
    return acc;
}
)";

const std::string kMainFs = std::string("#version 330 core\n") +
    "#define MATERIAL_COUNT " + std::to_string(kMatCount) + "\n" +
    "#define MAT_CAR_PAINT " + std::to_string(static_cast<int>(kCarPaint)) + "\n" +
    "#define MAX_LIGHTS " + std::to_string(kMaxLights) + "\n" + tonemap::glsl() + R"(
in vec3 vPos;
in vec3 vNrm;
in vec4 vCol;
flat in int vMatRaw;
flat in int vUpperPaint;
in float vGlow;
in vec2 vModelUV;
flat in float vModelTex;
uniform float uStorey;   // a storey up or down: where the other floor's own floor lies
in vec4 vSun;
uniform sampler2DArray uAlb;
uniform sampler2DArray uNrm;
uniform sampler2DArray uModelAlb;
uniform sampler2DShadow uShadow;
uniform sampler2D uPaint;
uniform sampler2D uZone;
uniform int uPaintLayers;
uniform vec2 uPaintSize;   // world units covered by the paint texture
uniform vec2 uZoneSize;
uniform vec3 uSunDir;
uniform vec3 uSunCol;
uniform float uSunShadow;
uniform vec3 uAmbOut;
uniform vec3 uAmbIn;
uniform vec3 uFog;
uniform vec3 uSkyH;
uniform vec3 uSkyT;
uniform float uFogK;
uniform float uFogMax;
uniform vec3 uEye;
uniform vec3 uFwd;
uniform float uFlash;
uniform vec4 uBeam;
uniform float uTime;
uniform float uRain;
uniform float uFogGlow;   // 0..1: lamps glow in the air (rain, storm, fog; not clear weather)
uniform float uRainSheet; // 0..1: rain falling between you and what you see (0 under a roof)
uniform float uWet;
uniform int uNL;
uniform vec4 uLP[MAX_LIGHTS];
uniform vec4 uLC[MAX_LIGHTS];   // RGB and storey base
uniform float uScale[MATERIAL_COUNT];
uniform float uDetile[MATERIAL_COUNT];
uniform float uShadowTexel;
uniform int uGlassPass;
out vec4 frag;

float shadowAt() {
    vec3 sc = vSun.xyz / vSun.w * 0.5 + 0.5;
    if (sc.x <= 0.0 || sc.x >= 1.0 || sc.y <= 0.0 || sc.y >= 1.0 || sc.z >= 1.0) return 1.0;
    float s = 0.0;
    for (int i = -1; i <= 1; i++) {
        for (int j = -1; j <= 1; j++) {
            s += texture(uShadow, vec3(sc.xy + vec2(i, j) * uShadowTexel * 1.2, sc.z - 0.0015));
        }
    }
    return s / 9.0;
}

vec3 skyAt(vec3 d) {
    float t = sqrt(clamp(d.z, 0.0, 1.0));
    return mix(uSkyH, uSkyT, t);
}

// sRGB encode: linear -> sRGB (for final output to GL_RGBA8 framebuffer)
vec3 srgbEncode(vec3 linear) {
    vec3 a = vec3(0.0031308);
    vec3 k0 = vec3(12.92);
    vec3 k1 = vec3(1.055);
    vec3 k2 = vec3(0.055);
    return mix(k0 * linear, k1 * pow(max(linear, vec3(0.0)), vec3(1.0 / 2.4)) - k2, step(a, linear));
}

// Blood on the paint grid is drawn as soft, ragged pools, not as the grid's 16-unit squares (road lines and
// carpets keep their crisp edges): whether each of the four nearest cells holds blood, blended, roughed up by noise.
float pHash(vec2 q) { q = mod(q, 289.0); return fract(sin(dot(q, vec2(127.1, 311.7))) * 43758.5453); }   // (wrapped: sin of huge numbers is blocky)
float pNoise(vec2 q) {
    vec2 i = floor(q), f = fract(q);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(pHash(i), pHash(i + vec2(1, 0)), f.x), mix(pHash(i + vec2(0, 1)), pHash(i + vec2(1, 1)), f.x), f.y);
}
// Match the exact RGBA8 tag from FloorPaint.h. Both lookups use unfiltered texels.
bool isBlood(vec4 c) { return all(equal(ivec4(c * 255.0 + 0.5), ivec4(120, 10, 14, 225))); }
// The soft paints (stains, scuffs, cracks, grass, gravel, puddles, the dirt track, scorch: w3d::kSoftPaintMaxAlpha)
// get the same treatment, so none of them shows the grid's squares or a checkerboard.
bool isSoft(vec4 c) { return c.a > 0.0 && c.a < 215.5 / 255.0; }
bool isCrack(vec4 c) { return abs(c.r - 20.0 / 255.0) < 0.002 && abs(c.a - 110.0 / 255.0) < 0.002; }


// Is a point in the air inside a building (the zone grid's indoor flag, this floor), below its roof?
bool indoorAt(vec3 q) {
    vec2 zu = q.xy / uZoneSize;
    zu.y = clamp(zu.y, 0.0, 0.9999) * 0.5;
    return q.z < 175.0 && texture(uZone, zu).r > 0.5;
}

)" + kRainSheetsGlsl + R"(
// Raindrops landing on standing water: rings spreading from random points, one per cell per cycle. Returns the
// tilt they give the surface (xy of a normal offset).
vec2 ripples(vec2 p, float t) {
    vec2 acc = vec2(0.0);
    vec2 base = floor(p);
    for (int j = -1; j <= 1; j++) {
        for (int i = -1; i <= 1; i++) {
            vec2 c = base + vec2(float(i), float(j));
            float h = pHash(c);
            vec2 ctr = c + vec2(pHash(c + 17.0), pHash(c + 31.0));
            float ph = fract(t * (0.9 + 0.5 * h) + h * 7.0);
            vec2 d = p - ctr;
            float r = length(d);
            float rr = ph * 0.85;
            float w = (1.0 - ph) * (1.0 - smoothstep(0.0, 0.14, abs(r - rr)));
            acc += (r > 0.001 ? d / r : vec2(0.0)) * w * sin((r - rr) * 45.0);
        }
    }
    return acc;
}

void main() {
    if (uGlassPass == 2) {
        // A veil (mist, dust in a lamp's light): the colour comes lit from the game, the vertex alpha is its cover.
        float d = length(vPos - uEye);
        vec3 c = mix(vCol.rgb * (1.0 + vGlow), uFog, min(uFogMax, d * uFogK));
        frag = vec4(srgbEncode(toneMap(c)), vCol.a);
        return;
    }
    // Mats 64 and up belong to the other floor drawn with this one: it gets its own paint and zone rows.
    int vMat = vMatRaw & 63;
    bool otherFloor = vMatRaw >= 64;
    float rowBase = otherFloor ? 0.5 : 0.0;
    vec3 N = normalize(vNrm);
    vec3 a = abs(N);
    vec2 uv;
    vec3 T;
    vec3 B;
    if (a.z >= a.x && a.z >= a.y) {
        uv = vPos.xy; T = vec3(1.0, 0.0, 0.0); B = vec3(0.0, 1.0, 0.0);
    } else if (a.x >= a.y) {
        uv = vec2(vPos.y, -vPos.z); T = vec3(0.0, 1.0, 0.0); B = vec3(0.0, 0.0, -1.0);
    } else {
        uv = vec2(vPos.x, -vPos.z); T = vec3(1.0, 0.0, 0.0); B = vec3(0.0, 0.0, -1.0);
    }
    uv /= uScale[vMat];
    // Leaf cards (kFoliage, 20) carry their own texture coordinates (MeshData::card) and are cut out by the leaves.
    bool modelCut = vModelTex < -1.5;
    bool scanned = vModelTex >= 0.0 || modelCut;
    float modelLayer = modelCut ? -vModelTex - 2.0 : vModelTex;
    bool leafCard = vMat == 20 || modelCut;
    if (leafCard) {
        uv = vec2(vGlow, vCol.a);
    }
    vec4 tex = scanned ? texture(uModelAlb, vec3(vModelUV, modelLayer))
                       : texture(uAlb, vec3(uv, float(vMat)));
#ifdef LEAF_PASS
    // (Only the leaf cards' own program can discard: in the program everything else uses, a discard anywhere would
    // switch off the GPU's early depth test and hidden-surface removal for the whole map.) Further off the cut is
    // lower, so the leaves' mipmapped coverage does not thin the crown out.
    if (leafCard && tex.a < mix(0.45, vMat == 20 ? 0.11 : 0.14, smoothstep(250.0, 1400.0, length(vPos - uEye)))) discard;
#endif
    vec4 nt = scanned ? vec4(0.5, 0.5, 1.0, 0.3) : texture(uNrm, vec3(uv, float(vMat)));
    vec3 nm = nt.xyz * 2.0 - 1.0;
    float gloss = nt.a;
    vec3 Np = normalize(T * nm.x + B * nm.y + N * nm.z);
    if (leafCard) {
        // Seen from both sides: the face toward the eye; its own bumps are in the colour.
        N = dot(N, uEye - vPos) < 0.0 ? -N : N;
        Np = N;
    }
    // Breaking up the repeat: a second, larger sample of the same material mixed in by a slow noise, and a broad
    // light/dark variation, so a texture tiled across a big wall or a street does not show its grid.
    float macro = pNoise((vPos.xy + vec2(vPos.z * 0.7, -vPos.z * 0.4)) * 0.0045);
    if (!scanned) {
        vec4 tex2 = texture(uAlb, vec3(uv * 0.41 + vec2(0.37, 0.61), float(vMat)));
        tex.rgb = mix(tex.rgb, tex2.rgb, 0.45 * smoothstep(0.3, 0.8, macro) * uDetile[vMat]);
        tex.rgb *= 0.88 + 0.24 * pNoise((vPos.xy - vec2(vPos.z, vPos.z * 0.6)) * 0.0021);
    }
    vec3 alb = scanned ? tex.rgb : leafCard ? tex.rgb * (0.28 + 1.25 * vCol.rgb) : mix(tex.rgb, vCol.rgb * tex.rgb, tex.a);
    if (vMat == 5 && N.z > 0.7 && vPos.z < 1.0) {
        // Field ground mixes exposed gravel into grass in broad, irregular patches. Reuse the existing
        // low-frequency noise to avoid adding more procedural work across most of the screen.
        float patch = smoothstep(0.36, 0.64, macro) * 0.58;
        vec2 guv = vPos.xy / uScale[12];
        vec4 grit = texture(uAlb, vec3(guv, 12.0));
        alb = mix(alb, grit.rgb * vec3(0.64, 0.62, 0.58), patch);
    }

    // Floor paint: road lines, carpets, stairs, soft stains and patches, blood.
    bool ground = N.z > 0.7 && vPos.z < 1.0;
    bool otherGround = otherFloor && N.z > 0.7 && abs(abs(vPos.z) - uStorey) < 1.0;
    bool upperGround = vUpperPaint != 0 && uPaintLayers == 3 && N.z > 0.7;
    if ((ground && vPos.z > -0.1 && !otherFloor) || otherGround || upperGround) {
        int plane = upperGround ? 2 : (otherFloor ? 1 : 0);
        vec2 pu = vPos.xy / uPaintSize;
        pu.y = (clamp(pu.y, 0.0, 0.9999) + float(plane)) / float(uPaintLayers);
        vec4 p = texture(uPaint, pu);
        ivec2 tsz = textureSize(uPaint, 0);
        if (!isBlood(p) && !isSoft(p)) {   // road lines, stripes, carpets, stairs, iron: crisp cells
            alb = mix(alb, p.rgb * (0.82 + 0.18 * tex.r), p.a);
        }
        vec2 tc = pu * vec2(tsz) - 0.5;
        ivec2 c0 = ivec2(floor(tc));
        vec2 fr = fract(tc);
        float sw = 0.0, cw = 0.0;
        vec4 sc = vec4(0.0);
        for (int j = 0; j < 2; j++) {
            for (int i = 0; i < 2; i++) {
                // Keep blended neighbours inside this paint plane. Zones still use two layers.
                int planeH = tsz.y / uPaintLayers, y0 = plane * planeH;
                ivec2 at = c0 + ivec2(i, j);
                at = ivec2(clamp(at.x, 0, tsz.x - 1), clamp(at.y, y0, y0 + planeH - 1));
                vec4 q = texelFetch(uPaint, at, 0);
                float w = (i == 1 ? fr.x : 1.0 - fr.x) * (j == 1 ? fr.y : 1.0 - fr.y);
                if (isSoft(q) && !isBlood(q)) {
                    sw += w;
                    sc += vec4(q.rgb * q.a, q.a) * w;
                    if (isCrack(q)) cw += w;
                }
            }
        }
        if (sw > 0.0) {
            // Soft paint: a ragged outline from the blended cells, a little grain inside (loose stones, tufts),
            // and a crack as thin wandering lines rather than a dark patch.
            float rough = pNoise(vPos.xy * 0.05) * 0.6 + pNoise(vPos.xy * 0.19) * 0.4;
            float m = smoothstep(0.3, 0.7, sw + (rough - 0.5) * 0.7);
            float a = sc.a / sw;
            vec3 col = sc.rgb / max(sc.a, 1e-4) * (0.84 + 0.32 * pNoise(vPos.xy * 0.45));
            float line = max(1.0 - smoothstep(0.012, 0.045, abs(pNoise(vPos.xy * 0.07) - 0.5)),
                             (1.0 - smoothstep(0.01, 0.03, abs(pNoise(vPos.xy * 0.16 + 17.0) - 0.5))) * 0.7);
            a *= mix(1.0, line * 1.7, cw / sw);
            alb = mix(alb, col * (0.82 + 0.18 * tex.r), clamp(a * m, 0.0, 1.0));
        }
        if (isBlood(p)) {
            // Match materialNoise(wx >> 2, wy >> 2) and kPaintBlood in GameFx.
            uvec2 cell = uvec2(floor(vPos.xy * 0.25));
            uint h = cell.x * 0x1f1f1f1fu + cell.y * 0x5f356495u;
            h ^= h >> 16u;
            h *= 0x45d9f3bu;
            h ^= h >> 16u;
            int n = int(h >> 27u);
            alb = n < 20 ? vec3(84 + 2*n, 8 + n/3, 10 + n/3) / 255.0
                         : alb * vec3(0.72, 0.66, 0.66);
        }
    }

    vec2 zu = (vPos.xy + N.xy * 8.0) / uZoneSize;
    zu.y = clamp(zu.y, 0.0, 0.9999) * 0.5 + rowBase;
    vec4 zone = texture(uZone, zu);
    float indoor = zone.r;
    float lit = zone.g;
    float dim = zone.b;

    vec3 V = normalize(uEye - vPos);
    vec3 L = normalize(uSunDir);
    float sh = mix(1.0, shadowAt(), uSunShadow);
    // Ambient occlusion: light reaches less into the corners where a wall meets the floor and the ceiling (strong
    // indoors, a softer dark line where an outside wall meets the ground).
    float ao = 1.0;
    // Interpolate only visibility. Clamp the footprint to this storey before reading the stacked texture.
    if ((ground || otherGround) && !leafCard) {
        ivec2 szAO = textureSize(uZone, 0) / ivec2(1, 2);
        vec2 gridAO = clamp((vPos.xy / uZoneSize) * vec2(szAO) - 0.5, vec2(0.0), vec2(szAO - 1));
        ivec2 loAO = ivec2(floor(gridAO)), hiAO = min(loAO + 1, szAO - 1);
        vec2 fAO = fract(gridAO);
        int baseAO = otherFloor ? szAO.y : 0;
        loAO.y += baseAO;
        hiAO.y += baseAO;
        ao = mix(mix(texelFetch(uZone, loAO, 0).a, texelFetch(uZone, ivec2(hiAO.x, loAO.y), 0).a, fAO.x),
                     mix(texelFetch(uZone, ivec2(loAO.x, hiAO.y), 0).a, texelFetch(uZone, hiAO, 0).a, fAO.x), fAO.y);
    }
    if (abs(N.z) < 0.3 && !leafCard) {
        float fz = mod(vPos.z + 682.0, 170.5);   // height above this storey's floor, on any floor drawn (below, above)
        ao = mix(0.5, 1.0, smoothstep(0.0, 26.0, fz));
        if (indoor > 0.5) ao *= mix(0.62, 1.0, smoothstep(0.0, 22.0, 170.0 - fz));
        ao = mix(1.0, ao, 0.55 + 0.45 * indoor);
    }
    float hemi = 0.62 + 0.38 * Np.z;
    vec3 light = mix(uAmbOut, uAmbIn * dim, indoor) * hemi * lit * ao;
    float ndl = max(dot(Np, L), 0.0);
    light += uSunCol * ndl * sh;
    for (int i = 0; i < uNL; i++) {
        // A negative radius marks a room light: it lights only indoor surfaces, street lamps only outdoor ones.
        // Keep indoor lamps on their own side of the floor slab.
        float localZ = vPos.z - uLC[i].w;
        if (uLP[i].w < 0.0 && (localZ < -0.1 || localZ >= uStorey)) continue;
        float reach = abs(uLP[i].w);
        float side = uLP[i].w < 0.0 ? indoor : 1.0 - indoor;
        vec3 d = uLP[i].xyz - vPos;
        float dist = length(d);
        float att = clamp(1.0 - dist / reach, 0.0, 1.0) * side;
        att *= att;
        light += uLC[i].rgb * att * (0.35 + 0.65 * max(dot(Np, d / max(dist, 0.001)), 0.0));
    }
    if (uFlash > 0.0) {
        vec3 d = vPos - uEye;
        float dist = length(d);
        vec3 dn = d / max(dist, 0.001);
        float cone = smoothstep(uBeam.x, uBeam.y, dot(dn, uFwd));
        float fall = pow(max(0.0, 1.0 - dist / uBeam.z), uBeam.w);
        light += vec3(1.0, 0.97, 0.9) * uFlash * cone * fall;
    }
    if (leafCard) {
        // Sunlight through a leaf from behind: it glows yellow-green.
        light += uSunCol * vec3(0.55, 0.75, 0.3) * pow(max(dot(-V, L), 0.0), 2.0) * 0.6 * sh;
    }
    vec3 H = normalize(L + V);
    float spec = pow(max(dot(Np, H), 0.0), 8.0 + gloss * 60.0) * gloss * 0.55 * sh * (leafCard ? 0.25 : 1.0);
    vec3 col = alb * light + uSunCol * spec;

    if (vMat == 15 || vMat == 17) {
        // Glass and water mirror the sky.
        vec3 r = reflect(-V, Np);
        float fres = 0.3 + 0.6 * pow(1.0 - max(dot(Np, V), 0.0), 3.0);
        col = mix(alb * light * 0.5, skyAt(r) * (0.4 + 0.6 * (1.0 - indoor)), fres) + uSunCol * spec * 2.0;
    }
    if (vMat == MAT_CAR_PAINT) {
        // Car lacquer (#239): the clear coat over the paint mirrors the sky, faintly face on, strongly at a glance.
        vec3 r = reflect(-V, Np);
        float fres = 0.04 + 0.55 * pow(1.0 - max(dot(Np, V), 0.0), 4.0);
        col = mix(col, skyAt(r) * (0.35 + 0.65 * (1.0 - indoor)), fres) + uSunCol * spec;
    }
    float vDist = length(vPos - uEye);
    if (uWet > 0.0 && N.z > 0.7 && indoor < 0.5 && !leafCard) {
        // Wet ground: darker (water fills the pores), glossy, standing water in the low spots. It mirrors the sky
        // and every lamp (a lamp's reflection stretches toward you on its own at a glancing angle), and rain rings
        // the puddles.
        float low = pNoise(vPos.xy * 0.0035) * 0.7 + pNoise(vPos.xy * 0.017) * 0.3;
        bool onGround = vPos.z < 2.0 && vPos.z > -0.1;   // (car roofs and crate tops get wet, not puddles)
        float puddle = onGround ? smoothstep(0.52, 0.68, low) : 0.0;
        vec3 Nw = normalize(mix(Np, N, 0.55 + 0.4 * puddle));   // water smooths the surface's grain
        float rippleK = uRain * (1.0 - smoothstep(250.0, 700.0, vDist));   // too fine to see (it would shimmer) further off
        if (rippleK > 0.0) {
            vec2 rp = ripples(vPos.xy * 0.06, uTime) * rippleK;
            Nw = normalize(Nw + vec3(rp * (0.18 + 0.5 * puddle), 0.0));
        }
        vec3 r = reflect(-V, Nw);
        float fres = 0.03 + 0.97 * pow(1.0 - max(dot(Nw, V), 0.0), 5.0);
        float wetK = 0.6 + 0.4 * puddle;
        col *= 1.0 - 0.38 * wetK;
        vec3 refl = skyAt(r) * (0.55 + 0.45 * puddle);
        float sharp = mix(70.0, 900.0, puddle);
        for (int i = 0; i < uNL; i++) {
            if (uLP[i].w < 0.0) continue;   // room lights do not reach the street
            vec3 d = uLP[i].xyz - vPos;
            float dist = length(d);
            float reach = uLP[i].w * 3.0;
            if (dist > reach) continue;
            float near = 1.0 - dist / reach;
            refl += uLC[i].rgb * pow(max(dot(r, d / max(dist, 0.001)), 0.0), sharp) * near * (3.0 + 6.0 * puddle);
        }
        refl += uSunCol * pow(max(dot(r, L), 0.0), sharp) * sh * 4.0 * uSunShadow;   // no glint off a hidden sun
        col += refl * fres * wetK * 1.5;
    }
    col += alb * (leafCard ? 0.0 : vGlow) * 1.7;
    // Fog: thicker near the ground (density falling off with height), brighter looking toward the sun (light
    // scattered forward by the droplets), and every lamp in it wrapped in its own glow.
    float dist = length(vPos - uEye);
    vec3 dirV = (vPos - uEye) / max(dist, 0.001);
    const float Hf = 260.0;   // world units: the fog's density halves about every 180 units up
    float zE = max(uEye.z, -50.0), zP = max(vPos.z, -50.0);
    float dz = zP - zE;
    float heightK = abs(dz) > 1.0 ? Hf * (exp(-zE / Hf) - exp(-zP / Hf)) / dz : exp(-zE / Hf);
    // (Normalised to a level line at eye height, where it equals env::Look::fogAmount, the fog the soldiers and the
    // veils use: a figure still fades exactly like the wall behind it.)
    float fogA = min(uFogMax, dist * uFogK * heightK / exp(-max(uEye.z, -50.0) / Hf));
    vec3 fogC = uFog + uSunCol * 0.45 * pow(max(dot(dirV, L), 0.0), 6.0);
    col = mix(col, fogC, fogA);
    if (uRainSheet > 0.0) {
        float rs = rainSheets(uEye, dirV, dist, uTime) * uRainSheet;
        col = mix(col, mix(uFog, vec3(0.8), 0.3), clamp(rs * 0.45, 0.0, 0.6));   // as against the sky
    }
    if (uFogGlow > 0.0) {
        // Street lamps only (room lights stay in their rooms), and only where the lamp is in front of what this
        // pixel shows: a wall in front of a lamp hides its glow.
        vec3 glow = vec3(0.0);
        for (int i = 0; i < uNL; i++) {
            if (uLP[i].w < 0.0) continue;
            vec3 lp = uLP[i].xyz - uEye;
            float t = dot(lp, dirV);
            float reach = uLP[i].w;
            if (t < 0.0 || t > dist) continue;
            float d = length(lp - dirV * t);
            if (d > reach * 0.9) continue;
            glow += uLC[i].rgb * exp(-d / (reach * 0.22)) * min(1.0, t / 60.0) * smoothstep(0.0, reach * 0.2, dist - t);
        }
        col += glow * uFogGlow * 0.35;
    }
    if (uGlassPass == 1) {
        // A pane: mostly clear head-on, more of a mirror at a glancing angle (the blend keeps the alpha below).
        float fres = pow(1.0 - max(dot(Np, V), 0.0), 3.0);
        frag = vec4(srgbEncode(toneMap(col)), clamp(0.22 + 0.6 * fres + vGlow * 0.5, 0.0, 0.92));
        return;
    }
    // Alpha 0 marks the ground: it reads back as far away, so sprites standing on it are never cut off.
    frag = vec4(srgbEncode(toneMap(col)), ground ? 0.0 : 1.0);
}
)";

const char* kSkyVs = R"(#version 330 core
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(p * 2.0 - 1.0, 1.0, 1.0);
}
)";

// After the resolve (#205): each pixel's distance along the view axis from the depth buffer, negated where the colour's
// alpha marks ground, in one float. finish() reads this single buffer instead of colour and depth.
const char* kDistFs = R"(#version 330 core
uniform sampler2D uDepth;
uniform sampler2D uColor;
uniform float uA;
uniform float uBz;
out vec4 frag;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    float d = texelFetch(uDepth, p, 0).r;
    float a = texelFetch(uColor, p, 0).a;
    float dist = d < 0.99999 ? uBz / ((2.0 * d - 1.0) - uA) : 1e9;
    frag = vec4(a < 0.5 ? -dist : dist, 0.0, 0.0, 1.0);
}
)";

const std::string kSkyFs = std::string("#version 330 core\n") + tonemap::glsl() + R"(
uniform vec3 uRight;
uniform vec3 uUp;
uniform vec3 uFwd;
uniform vec4 uCam;   // cx, cy, focal, supersampling
uniform float uH;
uniform vec3 uSkyT;
uniform vec3 uSkyH;
uniform vec3 uFog;
uniform vec3 uSunDir;
uniform vec3 uSunCol;
uniform float uSunDisc;
uniform float uStars;
uniform float uClouds;
uniform float uTime;
uniform float uRainSheet;
uniform vec3 uEye;
uniform float uSkyFogDensity;
uniform float uCloudTime;   // seconds, not wrapped (the cloud drift must not jump)
out vec4 frag;
bool indoorAt(vec3 q) { return false; }   // (the sky has no zones; seen from indoors there are no sheets at all)
)" + kRainSheetsGlsl + R"(

// sRGB encode: linear -> sRGB (for final output to GL_RGBA8 framebuffer)
vec3 srgbEncode(vec3 linear) {
    vec3 a = vec3(0.0031308);
    vec3 k0 = vec3(12.92);
    vec3 k1 = vec3(1.055);
    vec3 k2 = vec3(0.055);
    return mix(k0 * linear, k1 * pow(max(linear, vec3(0.0)), vec3(1.0 / 2.4)) - k2, step(a, linear));
}

float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}
float fbm(vec2 p) {
    float s = 0.0;
    float a = 0.5;
    for (int i = 0; i < 5; i++) { s += a * noise(p); p *= 2.03; a *= 0.5; }
    return s;
}

void main() {
    float px = gl_FragCoord.x / uCam.w;
    float py = uH - gl_FragCoord.y / uCam.w;
    vec3 d = normalize(uRight * (px - uCam.x) / uCam.z + uUp * (uCam.y - py) / uCam.z + uFwd);
    float t = sqrt(clamp(d.z, 0.0, 1.0));
    vec3 col = mix(uSkyH, uSkyT, t);
    if (d.z < 0.0) col = mix(uSkyH, uFog, clamp(-d.z * 6.0, 0.0, 1.0));
    float s = max(dot(d, normalize(uSunDir)), 0.0);
    col += uSunCol * uSunDisc * (smoothstep(0.9993, 0.9997, s) * 3.0 + pow(s, 64.0) * 0.35 + pow(s, 8.0) * 0.08);
    if (uStars > 0.0 && d.z > 0.0) {
        vec2 cell = floor(vec2(atan(d.y, d.x) * 380.0, d.z * 380.0));
        float h = hash(cell);
        if (h > 0.9965) col += vec3(0.75 + 0.25 * fract(h * 91.0)) * uStars * smoothstep(0.0, 0.08, d.z);
    }
    if (d.z > 0.01) {
        vec2 p = d.xy / (d.z + 0.08) * 0.9 + vec2(uCloudTime * 0.006, uCloudTime * 0.002);
        float n = fbm(p * 1.4);
        float c = smoothstep(0.62 - uClouds * 0.32, 0.92 - uClouds * 0.2, n);
        vec3 lit = mix(uSkyH * 1.05, vec3(1.0), 0.55) * (0.55 + 0.45 * length(uSunCol));
        col = mix(col, lit * (0.85 + 0.25 * fbm(p * 3.0 + 7.0)), c * smoothstep(0.01, 0.18, d.z) * 0.9);
    }
    float haze = smoothstep(0.00026, 0.00055, uSkyFogDensity);
    vec3 fogColour = uFog + uSunCol * (0.45 * pow(s, 6.0));
    col = mix(col, fogColour, haze * (0.94 - 0.27 * clamp(d.z, 0.0, 1.0)));
    if (uRainSheet > 0.0) {
        // Against the sky the streaks show grey, a shade darker or lighter than what is behind them.
        float rs = rainSheets(uEye, d, 1e5, uTime) * uRainSheet;
        col = mix(col, mix(uFog, vec3(0.8), 0.3), clamp(rs * 0.45, 0.0, 0.6));
    }
    frag = vec4(srgbEncode(toneMap(col)), 1.0);
}
)";

const char* kShadowVs = R"(#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 2) in vec4 aCol;
layout(location = 3) in float aMat;
layout(location = 4) in float aGlow;
layout(location = 5) in vec3 aModel;
layout(location = 6) in vec4 aBone;
layout(location = 7) in vec4 aWeight;
uniform mat4 uSunVP;
uniform int uSkin;
uniform mat4 uActor;
uniform mat4 uBones[19];
out vec2 vCard;
flat out int vLeaf;
flat out float vModelTex;
void main() {
    vCard = vec2(aGlow, aCol.a);
    vLeaf = int(aMat + 0.5) % 64 == 20 ? 1 : 0;
    if (aModel.z < -1.5) vCard = aModel.xy;
    vModelTex = aModel.z;
    vec4 p = vec4(aPos, 1.0);
    if (uSkin != 0) {
        mat4 skin = uBones[int(aBone.x)] * aWeight.x + uBones[int(aBone.y)] * aWeight.y
                  + uBones[int(aBone.z)] * aWeight.z + uBones[int(aBone.w)] * aWeight.w;
        p = uActor * skin * p;
    }
    gl_Position = uSunVP * p;
}
)";

const char* kShadowFs = R"(#version 330 core
void main() {}
)";
// The leaf cards' shadows: their leaves' own outline (dappled shade, not square cards). A program of its own so the
// rest of the map keeps a shadow pass with no discard.
const char* kShadowLeafFs = R"(#version 330 core
in vec2 vCard;
flat in int vLeaf;
flat in float vModelTex;
uniform sampler2DArray uAlb;
uniform sampler2DArray uModelAlb;
void main() {
    if (vLeaf == 1 && texture(uAlb, vec3(vCard, 20.0)).a < 0.45) discard;
    if (vModelTex < -1.5 && texture(uModelAlb, vec3(vCard, -vModelTex - 2.0)).a < 0.45) discard;
}
)";

GLuint compile(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        std::fprintf(stderr, "World3D shader error:\n%s\n", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

GLuint link(const char* vs, const char* fs) {
    GLuint v = compile(GL_VERTEX_SHADER, vs);
    GLuint f = compile(GL_FRAGMENT_SHADER, fs);
    if (v == 0 || f == 0) {
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        return 0;
    }
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetProgramInfoLog(p, sizeof(log), nullptr, log);
        std::fprintf(stderr, "World3D link error:\n%s\n", log);
        glDeleteProgram(p);
        return 0;
    }
    return p;
}

// ------------------------------------------------------------ 4x4 matrices (column-major, as GL wants them)

struct M4 {
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
};

// Builds a matrix from rows (easier to read), stored column-major.
M4 fromRows(const float r[4][4]) {
    M4 o;
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            o.m[j * 4 + i] = r[i][j];
        }
    }
    return o;
}

// ------------------------------------------------------------ GL state saved around a frame

struct SavedState {
    GLint depthFunc = GL_LESS, srcRgb = GL_ONE, dstRgb = GL_ZERO, srcAlpha = GL_ONE, dstAlpha = GL_ZERO;
    GLfloat clearColor[4]{};
    GLint drawFbo = 0, readFbo = 0, viewport[4] = {0, 0, 0, 0}, program = 0, vao = 0, activeTex = 0, tex0 = 0;
    GLboolean depthTest = 0, cull = 0, blend = 0, scissor = 0, depthMask = 1;
    void save() {
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFbo);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
        glGetIntegerv(GL_VIEWPORT, viewport);
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTex);
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex0);
        depthTest = glIsEnabled(GL_DEPTH_TEST);
        cull = glIsEnabled(GL_CULL_FACE);
        blend = glIsEnabled(GL_BLEND);
        scissor = glIsEnabled(GL_SCISSOR_TEST);
        glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
        glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
        glGetIntegerv(GL_BLEND_SRC_RGB, &srcRgb);
        glGetIntegerv(GL_BLEND_DST_RGB, &dstRgb);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &srcAlpha);
        glGetIntegerv(GL_BLEND_DST_ALPHA, &dstAlpha);
        glGetFloatv(GL_COLOR_CLEAR_VALUE, clearColor);
    }
    void restore() const {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawFbo));
        glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readFbo));
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        glUseProgram(static_cast<GLuint>(program));
        glBindVertexArray(static_cast<GLuint>(vao));
        for (int u = 1; u <= 6; u++) {
            glActiveTexture(GL_TEXTURE0 + u);
            glBindTexture(GL_TEXTURE_2D, 0);
            glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        }
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(tex0));
        glActiveTexture(static_cast<GLenum>(activeTex));
        depthTest ? glEnable(GL_DEPTH_TEST) : glDisable(GL_DEPTH_TEST);
        cull ? glEnable(GL_CULL_FACE) : glDisable(GL_CULL_FACE);
        blend ? glEnable(GL_BLEND) : glDisable(GL_BLEND);
        scissor ? glEnable(GL_SCISSOR_TEST) : glDisable(GL_SCISSOR_TEST);
        glDepthMask(depthMask);
        glDepthFunc(static_cast<GLenum>(depthFunc));
        glBlendFuncSeparate(static_cast<GLenum>(srcRgb), static_cast<GLenum>(dstRgb),
                            static_cast<GLenum>(srcAlpha), static_cast<GLenum>(dstAlpha));
        glClearColor(clearColor[0], clearColor[1], clearColor[2], clearColor[3]);
        glDisable(GL_POLYGON_OFFSET_FILL);
    }
};

struct GpuMesh {
    GLuint vao = 0, vbo = 0, ebo = 0;
    GLsizei count = 0;
    void upload(const MeshData& m, bool stream) { upload(m.v, m.idx, stream); }
    void upload(const std::vector<Vert>& verts, const std::vector<uint32_t>& idx, bool stream) {
        if (vao == 0) {
            glGenVertexArrays(1, &vao);
            glGenBuffers(1, &vbo);
            glGenBuffers(1, &ebo);
            glBindVertexArray(vao);
            glBindBuffer(GL_ARRAY_BUFFER, vbo);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
            const GLsizei stride = sizeof(Vert);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(Vert, x)));
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(Vert, nx)));
            glEnableVertexAttribArray(2);
            glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, reinterpret_cast<void*>(offsetof(Vert, r)));
            glEnableVertexAttribArray(3);
            glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(Vert, mat)));
            glEnableVertexAttribArray(4);
            glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(Vert, glow)));
            glEnableVertexAttribArray(5);
            glVertexAttribPointer(5, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(Vert, u)));
            glEnableVertexAttribArray(8);
            glVertexAttribIPointer(8, 1, GL_UNSIGNED_INT, stride, reinterpret_cast<void*>(offsetof(Vert, paintSurface)));
        }
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts.size() * sizeof(Vert)), verts.data(),
                     stream ? GL_STREAM_DRAW : GL_STATIC_DRAW);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(idx.size() * sizeof(uint32_t)), idx.data(),
                     stream ? GL_STREAM_DRAW : GL_STATIC_DRAW);
        count = static_cast<GLsizei>(idx.size());
    }
    void draw() const {
        if (count == 0) {
            return;
        }
        glBindVertexArray(vao);
        glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_INT, nullptr);
    }
};

struct SkinMesh {
    GLuint vao=0,vbo=0;
    GLsizei count=0;
    void load(const std::vector<SkinVert>& data) {
        if (data.empty()) return;
        glGenVertexArrays(1,&vao); glGenBuffers(1,&vbo);
        glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER,vbo);
        glBufferData(GL_ARRAY_BUFFER,static_cast<GLsizeiptr>(data.size()*sizeof(SkinVert)),data.data(),GL_STATIC_DRAW);
        const GLsizei s=sizeof(SkinVert);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,s,reinterpret_cast<void*>(offsetof(SkinVert,x)));
        glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,s,reinterpret_cast<void*>(offsetof(SkinVert,nx)));
        glEnableVertexAttribArray(2); glVertexAttribPointer(2,4,GL_UNSIGNED_BYTE,GL_TRUE,s,reinterpret_cast<void*>(offsetof(SkinVert,r)));
        glEnableVertexAttribArray(3); glVertexAttribPointer(3,1,GL_FLOAT,GL_FALSE,s,reinterpret_cast<void*>(offsetof(SkinVert,mat)));
        glEnableVertexAttribArray(6); glVertexAttribPointer(6,4,GL_UNSIGNED_BYTE,GL_FALSE,s,reinterpret_cast<void*>(offsetof(SkinVert,bone)));
        glEnableVertexAttribArray(7); glVertexAttribPointer(7,4,GL_FLOAT,GL_FALSE,s,reinterpret_cast<void*>(offsetof(SkinVert,weight)));
        glDisableVertexAttribArray(4);
        glDisableVertexAttribArray(5);
        count=static_cast<GLsizei>(data.size());
    }
    void draw() const {
        if (!count) return;
        glBindVertexArray(vao);
        // Generic values are context state and array draws can leave them undefined.
        glVertexAttrib1f(4, 0);
        glVertexAttrib3f(5, 0, 0, -1);
        glDrawArrays(GL_TRIANGLES, 0, count);
    }
};

GLuint makeTexture2D(GLint internalFormat, int w, int h, GLenum format, GLenum type, const void* data, GLint filter) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, w, h, 0, format, type, data);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

} // namespace

class Renderer final : public WorldRenderer {
public:
    Renderer();
    ~Renderer() override;
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool ready() override;
    bool skinReady() override;

    void setStatic(const MeshData& m) override;
    void setDynamic(const MeshData& m) override;
    void setSoldiers(const std::vector<SkinActor>& actors) override;
    void setVeil(const MeshData& m) override;
    void setSupersample(int ss) override;
    bool wantsUpperPaint() const override { return true; }
    void setPaint(const uint32_t* rgba, int w, int h, float cell, int layers = 2) override;
    void setZones(const uint32_t* rgba, int w, int h, float cell) override;

    void submit(const View& view) override;
    bool finish(uint32_t* rgbaOut, float* depthOut, float* groundOut = nullptr) override;
    unsigned colorTexture() const override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};


struct Renderer::Impl {
    bool tried = false, ok = false;
    GLuint mainProg = 0, skyProg = 0, shadowProg = 0, skyVao = 0, distProg = 0;
    GLuint distFbo = 0, distTex = 0;   // the distance pass's target (R32F)
    GLuint leafProg = 0, shadowLeafProg = 0;   // the same with the leaf cards' cut-out (GpuMesh leaves)
    GLuint albTex = 0, nrmTex = 0, modelAlbTex = 0;
    size_t modelTexCount = 0;
    GLuint shadowFbo = 0, shadowTex = 0;
    GLuint hiFbo = 0, hiColor = 0, hiDepth = 0;
    // Two resolve targets used in turn (#205): the canvas still samples last frame's colour texture while this
    // frame resolves into the other, so the GPU never waits for one to finish with it.
    GLuint loFbos[2] = {0, 0}, loColors[2] = {0, 0}, loDepths[2] = {0, 0};
    int lo = 0;   // the target the last submit resolved into
    GLuint loFbo = 0, loColor = 0;
    int fboW = 0, fboH = 0, fboSS = 0;
    int ss = kSSMax;   // samples per pixel each way (setSupersample)
    GLuint paintTex = 0, zoneTex = 0;
    int paintLayers = 2;
    int paintW = 0, paintH = 0, zoneW = 0, zoneH = 0;
    float paintCell = 1, zoneCell = 1;
    GpuMesh stat, dyn, glass;   // glass: the static mesh's panes, drawn last and see-through
    GpuMesh leaves;             // the static mesh's leaf cards: drawn by leafProg (the only program that discards)
    GpuMesh veil;               // see-through mist and dust (vertex alpha is the cover), drawn blended before the glass
    MeshData lastLeaves;   // compact local indices survive unrelated static geometry changes
    SkinMesh skin;
    std::vector<SkinVert> baseBody;
    std::map<int, SkinMesh> outfits;
    const SkinMesh& dressed(const SkinStyle& style) {
        if (!style.key()) return skin;
        if (auto it = outfits.find(style.key()); it != outfits.end()) return it->second;
        // Bound VRAM use across successive outfit changes.
        if (outfits.size() >= 16) {
            auto it = outfits.begin();
            glDeleteBuffers(1, &it->second.vbo);
            glDeleteVertexArrays(1, &it->second.vao);
            outfits.erase(it);
        }
        auto& variant = outfits[style.key()];
        variant.load(dressSoldier(baseBody, style));
        return variant;
    }
    std::vector<SkinActor> actors;
    std::vector<uint32_t> readColor;
    std::vector<float> readDepth;   // (the distance pass's floats)
    // The last submitted frame, read back in finish() once its fence has passed.
    GLsync fence = nullptr;
    GLuint timer = 0;     // --perf GPU timer query
    bool timing = false;
    bool pending = false;
    int pendW = 0, pendH = 0;
    float pendA = 0, pendBz = 0;

    ~Impl();
    bool init();
    void buildMaterials();
    void uploadModelTextures();
    void ensureTargets(int w, int h);
    GLint loc(GLuint p, const char* n) const { return glGetUniformLocation(p, n); }
};

Renderer::Impl::~Impl() {
    // Game goes out of scope before CloseWindow. Initialization may have stopped
    // midway, so release every acquired name even if the renderer never became ready.
    if (!tried || !IsWindowReady()) return;
    if (fence) glDeleteSync(fence);
    if (timer) glDeleteQueries(1, &timer);
    for (GLuint program : {mainProg, skyProg, shadowProg, leafProg, shadowLeafProg}) {
        if (program) glDeleteProgram(program);
    }
    // The array deletion calls ignore zero names.
    const GLuint framebuffers[] = {shadowFbo, hiFbo, loFbos[0], loFbos[1]};
    glDeleteFramebuffers(4, framebuffers);
    const GLuint renderbuffers[] = {hiColor, hiDepth, loDepths[0], loDepths[1]};
    glDeleteRenderbuffers(4, renderbuffers);
    const GLuint textures[] = {shadowTex, albTex, nrmTex, modelAlbTex, paintTex, zoneTex, loColors[0], loColors[1]};
    glDeleteTextures(8, textures);
    for (const GpuMesh* mesh : {&stat, &dyn, &glass, &leaves, &veil}) {
        glDeleteVertexArrays(1, &mesh->vao);
        const GLuint buffers[] = {mesh->vbo, mesh->ebo};
        glDeleteBuffers(2, buffers);
    }
    glDeleteVertexArrays(1, &skin.vao);
    glDeleteBuffers(1, &skin.vbo);
    glDeleteVertexArrays(1, &skyVao);
}

bool Renderer::Impl::init() {
    tried = true;
    if (!IsWindowReady()) {
        return false;
    }
    mainProg = link(kMainVs, kMainFs.c_str());
    {
        std::string leafFs = kMainFs;
        leafFs.insert(leafFs.find('\n') + 1, "#define LEAF_PASS\n");
        leafProg = link(kMainVs, leafFs.c_str());
        shadowLeafProg = link(kShadowVs, kShadowLeafFs);
    }
    skyProg = link(kSkyVs, kSkyFs.c_str());
    shadowProg = link(kShadowVs, kShadowFs);
    distProg = link(kSkyVs, kDistFs);
    if (mainProg == 0 || skyProg == 0 || shadowProg == 0 || distProg == 0) {
        return false;
    }
    glGenVertexArrays(1, &skyVao);
    buildMaterials();
    baseBody = loadSoldierSkin(gSkinPath);
    skin.load(baseBody);

    glGenFramebuffers(1, &shadowFbo);
    glGenTextures(1, &shadowTex);
    glBindTexture(GL_TEXTURE_2D, shadowTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, kShadowSize, kShadowSize, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    const float border[4] = {1, 1, 1, 1};
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowTex, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::fprintf(stderr, "World3D: shadow framebuffer incomplete\n");
        return false;
    }
    const uint32_t blank = 0;
    paintTex = makeTexture2D(GL_RGBA8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, &blank, GL_NEAREST);
    const uint32_t outdoors = 0xFFFFFF00u;   // r 0 (outdoors), g 255 lit, b 255
    zoneTex = makeTexture2D(GL_RGBA8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, &outdoors, GL_NEAREST);
    return true;
}

// A photo-scanned material (tools/fetch_textures.py) in place of the procedural one: colour, normal (DirectX: +y
// down the image, as the procedural normals) and roughness (-> gloss) at kTex. Where the game colours the material
// itself (tint, e.g. painted plaster), the photo is turned to grey detail around a light mean so that colour shows.
std::unique_ptr<WorldRenderer> makeWorldRenderer(const std::string& assetsDir) {
    gTextureDir = assetsDir + "/textures";
    gSkinPath = assetsDir + "/models/soldier/body.mhsk";
    return std::make_unique<Renderer>();
}

void Renderer::Impl::uploadModelTextures() {
    const auto& paths = worldmodel::texturePaths();
    if (modelAlbTex != 0 && modelTexCount == paths.size()) return;
    GLint active = 0, previous = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glActiveTexture(GL_TEXTURE6);
    glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &previous);
    if (modelAlbTex == 0) glGenTextures(1, &modelAlbTex);
    glBindTexture(GL_TEXTURE_2D_ARRAY, modelAlbTex);
    const int layers = std::max(1, static_cast<int>(paths.size()));
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, kTex, kTex, layers, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    std::vector<uint8_t> missing(static_cast<size_t>(kTex) * kTex * 4, 255);
    for (size_t i = 0; i < missing.size(); i += 4) { missing[i] = 255; missing[i + 1] = 0; missing[i + 2] = 255; }
    for (size_t i = 0; i < paths.size(); ++i) {
        Image im = LoadImage(paths[i].c_str());
        if (im.data) {
            ImageFormat(&im, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
            if (im.width != kTex || im.height != kTex) ImageResize(&im, kTex, kTex);
        } else {
            std::fprintf(stderr, "World3D: missing model texture %s\n", paths[i].c_str());
        }
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, static_cast<GLint>(i), kTex, kTex, 1,
                        GL_RGBA, GL_UNSIGNED_BYTE, im.data ? im.data : missing.data());
        if (im.data) UnloadImage(im);
    }
    if (paths.empty()) glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, 0, kTex, kTex, 1,
                                      GL_RGBA, GL_UNSIGNED_BYTE, missing.data());
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    modelTexCount = paths.size();
    glBindTexture(GL_TEXTURE_2D_ARRAY, static_cast<GLuint>(previous));
    glActiveTexture(static_cast<GLenum>(active));
}

static bool loadPhotoMaterial(Mat m, uint8_t* a, uint8_t* n) {
    gScale[m] = kScale[m];
    if (kPhotoScale[m] <= 0 || gTextureDir.empty()) {
        return false;
    }
    const std::string base = gTextureDir + "/" + kMatName[m];
    Image col = LoadImage((base + "_color.png").c_str());
    Image nor = LoadImage((base + "_normal.png").c_str());
    Image rgh = LoadImage((base + "_rough.png").c_str());
    const bool ok = col.data && nor.data && rgh.data;
    if (ok) {
        for (Image* im : {&col, &nor, &rgh}) {
            ImageFormat(im, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
            if (im->width != kTex || im->height != kTex) {
                ImageResize(im, kTex, kTex);
            }
        }
        const uint8_t* c = static_cast<const uint8_t*>(col.data);
        const uint8_t* q = static_cast<const uint8_t*>(nor.data);
        const uint8_t* r = static_cast<const uint8_t*>(rgh.data);
        const size_t count = static_cast<size_t>(kTex) * kTex;
        double mean = 0;
        for (size_t i = 0; i < count; i++) {
            mean += (c[i * 4] * 0.2126 + c[i * 4 + 1] * 0.7152 + c[i * 4 + 2] * 0.0722) / 255.0;
        }
        mean = std::max(0.05, mean / static_cast<double>(count));
        const bool grey = kPhotoPainted[m] != 0;
        const float k = static_cast<float>(std::min(0.82 / mean, 1.5));   // contrast kept, a dark photo not blown out
        for (size_t i = 0; i < count; i++) {
            float rr = c[i * 4] / 255.0f, gg = c[i * 4 + 1] / 255.0f, bb = c[i * 4 + 2] / 255.0f;
            if (grey) {
                const float l = 0.82f + (rr * 0.2126f + gg * 0.7152f + bb * 0.0722f - static_cast<float>(mean)) * k;
                rr = gg = bb = l;
            }
            a[i * 4 + 0] = static_cast<uint8_t>(clamp01(rr) * 255);
            a[i * 4 + 1] = static_cast<uint8_t>(clamp01(gg) * 255);
            a[i * 4 + 2] = static_cast<uint8_t>(clamp01(bb) * 255);
            a[i * 4 + 3] = grey ? 255 : 0;   // how much the game's colour tints it
            n[i * 4 + 0] = q[i * 4 + 0];
            n[i * 4 + 1] = q[i * 4 + 1];
            n[i * 4 + 2] = q[i * 4 + 2];
            n[i * 4 + 3] = static_cast<uint8_t>(clamp01((1.0f - r[i * 4] / 255.0f) * 0.9f) * 255);   // gloss
        }
        gScale[m] = kPhotoScale[m];
    }
    UnloadImage(col);
    UnloadImage(nor);
    UnloadImage(rgh);
    return ok;
}

void Renderer::Impl::buildMaterials() {
    std::vector<uint8_t> alb(static_cast<size_t>(kTex) * kTex * 4 * kMatCount);
    std::vector<uint8_t> nrm(alb.size());
    for (int m = 0; m < kMatCount; m++) {
        uint8_t* a = alb.data() + static_cast<size_t>(m) * kTex * kTex * 4;
        uint8_t* n = nrm.data() + static_cast<size_t>(m) * kTex * kTex * 4;
        if (loadPhotoMaterial(static_cast<Mat>(m), a, n)) {
            continue;
        }
        procedural::generate(static_cast<Mat>(m), a, n);
    }
    GLfloat maxAniso = 1;
    glGetFloatv(GL_TEXTURE_MAX_ANISOTROPY_EXT, &maxAniso);
    glGetError();
    for (int pass = 0; pass < 2; pass++) {
        GLuint& t = pass == 0 ? albTex : nrmTex;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D_ARRAY, t);
        // Pass 0 (albedo): use GL_SRGB8_ALPHA8 for hardware sRGB decode to linear
        // Pass 1 (normal/roughness): keep as GL_RGBA8 (no sRGB decode)
        GLenum fmt = pass == 0 ? GL_SRGB8_ALPHA8 : GL_RGBA8;
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, fmt, kTex, kTex, kMatCount, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                     pass == 0 ? alb.data() : nrm.data());
        glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameterf(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_ANISOTROPY_EXT, std::min(8.0f, maxAniso));
        glGetError();
    }
}

void Renderer::Impl::ensureTargets(int w, int h) {
    if (w == fboW && h == fboH && ss == fboSS && hiFbo != 0) {
        return;
    }
    if (hiFbo != 0) {
        glDeleteFramebuffers(1, &hiFbo);
        glDeleteFramebuffers(2, loFbos);
        glDeleteFramebuffers(1, &distFbo);
        GLuint rbs[2] = {hiColor, hiDepth};
        glDeleteRenderbuffers(2, rbs);
        glDeleteTextures(2, loColors);
        glDeleteTextures(2, loDepths);
        glDeleteTextures(1, &distTex);
    }
    fboW = w;
    fboH = h;
    fboSS = ss;
    const int kSS = ss;
    auto makeRb = [](GLenum fmt, int rw, int rh) {
        GLuint rb = 0;
        glGenRenderbuffers(1, &rb);
        glBindRenderbuffer(GL_RENDERBUFFER, rb);
        glRenderbufferStorage(GL_RENDERBUFFER, fmt, rw, rh);
        return rb;
    };
    hiColor = makeRb(GL_RGBA8, w * kSS, h * kSS);
    hiDepth = makeRb(GL_DEPTH_COMPONENT24, w * kSS, h * kSS);
    glGenFramebuffers(1, &hiFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, hiFbo);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, hiColor);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, hiDepth);
    // The resolved colour is a texture, so the canvas can draw it with no readback and upload (#205).
    for (int i = 0; i < 2; i++) {
        glGenTextures(1, &loColors[i]);
        glBindTexture(GL_TEXTURE_2D, loColors[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenTextures(1, &loDepths[i]);   // a texture, so the distance pass can read it
        glBindTexture(GL_TEXTURE_2D, loDepths[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, w, h, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glGenFramebuffers(1, &loFbos[i]);
        glBindFramebuffer(GL_FRAMEBUFFER, loFbos[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, loColors[i], 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, loDepths[i], 0);
    }
    glGenTextures(1, &distTex);
    glBindTexture(GL_TEXTURE_2D, distTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, w, h, 0, GL_RED, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glGenFramebuffers(1, &distFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, distFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, distTex, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
    lo = 0;
    loFbo = loFbos[0];
    loColor = loColors[0];
}

Renderer::Renderer() : impl_(new Impl) {}
Renderer::~Renderer() = default;

bool Renderer::ready() {
    if (!impl_->tried) {
        SavedState s;
        if (IsWindowReady()) {
            rlDrawRenderBatchActive();
            s.save();
        }
        impl_->ok = impl_->init();
        if (IsWindowReady()) {
            s.restore();
        }
        if (!impl_->ok) {
            std::fprintf(stderr, "World3D: GPU renderer unavailable, using the raycaster\n");
        }
    }
    return impl_->ok;
}

bool Renderer::skinReady() { return ready() && impl_->skin.count > 0; }

void Renderer::setSoldiers(const std::vector<SkinActor>& actors) { impl_->actors = actors; }

void Renderer::setStatic(const MeshData& m) {
    if (!ready()) {
        return;
    }
    rlDrawRenderBatchActive();
    GLint vao = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
    // Give each pass its own compact vertex indices. A broken pane can shift
    // every global index without changing a single leaf.
    MeshData solid, panes, leaves;
    struct LocalIndices {
        uint32_t solid = UINT32_MAX, pane = UINT32_MAX, leaf = UINT32_MAX;
    };
    std::vector<LocalIndices> remap(m.v.size());
    for (size_t t = 0; t + 2 < m.idx.size(); t += 3) {
        const Vert& v = m.v[m.idx[t]];
        const int mt = static_cast<int>(v.mat + 0.5f) & 63;
        const bool leaf = mt == kFoliage || v.modelTex < -1.5f;
        MeshData& dst = leaf ? leaves : (mt == kGlass ? panes : solid);
        for (int k = 0; k < 3; ++k) {
            const uint32_t index = m.idx[t + k];
            LocalIndices& ids = remap[index];
            uint32_t& local = leaf ? ids.leaf : (mt == kGlass ? ids.pane : ids.solid);
            if (local == UINT32_MAX) {
                local = static_cast<uint32_t>(dst.v.size());
                dst.v.push_back(m.v[index]);
            }
            dst.idx.push_back(local);
        }
    }
    impl_->stat.upload(solid, false);
    impl_->glass.upload(panes, false);
    const MeshData& old = impl_->lastLeaves;
    if (leaves.idx != old.idx || leaves.v.size() != old.v.size() ||
        (!leaves.v.empty() && std::memcmp(leaves.v.data(), old.v.data(), leaves.v.size() * sizeof(Vert)) != 0)) {
        impl_->leaves.upload(leaves, false);
        impl_->lastLeaves = std::move(leaves);
    }
    impl_->uploadModelTextures();
    glBindVertexArray(static_cast<GLuint>(vao));
}

void Renderer::setDynamic(const MeshData& m) {
    if (!ready()) {
        return;
    }
    rlDrawRenderBatchActive();
    GLint vao = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
    impl_->dyn.upload(m, true);
    glBindVertexArray(static_cast<GLuint>(vao));
}

void Renderer::setSupersample(int ss) {
    impl_->ss = std::max(1, std::min(kSSMax, ss));   // the targets are remade on the next frame
}

void Renderer::setVeil(const MeshData& m) {
    if (!ready()) {
        return;
    }
    rlDrawRenderBatchActive();
    GLint vao = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
    impl_->veil.upload(m, true);
    glBindVertexArray(static_cast<GLuint>(vao));
}

namespace {
void uploadGrid(GLuint tex, int& curW, int& curH, const uint32_t* rgba, int w, int h, GLint filter) {
    GLint prev = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    if (w != curW || h != curH) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        curW = w;
        curH = h;
    } else {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev));
}
} // namespace

void Renderer::setPaint(const uint32_t* rgba, int w, int h, float cell, int layers) {
    if (!ready() || w <= 0 || h <= 0) {
        return;
    }
    rlDrawRenderBatchActive();
    uploadGrid(impl_->paintTex, impl_->paintW, impl_->paintH, rgba, w, h, GL_NEAREST);
    impl_->paintCell = cell;
    impl_->paintLayers = layers == 3 ? 3 : 2;
}

void Renderer::setZones(const uint32_t* rgba, int w, int h, float cell) {
    if (!ready() || w <= 0 || h <= 0) {
        return;
    }
    rlDrawRenderBatchActive();
    uploadGrid(impl_->zoneTex, impl_->zoneW, impl_->zoneH, rgba, w, h, GL_NEAREST);
    impl_->zoneCell = cell;
}

void Renderer::submit(const View& v) {
    if (!ready()) {
        return;
    }
    Impl& I = *impl_;
    rlDrawRenderBatchActive();
    SavedState saved;
    saved.save();
    I.ensureTargets(v.w, v.h);
    const int kSS = I.ss;

    // ---- camera: x right, y up, z along the view; a pinhole whose axis meets the screen at (cx, cy)
    // A tilted camera turns forward and up about the right axis (pitch + looks up).
    const float ca = static_cast<float>(std::cos(v.yaw)), sa = static_cast<float>(std::sin(v.yaw));
    const float cp = static_cast<float>(std::cos(v.pitch)), sp = static_cast<float>(std::sin(v.pitch));
    const float fwd[3] = {ca * cp, sa * cp, sp}, right[3] = {-sa, ca, 0}, up[3] = {-ca * sp, -sa * sp, cp};
    const float ex = static_cast<float>(v.ex), ey = static_cast<float>(v.ey), ez = static_cast<float>(v.ez);
    const float f = static_cast<float>(v.focal), W = static_cast<float>(v.w), H = static_cast<float>(v.h);
    const float n = static_cast<float>(v.nearZ), fa = static_cast<float>(v.farZ);
    const float A = (fa + n) / (fa - n), Bz = -2 * fa * n / (fa - n);
    const float kx = 2 * f / W, ox = 2 * static_cast<float>(v.cx) / W - 1;
    const float ky = 2 * f / H, oy = 1 - 2 * static_cast<float>(v.cy) / H;
    auto dot3 = [](const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    const float eye[3] = {ex, ey, ez};
    const float tr = -dot3(right, eye), tu = -dot3(up, eye), tf = -dot3(fwd, eye);
    // clip = P * V * p with V rows (right, up, fwd) and P the shifted pinhole.
    const float rows[4][4] = {
            {kx * right[0] + ox * fwd[0], kx * right[1] + ox * fwd[1], kx * right[2] + ox * fwd[2], kx * tr + ox * tf},
            {ky * up[0] + oy * fwd[0], ky * up[1] + oy * fwd[1], ky * up[2] + oy * fwd[2], ky * tu + oy * tf},
            {A * fwd[0], A * fwd[1], A * fwd[2], A * tf + Bz},
            {fwd[0], fwd[1], fwd[2], tf}};
    const M4 vp = fromRows(rows);

    // ---- the sun's view: an orthographic box around the eye, snapped to whole shadow texels so edges do not crawl
    float L[3] = {v.sunDir[0], v.sunDir[1], std::max(0.08f, v.sunDir[2])};
    {
        const float len = std::sqrt(dot3(L, L));
        for (float& c : L) {
            c /= len;
        }
    }
    const float lf[3] = {-L[0], -L[1], -L[2]};
    float lr[3] = {lf[1] * 0 - lf[2] * 1, lf[2] * 0 - lf[0] * 0, lf[0] * 1 - lf[1] * 0};   // lf x (0,0,1)
    {
        float len = std::sqrt(dot3(lr, lr));
        if (len < 1e-3f) {
            lr[0] = 1; lr[1] = 0; lr[2] = 0;
            len = 1;
        }
        for (float& c : lr) {
            c /= len;
        }
    }
    const float lu[3] = {lr[1] * lf[2] - lr[2] * lf[1], lr[2] * lf[0] - lr[0] * lf[2], lr[0] * lf[1] - lr[1] * lf[0]};
    const float centre[3] = {ex + ca * kShadowHalf * 0.5f, ey + sa * kShadowHalf * 0.5f, 0};
    const float texel = 2 * kShadowHalf / kShadowSize;
    const float cxl = std::floor(dot3(lr, centre) / texel) * texel, cyl = std::floor(dot3(lu, centre) / texel) * texel;
    const float czl = dot3(lf, centre);
    const float sx = 1 / kShadowHalf, sz = 1 / kShadowDepth;
    const float srows[4][4] = {{lr[0] * sx, lr[1] * sx, lr[2] * sx, -cxl * sx},
                               {lu[0] * sx, lu[1] * sx, lu[2] * sx, -cyl * sx},
                               {lf[0] * sz, lf[1] * sz, lf[2] * sz, -czl * sz},
                               {0, 0, 0, 1}};
    const M4 sunVP = fromRows(srows);
    auto drawActors = [&](GLuint prog) {
        if (I.skin.count == 0 || I.actors.empty()) return;
        glUniform1i(I.loc(prog,"uSkin"),1);
        for (const SkinActor& a : I.actors) {
            const float c=std::cos(a.facing),s=std::sin(a.facing),h=a.height;
            const float ar[4][4]={{-s*h,c*h,0,a.x},{c*h,s*h,0,a.y},{0,0,h,a.z},{0,0,0,1}};
            const M4 actor=fromRows(ar);
            glUniformMatrix4fv(I.loc(prog,"uActor"),1,GL_FALSE,actor.m);
            glUniformMatrix4fv(I.loc(prog,"uBones[0]"),kSoldierBones,GL_FALSE,a.bones.data());
            if (prog == I.mainProg) glUniform3fv(I.loc(prog,"uSkinColor[0]"),6,a.colors.data());
            I.dressed(a.style).draw();
        }
        glUniform1i(I.loc(prog,"uSkin"),0);
    };

    // --perf: GPU time of the world pass, read back in finish() (the fence has passed by then).
    if (perf::enabled() && kGpuTimer) {
        if (I.timer == 0) {
            glGenQueries(1, &I.timer);
        }
        glBeginQuery(GL_TIME_ELAPSED, I.timer);
        I.timing = true;
    }
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);

    // ---- shadow pass
    glBindFramebuffer(GL_FRAMEBUFFER, I.shadowFbo);
    glViewport(0, 0, kShadowSize, kShadowSize);
    glClear(GL_DEPTH_BUFFER_BIT);
    if (v.sunShadow > 0.01f) {
        glUseProgram(I.shadowProg);
        glUniformMatrix4fv(I.loc(I.shadowProg, "uSunVP"), 1, GL_FALSE, sunVP.m);
        glUniform1i(I.loc(I.shadowProg,"uSkin"),0);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(1.5f, 3.0f);
        I.stat.draw();
        I.dyn.draw();
        drawActors(I.shadowProg);
        if (I.shadowLeafProg != 0 && I.leaves.count > 0) {
            glUseProgram(I.shadowLeafProg);
            glUniformMatrix4fv(I.loc(I.shadowLeafProg, "uSunVP"), 1, GL_FALSE, sunVP.m);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D_ARRAY, I.albTex);
            glUniform1i(I.loc(I.shadowLeafProg, "uAlb"), 1);
            glActiveTexture(GL_TEXTURE6);
            glBindTexture(GL_TEXTURE_2D_ARRAY, I.modelAlbTex);
            glUniform1i(I.loc(I.shadowLeafProg, "uModelAlb"), 6);
            glActiveTexture(GL_TEXTURE0);
            I.leaves.draw();
        }
        glDisable(GL_POLYGON_OFFSET_FILL);
    }

    // ---- sky
    glBindFramebuffer(GL_FRAMEBUFFER, I.hiFbo);
    glViewport(0, 0, v.w * kSS, v.h * kSS);
    glClearColor(v.skyHorizon[0], v.skyHorizon[1], v.skyHorizon[2], 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    // Drawn after the solid surfaces, only where none was drawn (the depth is still clear): its clouds are too
    // costly to shade over the whole frame and then cover up.
    auto drawSky = [&] {
        glUseProgram(I.skyProg);
        const GLuint p = I.skyProg;
        glUniform3fv(I.loc(p, "uRight"), 1, right);
        glUniform3fv(I.loc(p, "uUp"), 1, up);
        glUniform3fv(I.loc(p, "uFwd"), 1, fwd);
        glUniform4f(I.loc(p, "uCam"), static_cast<float>(v.cx), static_cast<float>(v.cy), f, static_cast<float>(kSS));
        glUniform1f(I.loc(p, "uH"), H);
        glUniform3fv(I.loc(p, "uSkyT"), 1, v.skyTop);
        glUniform3fv(I.loc(p, "uSkyH"), 1, v.skyHorizon);
        glUniform3fv(I.loc(p, "uFog"), 1, v.fog);
        glUniform3fv(I.loc(p, "uSunDir"), 1, v.sunDir);
        glUniform3fv(I.loc(p, "uSunCol"), 1, v.sunCol);
        glUniform1f(I.loc(p, "uExposure"), v.exposure);
        glUniform1f(I.loc(p, "uSunDisc"), v.sunDisc ? 1.0f : 0.0f);
        glUniform1f(I.loc(p, "uStars"), v.stars ? 1.0f : 0.0f);
        glUniform1f(I.loc(p, "uClouds"), v.clouds);
        glUniform1f(I.loc(p, "uTime"), v.time);
        glUniform1f(I.loc(p, "uRainSheet"), v.rainSheet);
        glUniform1f(I.loc(p, "uSkyFogDensity"), v.fogPerUnit);
        glUniform1f(I.loc(p, "uCloudTime"), v.time);
        const float eyeP[3] = {static_cast<float>(v.ex), static_cast<float>(v.ey), static_cast<float>(v.ez)};
        glUniform3fv(I.loc(p, "uEye"), 1, eyeP);
        glBindVertexArray(I.skyVao);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    };

    // ---- the world
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    auto setupMain = [&](const GLuint p) {
        glUseProgram(p);
        glUniformMatrix4fv(I.loc(p, "uVP"), 1, GL_FALSE, vp.m);
        glUniformMatrix4fv(I.loc(p, "uSunVP"), 1, GL_FALSE, sunVP.m);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D_ARRAY, I.albTex);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D_ARRAY, I.nrmTex);
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, I.shadowTex);
        glActiveTexture(GL_TEXTURE4);
        glBindTexture(GL_TEXTURE_2D, I.paintTex);
        glActiveTexture(GL_TEXTURE5);
        glBindTexture(GL_TEXTURE_2D, I.zoneTex);
        glActiveTexture(GL_TEXTURE6);
        glBindTexture(GL_TEXTURE_2D_ARRAY, I.modelAlbTex);
        glUniform1i(I.loc(p, "uAlb"), 1);
        glUniform1i(I.loc(p, "uNrm"), 2);
        glUniform1i(I.loc(p, "uShadow"), 3);
        glUniform1i(I.loc(p, "uPaint"), 4);
        glUniform1i(I.loc(p, "uZone"), 5);
        glUniform1i(I.loc(p, "uModelAlb"), 6);
        glUniform1i(I.loc(p, "uPaintLayers"), I.paintLayers);
        glUniform2f(I.loc(p, "uPaintSize"), I.paintW * I.paintCell, std::max(1, I.paintH / I.paintLayers) * I.paintCell);
        glUniform2f(I.loc(p, "uZoneSize"), I.zoneW * I.zoneCell, std::max(1, I.zoneH / 2) * I.zoneCell);
        glUniform1f(I.loc(p, "uStorey"), v.storey);
        glUniform3fv(I.loc(p, "uSunDir"), 1, L);
        glUniform3fv(I.loc(p, "uSunCol"), 1, v.sunCol);
        glUniform1f(I.loc(p, "uExposure"), v.exposure);
        glUniform1f(I.loc(p, "uSunShadow"), v.sunShadow);
        glUniform3fv(I.loc(p, "uAmbOut"), 1, v.ambOut);
        glUniform3fv(I.loc(p, "uAmbIn"), 1, v.ambIn);
        glUniform3fv(I.loc(p, "uFog"), 1, v.fog);
        glUniform3fv(I.loc(p, "uSkyH"), 1, v.skyHorizon);
        glUniform3fv(I.loc(p, "uSkyT"), 1, v.skyTop);
        glUniform1f(I.loc(p, "uFogK"), v.fogPerUnit);
        glUniform1f(I.loc(p, "uFogMax"), v.fogMax);
        glUniform3fv(I.loc(p, "uEye"), 1, eye);
        glUniform3fv(I.loc(p, "uFwd"), 1, fwd);
        glUniform1f(I.loc(p, "uFlash"), v.flashlight * flashlight::intensity);
        glUniform4f(I.loc(p, "uBeam"), flashlight::edge, flashlight::core, flashlight::reach, flashlight::exponent);
        glUniform1f(I.loc(p, "uWet"), v.wet ? 1.0f : 0.0f);
        glUniform1f(I.loc(p, "uTime"), v.time);
        glUniform1f(I.loc(p, "uRain"), v.rain);
        glUniform1f(I.loc(p, "uFogGlow"), v.fogGlow);
        glUniform1f(I.loc(p, "uRainSheet"), v.rainSheet);
        glUniform1fv(I.loc(p, "uScale"), kMatCount, gScale);
        glUniform1fv(I.loc(p, "uDetile"), kMatCount, kDetile);
        glUniform1f(I.loc(p, "uShadowTexel"), 1.0f / kShadowSize);
        const int nl = std::min(kMaxLights, static_cast<int>(v.lights.size()));
        float lp[kMaxLights * 4], lc[kMaxLights * 4];
        for (int i = 0; i < nl; i++) {
            const PointLight& pl = v.lights[static_cast<size_t>(i)];
            lp[i * 4 + 0] = pl.x; lp[i * 4 + 1] = pl.y; lp[i * 4 + 2] = pl.z; lp[i * 4 + 3] = pl.radius;
            lc[i * 4 + 0] = pl.r; lc[i * 4 + 1] = pl.g; lc[i * 4 + 2] = pl.b; lc[i * 4 + 3] = pl.floorZ;
        }
        glUniform1i(I.loc(p, "uNL"), nl);
        if (nl > 0) {
            glUniform4fv(I.loc(p, "uLP"), nl, lp);
            glUniform4fv(I.loc(p, "uLC"), nl, lc);
        }
        glUniform1i(I.loc(p, "uGlassPass"), 0);
    };
    setupMain(I.mainProg);
    {
        const GLuint p = I.mainProg;
        glUniform1i(I.loc(p,"uSkin"),0);
        I.stat.draw();
        I.dyn.draw();
        drawActors(p);
        if (I.leafProg != 0 && I.leaves.count > 0) {
            setupMain(I.leafProg);   // the leaf cards, with their cut-out
            I.leaves.draw();
            glUseProgram(p);
        }
        glDepthFunc(GL_LEQUAL);   // the sky lies at the far plane: it passes only where the depth was left clear
        glDepthMask(GL_FALSE);
        drawSky();
        glDepthFunc(GL_LESS);
        glUseProgram(p);
        // Glass last: blended over what is behind it, without hiding it from the depth read back (so a soldier
        // behind a window still shows), and leaving the alpha that marks the ground alone.
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
        glDepthMask(GL_FALSE);
        // Veils (mist, dust) first, so mist outside a window is seen through the pane.
        glUniform1i(I.loc(p, "uGlassPass"), 2);
        I.veil.draw();
        glUniform1i(I.loc(p, "uGlassPass"), 1);
        I.glass.draw();
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glUniform1i(I.loc(p, "uGlassPass"), 0);
    }

    // ---- average the big frame down (2x2 per pixel), copy depth, read both back
    glBindFramebuffer(GL_READ_FRAMEBUFFER, I.hiFbo);
    I.lo ^= 1;   // the other resolve target: the canvas may still be drawing from the last one
    I.loFbo = I.loFbos[I.lo];
    I.loColor = I.loColors[I.lo];
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, I.loFbo);
    glBlitFramebuffer(0, 0, v.w * kSS, v.h * kSS, 0, 0, v.w, v.h, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glBlitFramebuffer(0, 0, v.w * kSS, v.h * kSS, 0, 0, v.w, v.h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    // Distance (negative on ground) from the resolved depth and colour, read back in finish() as one buffer (#205).
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, I.distFbo);
    glViewport(0, 0, v.w, v.h);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glUseProgram(I.distProg);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, I.loDepths[I.lo]);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, I.loColor);
    glUniform1i(I.loc(I.distProg, "uDepth"), 1);
    glUniform1i(I.loc(I.distProg, "uColor"), 2);
    glUniform1f(I.loc(I.distProg, "uA"), A);
    glUniform1f(I.loc(I.distProg, "uBz"), Bz);
    glBindVertexArray(I.skyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glActiveTexture(GL_TEXTURE0);
    // A fence behind the frame: finish() waits on it and only then reads the pixels back. (glReadPixels itself
    // blocks until the GPU is done, even into a pixel buffer on macOS, so it must not be issued here.)
    if (I.fence != nullptr) {
        glDeleteSync(I.fence);
    }
    if (I.timing) {
        glEndQuery(GL_TIME_ELAPSED);
    }
    I.fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    saved.restore();
    glFlush();   // start the GPU now, not at the next batch flush
    I.pending = true;
    I.pendW = v.w;
    I.pendH = v.h;
    I.pendA = A;
    I.pendBz = Bz;
}

unsigned Renderer::colorTexture() const {
    return impl_ ? impl_->loColor : 0u;
}

bool Renderer::finish(uint32_t* rgbaOut, float* depthOut, float* groundOut) {
    if (!impl_ || !impl_->pending) {
        return false;
    }
    Impl& I = *impl_;
    I.pending = false;
    const int w = I.pendW, h = I.pendH;
    const size_t count = static_cast<size_t>(w) * h;
    {
        PERF_SCOPE("w3d wait for GPU");
        if (I.fence != nullptr) {
            glClientWaitSync(I.fence, GL_SYNC_FLUSH_COMMANDS_BIT, 2000000000ull);   // 2 s at most
            glDeleteSync(I.fence);
            I.fence = nullptr;
        }
    }
    if (I.timing) {
        I.timing = false;
        GLuint64 ns = 0;
        glGetQueryObjectui64v(I.timer, GL_QUERY_RESULT, &ns);
        perf::add("gpu-side world pass (GPU ms)", ns / 1e6);
    }
    {
        PERF_SCOPE("w3d glReadPixels");
        GLint readFbo = 0;
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        I.readDepth.resize(count);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, I.distFbo);
        glReadPixels(0, 0, w, h, GL_RED, GL_FLOAT, I.readDepth.data());
        if (rgbaOut != nullptr) {   // colour only when the CPU will use it this frame (#205)
            I.readColor.resize(count);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, I.loFbo);
            glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, I.readColor.data());
        }
        glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readFbo));
    }

    PERF_SCOPE("w3d flip+depth convert");
    // GL rows run bottom-up. The distance pass put the view-axis distance in, negated on ground.
    const uint32_t* color = rgbaOut != nullptr ? I.readColor.data() : nullptr;
    const float* dist = I.readDepth.data();
    parallelFor(0, h, [&](int yBegin, int yEnd) {
        for (int y = yBegin; y < yEnd; y++) {
            const size_t src = static_cast<size_t>(h - 1 - y) * w, dst = static_cast<size_t>(y) * w;
            for (int x = 0; x < w; x++) {
                if (color != nullptr) {
                    rgbaOut[dst + x] = color[src + x] | 0xFF000000u;
                }
                const float d = dist[src + x];
                const bool groundPx = d < 0;
                depthOut[dst + x] = groundPx ? 1e9f : d;
                if (groundOut) {
                    groundOut[dst + x] = groundPx ? -d : 1e9f;
                }
            }
        }
    });
    return true;
}

} // namespace w3d
