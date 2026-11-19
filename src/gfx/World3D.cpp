#include "gfx/World3D.h"
#include "gfx/WorldModel.h"
#include "core/Parallel.h"
#include "core/PerfStats.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <string>

#include "raylib.h"
#include "rlgl.h"

#if defined(__EMSCRIPTEN__)
#include <GLES3/gl3.h>
#elif defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#define GL_GLEXT_PROTOTYPES
#include <GL/gl.h>
#include <GL/glext.h>
#endif

#if defined(__EMSCRIPTEN__)
constexpr bool kGpuTimer = false;   // WebGL2 has no GL_TIME_ELAPSED queries
#else
constexpr bool kGpuTimer = true;
#endif

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif

namespace w3d {

namespace {

constexpr int kSSMax = 2;         // the frame is drawn up to this many times larger each way, then averaged down (setSupersample)
constexpr int kProc = 256;        // the procedural textures are drawn at this size (then scaled up)
constexpr int kTex = 512;         // material texture size (photo textures load at this size)
constexpr int kShadowSize = 2048;
constexpr float kShadowHalf = 1900;   // shadow map covers this far around the eye
constexpr float kShadowDepth = 3500;
constexpr int kMaxLights = 32;

// World units covered by one repeat of each material's texture (the procedural ones).
constexpr float kScale[kMatCount] = {256, 128, 112, 300, 160, 200, 260, 64, 96, 48, 160,
                                     120, 120, 90, 128, 256, 128, 300, 100, 256, 1, 60, 140};
// The photo texture files (assets/textures/<name>_color/_normal/_rough.png) and the world units one of them covers:
// their real sizes (about 43 units to a metre). 0: no photo for that material.
const char* const kMatName[kMatCount] = {"plastic", "studs", "brick", "concrete", "planks", "grass", "asphalt",
                                         "diamond", "corrugated", "fabric", "tiles", "carpet", "gravel", "leaves",
                                         "ceiling", "glass", "pavers", "water", "rubber", "plaster", "foliage", "bark", "rocksoil"};
constexpr float kPhotoScale[kMatCount] = {0, 0, 62, 90, 90, 90, 100, 50, 70, 30, 80, 100, 50, 0, 155, 0, 60, 0, 60, 120, 0, 45, 140};
// 1: the game colours this material itself (painted plaster, concrete, carpet, sheet metal): the photo becomes grey
// detail under that colour. 0: the photo keeps its own colour (brick, wood, grass, asphalt ...).
constexpr int kPhotoPainted[kMatCount] = {0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 0, 1, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0};
// 1: random-looking, so a second, larger sample may be mixed in to hide the repeat; 0: a pattern (bricks, tiles,
// planks ...) whose second sample would draw a ghost grid over the first.
constexpr float kDetile[kMatCount] = {0, 0, 0, 1, 0, 1, 1, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 1, 1, 0, 0, 1};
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
uniform mat4 uVP;
uniform mat4 uSunVP;
uniform int uSkin;
uniform mat4 uActor;
uniform mat4 uBones[15];
uniform vec3 uSkinColor[6];
out vec3 vPos;
out vec3 vNrm;
out vec4 vCol;
flat out int vMatRaw;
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
    if (uSkin != 0) {
        int region = clamp(vMatRaw / 128, 0, 5);
        vCol.rgb = uSkinColor[region];
        vMatRaw = vMatRaw % 64;
    }
    vGlow = aGlow;
    vSun = uSunVP * vec4(vPos + vNrm * 2.0, 1.0);
    vModelUV = aModel.xy;
    vModelTex = aModel.z;
    gl_Position = uVP * vec4(vPos, 1.0);
}
)";

const char* kMainFs = R"(#version 330 core
in vec3 vPos;
in vec3 vNrm;
in vec4 vCol;
flat in int vMatRaw;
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
uniform float uTime;
uniform float uRain;
uniform float uFogGlow;   // 0..1: lamps glow in the air (rain, storm, fog; not clear weather)
uniform float uRainSheet; // 0..1: rain falling between you and what you see (0 under a roof)
uniform float uWet;
uniform int uNL;
uniform vec4 uLP[32];
uniform vec3 uLC[32];
uniform float uScale[23];
uniform float uDetile[23];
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

// Blood on the paint grid is drawn as soft, ragged pools, not as the grid's 16-unit squares (road lines and
// carpets keep their crisp edges): whether each of the four nearest cells holds blood, blended, roughed up by noise.
float pHash(vec2 q) { q = mod(q, 289.0); return fract(sin(dot(q, vec2(127.1, 311.7))) * 43758.5453); }   // (wrapped: sin of huge numbers is blocky)
float pNoise(vec2 q) {
    vec2 i = floor(q), f = fract(q);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(pHash(i), pHash(i + vec2(1, 0)), f.x), mix(pHash(i + vec2(0, 1)), pHash(i + vec2(1, 1)), f.x), f.y);
}
bool isBlood(vec4 c) { return c.a > 0.5 && c.r > 0.3 && c.g < 0.12 && c.b < 0.15; }
bool isPath(vec4 c) { return abs(c.r - 122.0 / 255.0) < 0.002 && abs(c.g - 98.0 / 255.0) < 0.002 &&
                             abs(c.b - 70.0 / 255.0) < 0.002 && abs(c.a - 150.0 / 255.0) < 0.002; }


// Is a point in the air inside a building (the zone grid's indoor flag, this floor), below its roof?
bool indoorAt(vec3 q) {
    vec2 zu = q.xy / uZoneSize;
    zu.y = clamp(zu.y, 0.0, 0.9999) * 0.5;
    return q.z < 175.0 && texture(uZone, zu).r > 0.5;
}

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
        frag = vec4(c, vCol.a);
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
    if (leafCard && tex.a < mix(0.45, 0.18, smoothstep(250.0, 1400.0, length(vPos - uEye)))) discard;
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

    // Floor paint: road lines, carpets, stairs, blood.
    bool ground = N.z > 0.7 && vPos.z < 1.0;
    bool otherGround = otherFloor && N.z > 0.7 && abs(abs(vPos.z) - uStorey) < 1.0;
    if ((ground && vPos.z > -0.1 && !otherFloor) || otherGround) {
        vec2 pu = vPos.xy / uPaintSize;
        pu.y = clamp(pu.y, 0.0, 0.9999) * 0.5 + rowBase;
        vec4 p = texture(uPaint, pu);
        ivec2 tsz = textureSize(uPaint, 0);
        // Only the dirt trail needs a soft edge. Keep the common ground and blood paths at one sample.
        if (isPath(p)) {
            ivec2 cell = ivec2(pu * vec2(tsz));
            vec2 f = fract(vPos.xy / (uPaintSize.x / float(tsz.x)));
            int y0 = int(rowBase * float(tsz.y) + 0.5), y1 = y0 + tsz.y / 2 - 1;
            float edge = 1.0;
            if (f.x < 0.48 && !isPath(texelFetch(uPaint, ivec2(max(cell.x - 1, 0), cell.y), 0)))
                edge = min(edge, smoothstep(0.0, 0.48, f.x));
            if (f.x > 0.52 && !isPath(texelFetch(uPaint, ivec2(min(cell.x + 1, tsz.x - 1), cell.y), 0)))
                edge = min(edge, smoothstep(0.0, 0.48, 1.0 - f.x));
            if (f.y < 0.48 && !isPath(texelFetch(uPaint, ivec2(cell.x, max(cell.y - 1, y0)), 0)))
                edge = min(edge, smoothstep(0.0, 0.48, f.y));
            if (f.y > 0.52 && !isPath(texelFetch(uPaint, ivec2(cell.x, min(cell.y + 1, y1)), 0)))
                edge = min(edge, smoothstep(0.0, 0.48, 1.0 - f.y));
            p.a *= edge;
        }
        if (!isBlood(p)) {
            alb = mix(alb, p.rgb * (0.82 + 0.18 * tex.r), p.a);
        }
        vec2 tc = pu * vec2(tsz) - 0.5;
        ivec2 c0 = ivec2(floor(tc));
        vec2 fr = fract(tc);
        float bl = 0.0;
        vec3 bc = vec3(0.0);
        for (int j = 0; j < 2; j++) {
            for (int i = 0; i < 2; i++) {
                // (only this floor's half of the stacked texture: the other floor's blood must not bleed in)
                int halfH = tsz.y / 2, y0 = int(rowBase * float(tsz.y) + 0.5);
                ivec2 at = c0 + ivec2(i, j);
                at = ivec2(clamp(at.x, 0, tsz.x - 1), clamp(at.y, y0, y0 + halfH - 1));
                vec4 q = texelFetch(uPaint, at, 0);
                float w = (i == 1 ? fr.x : 1.0 - fr.x) * (j == 1 ? fr.y : 1.0 - fr.y);
                if (isBlood(q)) {
                    bl += w;
                    bc += q.rgb * w;
                }
            }
        }
        if (bl > 0.0) {
            float rough = pNoise(vPos.xy * 0.07) * 0.55 + pNoise(vPos.xy * 0.23) * 0.3 + pNoise(vPos.xy * 0.61) * 0.15;
            float m = smoothstep(0.32, 0.62, bl + (rough - 0.5) * 0.85);
            alb = mix(alb, (bc / bl) * (0.9 + 0.1 * tex.r), m * 0.92);   // (wet: the floor's grain shows through little)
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
        float reach = abs(uLP[i].w);
        float side = uLP[i].w < 0.0 ? indoor : 1.0 - indoor;
        vec3 d = uLP[i].xyz - vPos;
        float dist = length(d);
        float att = clamp(1.0 - dist / reach, 0.0, 1.0) * side;
        att *= att;
        light += uLC[i] * att * (0.35 + 0.65 * max(dot(Np, d / max(dist, 0.001)), 0.0));
    }
    if (uFlash > 0.0) {
        vec3 d = vPos - uEye;
        float dist = length(d);
        vec3 dn = d / max(dist, 0.001);
        float cone = smoothstep(0.90, 0.975, dot(dn, uFwd));
        float fall = pow(max(0.0, 1.0 - dist / 1200.0), 1.5);
        light += vec3(1.0, 0.97, 0.9) * uFlash * 1.5 * cone * fall * max(dot(Np, -dn), 0.25);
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
            refl += uLC[i] * pow(max(dot(r, d / max(dist, 0.001)), 0.0), sharp) * near * (3.0 + 6.0 * puddle);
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
            glow += uLC[i] * exp(-d / (reach * 0.22)) * min(1.0, t / 60.0) * smoothstep(0.0, reach * 0.2, dist - t);
        }
        col += glow * uFogGlow * 0.35;
    }
    if (uGlassPass == 1) {
        // A pane: mostly clear head-on, more of a mirror at a glancing angle (the blend keeps the alpha below).
        float fres = pow(1.0 - max(dot(Np, V), 0.0), 3.0);
        frag = vec4(col, clamp(0.22 + 0.6 * fres + vGlow * 0.5, 0.0, 0.92));
        return;
    }
    // Alpha 0 marks the ground: it reads back as far away, so sprites standing on it are never cut off.
    frag = vec4(col, ground ? 0.0 : 1.0);
}
)";

const char* kSkyVs = R"(#version 330 core
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(p * 2.0 - 1.0, 1.0, 1.0);
}
)";

const char* kSkyFs = R"(#version 330 core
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
uniform float uCloudTime;   // seconds, not wrapped (the cloud drift must not jump)
out vec4 frag;
bool indoorAt(vec3 q) { return false; }   // (the sky has no zones; seen from indoors there are no sheets at all)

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
    if (uRainSheet > 0.0) {
        // Against the sky the streaks show grey, a shade darker or lighter than what is behind them.
        float rs = rainSheets(uEye, d, 1e5, uTime) * uRainSheet;
        col = mix(col, mix(uFog, vec3(0.8), 0.3), clamp(rs * 0.45, 0.0, 0.6));
    }
    frag = vec4(col, 1.0);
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
uniform mat4 uBones[15];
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

// ------------------------------------------------------------ procedural material textures

uint32_t hashU(int x, int y, int s) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + static_cast<uint32_t>(s) * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float hashF(int x, int y, int s) { return (hashU(x, y, s) & 0xFFFFFF) / 16777216.0f; }

// Tileable value noise: `period` cells across the texture.
float vnoise(float x, float y, int period, int seed) {
    const float fx = x * period / kProc, fy = y * period / kProc;
    const int ix = static_cast<int>(std::floor(fx)), iy = static_cast<int>(std::floor(fy));
    float tx = fx - ix, ty = fy - iy;
    tx = tx * tx * (3 - 2 * tx);
    ty = ty * ty * (3 - 2 * ty);
    auto at = [&](int a, int b) { return hashF(((a % period) + period) % period, ((b % period) + period) % period, seed); };
    const float a = at(ix, iy) + (at(ix + 1, iy) - at(ix, iy)) * tx;
    const float b = at(ix, iy + 1) + (at(ix + 1, iy + 1) - at(ix, iy + 1)) * tx;
    return a + (b - a) * ty;
}
float fbm(float x, float y, int period, int seed, int oct = 4) {
    float s = 0, amp = 0.5f, norm = 0;
    for (int i = 0; i < oct; i++) {
        s += amp * vnoise(x, y, period << i, seed + i * 17);
        norm += amp;
        amp *= 0.5f;
    }
    return s / norm;
}
// Distance to the nearest of `cells` x `cells` jittered points (tileable), and that point's id.
float worley(float x, float y, int cells, int seed, int* id) {
    const float fx = x * cells / kProc, fy = y * cells / kProc;
    const int ix = static_cast<int>(std::floor(fx)), iy = static_cast<int>(std::floor(fy));
    float best = 9;
    for (int j = -1; j <= 1; j++) {
        for (int i = -1; i <= 1; i++) {
            const int cx = ix + i, cy = iy + j;
            const int wx = ((cx % cells) + cells) % cells, wy = ((cy % cells) + cells) % cells;
            const float px = cx + 0.15f + 0.7f * hashF(wx, wy, seed), py = cy + 0.15f + 0.7f * hashF(wx, wy, seed + 1);
            const float d = std::hypot(px - fx, py - fy);
            if (d < best) {
                best = d;
                if (id != nullptr) {
                    *id = wx * 131 + wy;
                }
            }
        }
    }
    return best;
}

float clamp01(float v) { return std::max(0.0f, std::min(1.0f, v)); }

// albedo: rgb in 0..1 and how much the vertex colour tints it; height 0..1; gloss 0..1.
struct Texel {
    float r = 1, g = 1, b = 1, tint = 1, height = 0.5f, gloss = 0.2f;
};

Texel texelOf(Mat m, int x, int y) {
    Texel t;
    const float fx = static_cast<float>(x), fy = static_cast<float>(y);
    auto grey = [&](float v) { t.r = t.g = t.b = v; };
    switch (m) {
        case kPlastic: {
            const float n = fbm(fx, fy, 8, 1);
            grey(0.93f + 0.05f * n);
            t.height = 0.5f + 0.04f * n;
            t.gloss = 0.45f;
            break;
        }
        case kStuds: {
            const float u = std::fmod(fx, 32.0f) - 16, v = std::fmod(fy, 32.0f) - 16;
            const float d = std::hypot(u, v);
            grey(d < 10 ? 0.97f : 0.9f);
            t.height = d < 9 ? 1.0f : d < 11 ? 1.0f - (d - 9) / 2 : 0.3f;
            t.gloss = 0.5f;
            break;
        }
        case kBrick: {
            const int row = y / 32;
            const float off = (row & 1) ? 32.0f : 0.0f;
            const float u = std::fmod(fx + off, 64.0f), v = std::fmod(fy, 32.0f);
            const int col = static_cast<int>((fx + off) / 64.0f);
            const bool mortar = u < 4 || v < 4;
            const float n = fbm(fx, fy, 16, 3);
            if (mortar) {
                grey(0.66f + 0.1f * n);
                t.tint = 0;
                t.height = 0.15f;
            } else {
                const float var = 0.72f + 0.28f * hashF(col, row, 5);
                grey(var * (0.9f + 0.12f * n));
                t.height = 0.8f + 0.2f * n;
            }
            t.gloss = 0.08f;
            break;
        }
        case kConcrete: {
            const float n = fbm(fx, fy, 8, 7, 5);
            const float pore = vnoise(fx, fy, 128, 9) > 0.9f ? 0.9f : 1.0f;
            grey((0.8f + 0.2f * n) * pore);
            t.height = 0.5f + 0.3f * n - (pore < 1 ? 0.05f : 0);
            const float seam = std::fmod(fy, 128.0f);
            if (seam < 2) {
                grey(0.7f);
                t.height = 0.2f;
            }
            t.gloss = 0.1f;
            break;
        }
        case kPlanks: {
            const int plank = y / 64;
            const float v = std::fmod(fy, 64.0f);
            const float shift = hashF(plank, 0, 11) * kProc;
            const float u = std::fmod(fx + shift, static_cast<float>(kProc));
            const float grain = 0.5f + 0.5f * std::sin(fy * 0.35f + fbm(u, fy, 8, 13) * 9.0f);
            grey((0.78f + 0.14f * grain) * (0.85f + 0.15f * hashF(plank, 1, 12)));
            t.height = 0.75f + 0.1f * grain;
            if (v < 3 || std::fabs(u - 128) < 1.5f) {
                grey(0.45f);
                t.height = 0.1f;
            }
            t.gloss = 0.22f;
            break;
        }
        case kGrass: {
            const float n = fbm(fx, fy, 16, 15);
            const float blade = vnoise(fx, fy, 128, 17);
            grey(0.7f + 0.3f * blade * (0.7f + 0.3f * n));
            t.r *= 0.92f;
            t.b *= 0.85f;
            t.height = blade;
            t.gloss = 0.06f;
            break;
        }
        case kAsphalt: {
            const float speck = vnoise(fx, fy, 128, 19);
            const float n = fbm(fx, fy, 8, 21);
            grey(0.82f + 0.14f * n + (speck > 0.8f ? 0.15f : 0.0f));
            t.height = 0.5f + 0.4f * speck;
            t.gloss = 0.12f;
            break;
        }
        case kDiamond: {
            const float u = std::fmod(fx, 32.0f) - 16, v = std::fmod(fy, 32.0f) - 16;
            const float k = (x / 32 + y / 32) & 1 ? 1.0f : -1.0f;
            const float d = std::fabs(u * 0.6f + k * v * 0.6f) + std::fabs(u * 0.25f - k * v * 0.25f);
            grey(0.82f + 0.08f * fbm(fx, fy, 8, 23));
            t.height = d < 5 ? 1.0f : 0.4f;
            t.gloss = 0.75f;
            break;
        }
        case kCorrugated: {
            const float rib = 0.5f + 0.5f * std::sin(fx / kProc * 6.2831853f * 8);
            grey(0.82f + 0.12f * rib + 0.06f * fbm(fx, fy, 8, 25));
            t.height = rib;
            t.gloss = 0.4f;
            break;
        }
        case kFabric: {
            const bool warp = ((x / 4) + (y / 4)) & 1;
            const float n = fbm(fx, fy, 16, 27);
            grey(0.82f + 0.12f * n + (warp ? 0.04f : -0.04f));
            t.height = 0.5f + (warp ? 0.2f : -0.2f) * std::sin((warp ? fx : fy) * 0.785f);
            // Bags: bulge across each 128 x 64 tile.
            const float bu = std::fmod(fx + ((y / 64) & 1) * 64, 128.0f) / 128.0f, bv = std::fmod(fy, 64.0f) / 64.0f;
            t.height = 0.25f * t.height + 0.75f * std::sin(bu * 3.14159f) * std::sin(bv * 3.14159f);
            t.gloss = 0.03f;
            break;
        }
        case kTiles: {
            const float u = std::fmod(fx, 64.0f), v = std::fmod(fy, 64.0f);
            const bool grout = u < 3 || v < 3;
            if (grout) {
                grey(0.55f);
                t.tint = 0.3f;
                t.height = 0.2f;
            } else {
                grey((0.9f + 0.1f * hashF(x / 64, y / 64, 29)) * (0.95f + 0.05f * fbm(fx, fy, 8, 31)));
                t.height = 0.8f;
            }
            t.gloss = 0.6f;
            break;
        }
        case kCarpet: {
            const float n = vnoise(fx, fy, 128, 33), m2 = fbm(fx, fy, 8, 35);
            grey(0.8f + 0.12f * n + 0.08f * m2);
            t.height = 0.5f + 0.3f * n;
            t.gloss = 0.0f;
            break;
        }
        case kRockSoil:
        case kGravel: {
            int id = 0;
            const float d = worley(fx, fy, 24, 37, &id);
            const float v = hashF(id, 0, 39);
            grey(0.65f + 0.35f * v);
            t.r *= 1.0f + 0.06f * hashF(id, 1, 39);
            t.height = clamp01(1.0f - d * 1.6f);
            if (d > 0.5f) {
                grey(0.45f);
            }
            t.gloss = 0.1f;
            break;
        }
        case kLeaves: {
            int id = 0;
            const float d = worley(fx, fy, 20, 41, &id);
            const float v = hashF(id, 0, 43);
            grey(0.6f + 0.45f * v * clamp01(1.2f - d));
            t.height = clamp01(1.0f - d);
            t.gloss = 0.25f;
            break;
        }
        case kCeiling: {
            const float u = std::fmod(fx, 128.0f), v = std::fmod(fy, 128.0f);
            const bool grid = u < 4 || v < 4;
            const float speck = vnoise(fx, fy, 128, 45);
            grey(grid ? 0.6f : 0.92f - 0.06f * (speck > 0.7f ? 1 : 0));
            t.tint = grid ? 0.0f : 1.0f;
            t.height = grid ? 0.2f : 0.6f;
            t.gloss = 0.05f;
            break;
        }
        case kGlass: {
            grey(1.0f);
            t.height = 0.5f;
            t.gloss = 1.0f;
            break;
        }
        case kPavers: {
            const int row = y / 64;
            const float off = (row & 1) ? 64.0f : 0.0f;
            const float u = std::fmod(fx + off, 128.0f), v = std::fmod(fy, 64.0f);
            const bool joint = u < 4 || v < 4;
            const int stone = static_cast<int>((fx + off) / 128.0f) * 7 + row;
            if (joint) {
                grey(0.5f);
                t.tint = 0.4f;
                t.height = 0.1f;
            } else {
                grey((0.82f + 0.18f * hashF(stone, 2, 47)) * (0.92f + 0.08f * fbm(fx, fy, 16, 49)));
                const float edge = std::min(std::min(u - 4, 124 - u), std::min(v - 4, 60 - v));
                t.height = 0.6f + 0.4f * clamp01(edge / 6.0f);
            }
            t.gloss = 0.12f;
            break;
        }
        case kWater: {
            const float n = fbm(fx, fy, 8, 51);
            grey(0.9f + 0.1f * n);
            t.height = n;
            t.gloss = 1.0f;
            break;
        }
        case kRubber: {
            grey(0.9f + 0.06f * fbm(fx, fy, 16, 53));
            t.height = 0.5f;
            t.gloss = 0.15f;
            break;
        }
        case kPlaster: {
            const float n = fbm(fx, fy, 16, 55, 5);
            grey(0.94f + 0.06f * n);
            t.height = 0.5f + 0.12f * n;
            t.gloss = 0.08f;
            break;
        }
        case kFoliage: {
            // A cluster of leaves on a clear card (alpha = leaf), denser toward the middle and clear at the edges so
            // the card's square never shows. Each leaf a pointed oval with a midrib, its own green.
            struct Leaf {
                float x, y, c, s, len, wid, r, g, b;
            };
            static const std::vector<Leaf> leaves = [] {
                std::vector<Leaf> out;
                uint32_t h = 0x1EAF5EEDu;
                auto rnd = [&h] {
                    h ^= h << 13;
                    h ^= h >> 17;
                    h ^= h << 5;
                    return (h >> 8) * (1.0f / 16777216.0f);
                };
                for (int i = 0; i < 110; i++) {
                    const float a = rnd() * 6.2831853f, rr = std::sqrt(rnd()) * kProc * 0.38f;
                    const float ang = rnd() * 6.2831853f;
                    const float tone = rnd();
                    out.push_back({kProc * 0.5f + std::cos(a) * rr, kProc * 0.5f + std::sin(a) * rr, std::cos(ang),
                                   std::sin(ang), 16 + rnd() * 16, 6 + rnd() * 5, 0.16f + 0.14f * tone,
                                   0.32f + 0.22f * tone + 0.06f * rnd(), 0.10f + 0.08f * tone});
                }
                return out;
            }();
            t.tint = 0;   // (alpha is coverage here: see the shader)
            t.r = 0.22f;   // the empty texels leaf-coloured, so mipmapping blends no grey fringe into the edges
            t.g = 0.36f;
            t.b = 0.15f;
            t.height = 0.3f;
            t.gloss = 0.25f;
            float best = -1;
            for (const Leaf& l : leaves) {
                const float dx = fx - l.x, dy = fy - l.y;
                const float u = dx * l.c + dy * l.s, v = -dx * l.s + dy * l.c;   // along, across the leaf
                const float k = u / l.len;
                if (k < -1 || k > 1) {
                    continue;
                }
                const float halfW = l.wid * std::sqrt(std::max(0.0f, 1 - k * k)) * (1 - 0.35f * k);   // pointed tip
                if (std::fabs(v) > halfW) {
                    continue;
                }
                const float rib = std::fabs(v) < 0.7f ? 0.8f : 1.0f;
                const float shade = 0.85f + 0.3f * (1 - std::fabs(v) / std::max(0.5f, halfW));
                if (l.y > best) {   // later (lower) leaves on top
                    best = l.y;
                    t.r = l.r * shade * rib;
                    t.g = l.g * shade * rib;
                    t.b = l.b * shade * rib;
                    t.tint = 1;   // covered
                    t.height = 0.5f + 0.3f * (1 - std::fabs(v) / std::max(0.5f, halfW));
                }
            }
            break;
        }
        case kBark: {
            const float n = fbm(fx * 0.5f, fy * 2.0f, 16, 71, 5);
            t.r = 0.30f + 0.12f * n;
            t.g = 0.24f + 0.09f * n;
            t.b = 0.18f + 0.06f * n;
            t.tint = 0;
            t.height = n;
            break;
        }
        default:
            break;
    }
    return t;
}

constexpr float kBump[kMatCount] = {0.5f, 6, 5, 1.6f, 4, 4, 2.5f, 5, 7, 3, 4, 2, 6, 5, 3, 0, 5, 1.5f, 1, 1.5f, 3, 6, 6};

// ------------------------------------------------------------ GL state saved around a frame

struct SavedState {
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

struct SkinVert {
    float x,y,z,nx,ny,nz;
    uint8_t r,g,b,a;
    float mat;
    uint8_t bone[4];
    float weight[4];
};
static_assert(sizeof(SkinVert) == 52, "MHSK vertex layout changed");

struct SkinMesh {
    GLuint vao=0,vbo=0;
    GLsizei count=0;
    void load(const std::string& path) {
        std::ifstream f(path, std::ios::binary);
        char magic[4]{}; uint32_t version=0,n=0;
        if (!f.read(magic,4) || std::memcmp(magic,"MHSK",4)!=0 ||
            !f.read(reinterpret_cast<char*>(&version),4) ||
            !f.read(reinterpret_cast<char*>(&n),4) || version!=1 || n==0 || n>300000 || n%3) return;
        float pivots[kSoldierBones*3];
        if (!f.read(reinterpret_cast<char*>(pivots),sizeof(pivots))) return;
        std::vector<SkinVert> data(n);
        if (!f.read(reinterpret_cast<char*>(data.data()),static_cast<std::streamsize>(n*sizeof(SkinVert)))) return;
        for (const SkinVert& v : data) {
            float sum=0;
            for (int i=0;i<4;i++) {
                if (v.bone[i]>=kSoldierBones || !std::isfinite(v.weight[i]) || v.weight[i]<0) return;
                sum+=v.weight[i];
            }
            if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z) ||
                !std::isfinite(v.nx) || !std::isfinite(v.ny) || !std::isfinite(v.nz) ||
                std::fabs(sum-1.0f)>0.005f) return;
        }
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
        glDisableVertexAttribArray(4); glVertexAttrib1f(4,0);
        glDisableVertexAttribArray(5); glVertexAttrib3f(5,0,0,-1);
        count=static_cast<GLsizei>(n);
    }
    void draw() const { if(count) {glBindVertexArray(vao);glDrawArrays(GL_TRIANGLES,0,count);} }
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
    void setPaint(const uint32_t* rgba, int w, int h, float cell) override;
    void setZones(const uint32_t* rgba, int w, int h, float cell) override;

    void submit(const View& view) override;
    bool finish(uint32_t* rgbaOut, float* depthOut, float* groundOut = nullptr) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};


struct Renderer::Impl {
    bool tried = false, ok = false;
    GLuint mainProg = 0, skyProg = 0, shadowProg = 0, skyVao = 0;
    GLuint leafProg = 0, shadowLeafProg = 0;   // the same with the leaf cards' cut-out (GpuMesh leaves)
    GLuint albTex = 0, nrmTex = 0, modelAlbTex = 0;
    size_t modelTexCount = 0;
    GLuint shadowFbo = 0, shadowTex = 0;
    GLuint hiFbo = 0, hiColor = 0, hiDepth = 0, loFbo = 0, loColor = 0, loDepth = 0;
    int fboW = 0, fboH = 0, fboSS = 0;
    int ss = kSSMax;   // samples per pixel each way (setSupersample)
    GLuint paintTex = 0, zoneTex = 0;
    int paintW = 0, paintH = 0, zoneW = 0, zoneH = 0;
    float paintCell = 1, zoneCell = 1;
    GpuMesh stat, dyn, glass;   // glass: the static mesh's panes, drawn last and see-through
    GpuMesh leaves;             // the static mesh's leaf cards: drawn by leafProg (the only program that discards)
    GpuMesh veil;               // see-through mist and dust (vertex alpha is the cover), drawn blended before the glass
    SkinMesh skin;
    std::vector<SkinActor> actors;
    std::vector<uint32_t> readColor;
    std::vector<float> readDepth;
    // The last submitted frame, read back in finish() once its fence has passed.
    GLsync fence = nullptr;
    GLuint timer = 0;     // --perf GPU timer query
    bool timing = false;
    bool pending = false;
    int pendW = 0, pendH = 0;
    float pendA = 0, pendBz = 0;

    bool init();
    void buildMaterials();
    void uploadModelTextures();
    void ensureTargets(int w, int h);
    GLint loc(GLuint p, const char* n) const { return glGetUniformLocation(p, n); }
};

bool Renderer::Impl::init() {
    tried = true;
    if (!IsWindowReady()) {
        return false;
    }
    mainProg = link(kMainVs, kMainFs);
    {
        std::string leafFs = kMainFs;
        leafFs.insert(leafFs.find('\n') + 1, "#define LEAF_PASS\n");
        leafProg = link(kMainVs, leafFs.c_str());
        shadowLeafProg = link(kShadowVs, kShadowLeafFs);
    }
    skyProg = link(kSkyVs, kSkyFs);
    shadowProg = link(kShadowVs, kShadowFs);
    if (mainProg == 0 || skyProg == 0 || shadowProg == 0) {
        return false;
    }
    glGenVertexArrays(1, &skyVao);
    buildMaterials();
    skin.load(gSkinPath);

    glGenFramebuffers(1, &shadowFbo);
    glGenTextures(1, &shadowTex);
    glBindTexture(GL_TEXTURE_2D, shadowTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, kShadowSize, kShadowSize, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
#if defined(__EMSCRIPTEN__)
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);   // WebGL2 has no border colour
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
#else
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    const float border[4] = {1, 1, 1, 1};
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);
#endif
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowTex, 0);
#if defined(__EMSCRIPTEN__)
    const GLenum none = GL_NONE;
    glDrawBuffers(1, &none);
#else
    glDrawBuffer(GL_NONE);
#endif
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
    std::vector<uint8_t> pa(static_cast<size_t>(kProc) * kProc * 4), pn(pa.size());
    std::vector<float> height(static_cast<size_t>(kProc) * kProc);
    for (int m = 0; m < kMatCount; m++) {
        uint8_t* a = alb.data() + static_cast<size_t>(m) * kTex * kTex * 4;
        uint8_t* n = nrm.data() + static_cast<size_t>(m) * kTex * kTex * 4;
        if (loadPhotoMaterial(static_cast<Mat>(m), a, n)) {
            continue;
        }
        // No photo: the procedural texture.
        std::vector<float> gloss(static_cast<size_t>(kProc) * kProc);
        for (int y = 0; y < kProc; y++) {
            for (int x = 0; x < kProc; x++) {
                const Texel t = texelOf(static_cast<Mat>(m), x, y);
                const size_t i = static_cast<size_t>(y) * kProc + x;
                pa[i * 4 + 0] = static_cast<uint8_t>(clamp01(t.r) * 255);
                pa[i * 4 + 1] = static_cast<uint8_t>(clamp01(t.g) * 255);
                pa[i * 4 + 2] = static_cast<uint8_t>(clamp01(t.b) * 255);
                pa[i * 4 + 3] = static_cast<uint8_t>(clamp01(t.tint) * 255);
                height[i] = t.height;
                gloss[i] = t.gloss;
            }
        }
        const float k = kBump[m];
        for (int y = 0; y < kProc; y++) {
            for (int x = 0; x < kProc; x++) {
                auto h = [&](int xx, int yy) {
                    return height[static_cast<size_t>((yy + kProc) % kProc) * kProc + (xx + kProc) % kProc];
                };
                const float dx = (h(x + 1, y) - h(x - 1, y)) * k;
                const float dy = (h(x, y + 1) - h(x, y - 1)) * k;
                const float len = std::sqrt(dx * dx + dy * dy + 1);
                const size_t i = static_cast<size_t>(y) * kProc + x;
                pn[i * 4 + 0] = static_cast<uint8_t>((-dx / len * 0.5f + 0.5f) * 255);
                pn[i * 4 + 1] = static_cast<uint8_t>((-dy / len * 0.5f + 0.5f) * 255);
                pn[i * 4 + 2] = static_cast<uint8_t>((1 / len * 0.5f + 0.5f) * 255);
                pn[i * 4 + 3] = static_cast<uint8_t>(clamp01(gloss[i]) * 255);
            }
        }
        // No photo: the procedural one, scaled up (wrapping, bilinear).
        for (int pass = 0; pass < 2; pass++) {
            const uint8_t* src = pass == 0 ? pa.data() : pn.data();
            uint8_t* dst = pass == 0 ? a : n;
            for (int y = 0; y < kTex; y++) {
                for (int x = 0; x < kTex; x++) {
                    const float sx = (x + 0.5f) * kProc / kTex - 0.5f, sy = (y + 0.5f) * kProc / kTex - 0.5f;
                    const int x0 = static_cast<int>(std::floor(sx)), y0 = static_cast<int>(std::floor(sy));
                    const float fx = sx - x0, fy = sy - y0;
                    for (int c = 0; c < 4; c++) {
                        auto at = [&](int xx, int yy) {
                            return static_cast<float>(src[(static_cast<size_t>((yy + kProc) % kProc) * kProc + (xx + kProc) % kProc) * 4 + c]);
                        };
                        const float v = (at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx) * (1 - fy)
                                      + (at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx) * fy;
                        dst[(static_cast<size_t>(y) * kTex + x) * 4 + c] = static_cast<uint8_t>(std::lround(v));
                    }
                }
            }
        }
    }
    GLfloat maxAniso = 1;
    glGetFloatv(GL_TEXTURE_MAX_ANISOTROPY_EXT, &maxAniso);
    glGetError();
    for (int pass = 0; pass < 2; pass++) {
        GLuint& t = pass == 0 ? albTex : nrmTex;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D_ARRAY, t);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, kTex, kTex, kMatCount, 0, GL_RGBA, GL_UNSIGNED_BYTE,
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
        glDeleteFramebuffers(1, &loFbo);
        GLuint rbs[4] = {hiColor, hiDepth, loColor, loDepth};
        glDeleteRenderbuffers(4, rbs);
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
    loColor = makeRb(GL_RGBA8, w, h);
    loDepth = makeRb(GL_DEPTH_COMPONENT24, w, h);
    glGenFramebuffers(1, &hiFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, hiFbo);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, hiColor);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, hiDepth);
    glGenFramebuffers(1, &loFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, loFbo);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, loColor);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, loDepth);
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
    // Panes go in a mesh of their own: drawn after everything else, blended, so the scene behind shows through. The
    // solid triangles index the full vertex list (uploaded once, straight from m); the panes keep only the vertices
    // they use (they used to carry a second copy of the whole list).
    std::vector<uint32_t> solidIdx, leafIdx;
    MeshData panes;
    std::vector<uint32_t> remap(m.v.size(), UINT32_MAX);
    solidIdx.reserve(m.idx.size());
    for (size_t t = 0; t + 2 < m.idx.size(); t += 3) {
        const int mt = static_cast<int>(m.v[m.idx[t]].mat + 0.5f) & 63;
        if (mt == kFoliage || m.v[m.idx[t]].modelTex < -1.5f) {
            leafIdx.insert(leafIdx.end(), {m.idx[t], m.idx[t + 1], m.idx[t + 2]});   // drawn by the leaf program
            continue;
        }
        if (mt != kGlass) {
            solidIdx.insert(solidIdx.end(), {m.idx[t], m.idx[t + 1], m.idx[t + 2]});
            continue;
        }
        for (int k = 0; k < 3; k++) {
            uint32_t& r = remap[m.idx[t + k]];
            if (r == UINT32_MAX) {
                r = static_cast<uint32_t>(panes.v.size());
                panes.v.push_back(m.v[m.idx[t + k]]);
            }
            panes.idx.push_back(r);
        }
    }
    impl_->stat.upload(m.v, solidIdx, false);
    impl_->leaves.upload(m.v, leafIdx, false);   // (its own copy of the vertices: simple, and only the static mesh)
    impl_->glass.upload(panes, false);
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

void Renderer::setPaint(const uint32_t* rgba, int w, int h, float cell) {
    if (!ready() || w <= 0 || h <= 0) {
        return;
    }
    rlDrawRenderBatchActive();
    uploadGrid(impl_->paintTex, impl_->paintW, impl_->paintH, rgba, w, h, GL_NEAREST);
    impl_->paintCell = cell;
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
            I.skin.draw();
        }
        glUniform1i(I.loc(prog,"uSkin"),0);
    };

    // --perf: GPU time of the world pass, read back in finish() (the fence has passed by then).
    if (perf::enabled() && kGpuTimer) {
        if (I.timer == 0) {
            glGenQueries(1, &I.timer);
        }
#if !defined(__EMSCRIPTEN__)
        glBeginQuery(GL_TIME_ELAPSED, I.timer);
#endif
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
        glUniform1f(I.loc(p, "uSunDisc"), v.sunDisc ? 1.0f : 0.0f);
        glUniform1f(I.loc(p, "uStars"), v.stars ? 1.0f : 0.0f);
        glUniform1f(I.loc(p, "uClouds"), v.clouds);
        glUniform1f(I.loc(p, "uTime"), std::fmod(v.time, 1000.0f));
        glUniform1f(I.loc(p, "uRainSheet"), v.rainSheet);
        glUniform1f(I.loc(p, "uCloudTime"), std::fmod(v.time, 20000.0f));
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
        glUniform2f(I.loc(p, "uPaintSize"), I.paintW * I.paintCell, std::max(1, I.paintH / 2) * I.paintCell);   // two stacked grids
        glUniform2f(I.loc(p, "uZoneSize"), I.zoneW * I.zoneCell, std::max(1, I.zoneH / 2) * I.zoneCell);
        glUniform1f(I.loc(p, "uStorey"), v.storey);
        glUniform3fv(I.loc(p, "uSunDir"), 1, L);
        glUniform3fv(I.loc(p, "uSunCol"), 1, v.sunCol);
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
        glUniform1f(I.loc(p, "uFlash"), v.flashlight);
        glUniform1f(I.loc(p, "uWet"), v.wet ? 1.0f : 0.0f);
        glUniform1f(I.loc(p, "uTime"), std::fmod(v.time, 1000.0f));
        glUniform1f(I.loc(p, "uRain"), v.rain);
        glUniform1f(I.loc(p, "uFogGlow"), v.fogGlow);
        glUniform1f(I.loc(p, "uRainSheet"), v.rainSheet);
        glUniform1fv(I.loc(p, "uScale"), kMatCount, gScale);
        glUniform1fv(I.loc(p, "uDetile"), kMatCount, kDetile);
        glUniform1f(I.loc(p, "uShadowTexel"), 1.0f / kShadowSize);
        const int nl = std::min(kMaxLights, static_cast<int>(v.lights.size()));
        float lp[kMaxLights * 4], lc[kMaxLights * 3];
        for (int i = 0; i < nl; i++) {
            const PointLight& pl = v.lights[static_cast<size_t>(i)];
            lp[i * 4 + 0] = pl.x; lp[i * 4 + 1] = pl.y; lp[i * 4 + 2] = pl.z; lp[i * 4 + 3] = pl.radius;
            lc[i * 3 + 0] = pl.r; lc[i * 3 + 1] = pl.g; lc[i * 3 + 2] = pl.b;
        }
        glUniform1i(I.loc(p, "uNL"), nl);
        if (nl > 0) {
            glUniform4fv(I.loc(p, "uLP"), nl, lp);
            glUniform3fv(I.loc(p, "uLC"), nl, lc);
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
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, I.loFbo);
    glBlitFramebuffer(0, 0, v.w * kSS, v.h * kSS, 0, 0, v.w, v.h, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glBlitFramebuffer(0, 0, v.w * kSS, v.h * kSS, 0, 0, v.w, v.h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    // A fence behind the frame: finish() waits on it and only then reads the pixels back. (glReadPixels itself
    // blocks until the GPU is done, even into a pixel buffer on macOS, so it must not be issued here.)
    if (I.fence != nullptr) {
        glDeleteSync(I.fence);
    }
    if (I.timing) {
#if !defined(__EMSCRIPTEN__)
        glEndQuery(GL_TIME_ELAPSED);
#endif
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

bool Renderer::finish(uint32_t* rgbaOut, float* depthOut, float* groundOut) {
    if (!impl_ || !impl_->pending) {
        return false;
    }
    Impl& I = *impl_;
    I.pending = false;
    const int w = I.pendW, h = I.pendH;
    const float A = I.pendA, Bz = I.pendBz;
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
#if !defined(__EMSCRIPTEN__)
        glGetQueryObjectui64v(I.timer, GL_QUERY_RESULT, &ns);
#endif
        perf::add("gpu-side world pass (GPU ms)", ns / 1e6);
    }
    {
        PERF_SCOPE("w3d glReadPixels");
        GLint readFbo = 0;
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, I.loFbo);
        I.readColor.resize(count);
        I.readDepth.resize(count);
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, I.readColor.data());
        glReadPixels(0, 0, w, h, GL_DEPTH_COMPONENT, GL_FLOAT, I.readDepth.data());
        glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readFbo));
    }

    PERF_SCOPE("w3d flip+depth convert");
    // GL rows run bottom-up; depth goes back to distance along the view axis.
    const uint32_t* color = I.readColor.data();
    const float* depth = I.readDepth.data();
    parallelFor(0, h, [&](int yBegin, int yEnd) {
        for (int y = yBegin; y < yEnd; y++) {
            const size_t src = static_cast<size_t>(h - 1 - y) * w, dst = static_cast<size_t>(y) * w;
            for (int x = 0; x < w; x++) {
                const uint32_t c = color[src + x];
                rgbaOut[dst + x] = c | 0xFF000000u;
                const float d = depth[src + x];
                const bool solid = d < 0.99999f;
                const float dist = solid ? Bz / ((2 * d - 1) - A) : 1e9f;
                const bool groundPx = (c >> 24) < 128;
                depthOut[dst + x] = groundPx ? 1e9f : dist;
                if (groundOut) {
                    groundOut[dst + x] = groundPx ? dist : 1e9f;
                }
            }
        }
    });
    return true;
}

} // namespace w3d
