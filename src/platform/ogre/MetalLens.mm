#import <Metal/Metal.h>
#include "MetalLens.h"

#include "core/Balance.h"
#include "core/EyeAdapt.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <stdexcept>
#include <vector>

namespace platform {
namespace {

// The uniforms, packed in float4s so the C++ and MSL layouts agree.
struct Uniforms {
    float a[4];         // aspect, distortion, aberration, glare
    float b[4];         // dirt, desaturation, blur, tunnel
    float c[4];         // dim, grain, time, lod bias
    float vig[4];       // r0, r1, max, night vision on
    float nvg[4];       // tint rgb, gain
    float res[4];       // logical width, height, persistence, 1: write linear light for the sRGB window
    float flash[4];     // lightning: x before the lens (through the night vision tube), y over the finished picture
    int drops[4];       // count
    float dropA[lens::Params::kMaxDrops * 4];
    float dropB[lens::Params::kMaxDrops * 4];
};

NSString* const kShader = @R"(
#include <metal_stdlib>
using namespace metal;

struct Uniforms {
    float4 a, b, c, vig, nvg, res, flash;
    int4 drops;
    float4 dropA[64];
    float4 dropB[64];
};
struct Pixel { float4 pos [[position]]; float2 uv; };

// A triangle over the whole target. uv is legacy's fragTexCoord: (0, 0) bottom left, y up.
vertex Pixel lensVertex(uint i [[vertex_id]]) {
    const float2 p = float2((i << 1) & 2, i & 2);
    return {float4(p * 2.0 - 1.0, 0, 1), p};
}

// Legacy's textures hold the picture bottom row first; Metal's top row first.
float2 flip(float2 uv) { return float2(uv.x, 1.0 - uv.y); }
float glmod(float x, float y) { return x - y * floor(x / y); }
float2 glmod(float2 x, float2 y) { return x - y * floor(x / y); }
float3 toLinear(float3 c) { c = clamp(c, 0.0, 1.0); return select(pow((c + 0.055) / 1.055, float3(2.4)), c / 12.92, c <= 0.04045); }

constexpr sampler trilinear(filter::linear, mip_filter::linear, address::clamp_to_edge);
constexpr sampler bilinear(filter::linear, address::clamp_to_edge);

fragment float4 directPixel(Pixel in [[stage_in]], texture2d<float> src [[texture(0)]]) {
    return float4(src.read(uint2(in.pos.xy)).rgb, 1.0);
}

// HDR: the world frame is linear half float. The one tone map (core/ToneMap.h's curve) after eye adaptation; the sRGB
// target encodes the result.
fragment float4 resolvePixel(Pixel in [[stage_in]], texture2d<float> src [[texture(0)]],
                             constant float2& u [[buffer(0)]]) {   // gain, knee
    const float3 x = max(src.read(uint2(in.pos.xy)).rgb * u.x, 0.0);
    const float width = 1.0 - u.y;
    const float3 excess = max(x - u.y, float3(0.0));
    return float4(min(x, float3(u.y)) + width * (1.0 - exp(-excess / width)), 1.0);
}

// Log2 luminance of one cell of the frame (four taps); the mip chain's last level is the average.
fragment float4 meterPixel(Pixel in [[stage_in]], texture2d<float> src [[texture(0)]]) {
    const float2 st = flip(in.uv), o = float2(0.25 / 64.0);
    float sum = 0.0;
    for (int j = -1; j <= 1; j += 2)
        for (int i = -1; i <= 1; i += 2) {
            const float3 c = src.sample(bilinear, st + o * float2(i, j)).rgb;
            sum += log2(max(dot(c, float3(.2126, .7152, .0722)), 1e-3));
        }
    return float4(sum * 0.25);
}

// The sRGB frame is decoded on sample. Approximate perceptual brightness for
// contrast decisions only, keeping all colour reconstruction in linear light.
float edgeLuma(float3 rgb) {
    return sqrt(max(0.0, dot(rgb, float3(.2126, .7152, .0722))));
}

// Estimate the edge tangent from diagonal luma differences. Limit the span on
// shallow gradients and reject the wider reconstruction if it crosses an edge.
fragment float4 smoothPixel(Pixel in [[stage_in]], texture2d<float> src [[texture(0)]]) {
    float2 uv = flip(in.uv), px = 1.0 / float2(src.get_width(), src.get_height());
    float3 center = src.read(uint2(in.pos.xy)).rgb;
    float m = edgeLuma(center);
    float a = edgeLuma(src.sample(bilinear, uv - px).rgb);
    float b = edgeLuma(src.sample(bilinear, uv + px * float2(1,-1)).rgb);
    float c = edgeLuma(src.sample(bilinear, uv + px * float2(-1,1)).rgb);
    float d = edgeLuma(src.sample(bilinear, uv + px).rgb);
    float lo = min(m, min(min(a,b), min(c,d))), hi = max(m, max(max(a,b), max(c,d)));
    if (hi - lo < max(.012, hi * .125)) return float4(center, 1);
    float2 dir = float2(c+d-a-b, a+c-b-d);
    float reduce = max((a+b+c+d)*.03125, .008);
    dir = clamp(dir / (min(abs(dir.x), abs(dir.y)) + reduce), -6.0, 6.0) * px;
    float3 inner = .5 * (src.sample(bilinear, uv-dir/6.0).rgb + src.sample(bilinear, uv+dir/6.0).rgb);
    float3 wide = .5 * inner + .25 * (src.sample(bilinear, uv-dir*.5).rgb + src.sample(bilinear, uv+dir*.5).rgb);
    float l = edgeLuma(wide);
    return float4(mix(center, l < lo || l > hi ? inner : wide, .8), 1);
}

float viewZ(depth2d<float> depth, uint2 p, float4 u) {
    float z = depth.read(p);
    return u.x * u.y / mix(u.x, u.y, u.w > 0 ? z : 1.0-z);
}

// Opposing horizon slopes cancel on flat surfaces. Ignore distant depth
// discontinuities and fade before the projected search radius becomes subpixel.
fragment float4 contactPixel(Pixel in [[stage_in]], depth2d<float> depth [[texture(0)]],
                             constant float4& u [[buffer(0)]]) {
    int2 p = int2(in.pos.xy), size = int2(depth.get_width(), depth.get_height());
    float z = viewZ(depth, uint2(p), u);
    float scale = u.z / z;
    float radius = min(24.0, 12.0 * scale); // 60 world units per metre
    if (radius < 1.0 || z >= u.y * .999) return float4(1);
    float ao = 0;
    for (int i = 0; i < 4; ++i) {
        float2 axis = i == 0 ? float2(1,0) : i == 1 ? float2(0,1) :
                      i == 2 ? float2(.707,.707) : float2(.707,-.707);
        for (int j = 0; j < 2; ++j) {
            int2 delta = int2(round(axis * max(1.0, radius * (j == 0 ? .3 : 1.0))));
            if (any(p < int2(abs(delta))) || any(p + int2(abs(delta)) >= size)) continue;
            float2 dz = z - float2(viewZ(depth, uint2(p+delta), u), viewZ(depth, uint2(p-delta), u));
            float lateral = length(float2(delta)) / scale;
            float2 slopes = dz * rsqrt(dz*dz + lateral*lateral);
            float2 falloff = 1.0 - smoothstep(5.0, 22.0, abs(dz));
            // Reject the pair together. A distant tap must not leave its
            // opposite slope unbalanced on a receding floor or wall.
            ao += saturate(slopes.x + slopes.y - .08) * min(falloff.x, falloff.y);
        }
    }
    return float4(float3(1.0 - .035 * ao * smoothstep(1.0, 3.0, radius)), 1);
}

float3 extractLight(float3 c) {
    float l = dot(c, float3(.2126,.7152,.0722));
    return c * smoothstep(.8, 1.0, max(l, max(c.r,max(c.g,c.b))*.92));
}

fragment float4 brightPixel(Pixel in [[stage_in]], texture2d<float> scene [[texture(0)]],
                            constant float2& outputSize [[buffer(0)]]) {
    float2 footprint = float2(scene.get_width(), scene.get_height()) / outputSize;
    if (all(footprint <= 2.0))
        return float4(extractLight(scene.sample(bilinear, flip(in.uv)).rgb), 1);
    float2 start = floor(in.pos.xy) * footprint, end = start + footprint;
    float3 sum = 0;
    for (uint y = uint(start.y); y < min(end.y, float(scene.get_height())); ++y)
        for (uint x = uint(start.x); x < min(end.x, float(scene.get_width())); ++x) {
            float2 q = float2(x,y);
            float2 w = min(q+1.0,end) - max(q,start);
            sum += extractLight(scene.read(uint2(x,y)).rgb) * w.x * w.y;
        }
    return float4(sum / (footprint.x * footprint.y), 1);
}

// A night vision frame (display values) into the window.
fragment float4 copyPixel(Pixel in [[stage_in]], texture2d<float> src [[texture(0)]]) {
    return float4(toLinear(src.sample(bilinear, flip(in.uv)).rgb), 1.0);
}

// F05e: the aim focus (legacy Game::applyAimFocus).
struct FocusU { float4 size; float4 k; };   // size: logical w, h, small w, h; k: strength
fragment float4 focusDown(Pixel in [[stage_in]], texture2d<float> scene [[texture(0)]], constant FocusU& u [[buffer(0)]]) {
    // Each small texel is the mean of a 4 x 4 block of logical pixels (sampled at logical pixel centres, where the
    // filter averages the 2 x 2 drawable pixels under each).
    const float2 st = flip(in.uv) * u.size.zw;   // small texel coordinates (top row first)
    const float2 base = floor(st) * 4.0;
    float3 sum = 0.0;
    for (int j = 0; j < 4; ++j)
        for (int i = 0; i < 4; ++i)
            sum += scene.sample(bilinear, (base + float2(i, j) + 0.5) / u.size.xy).rgb;
    return float4(sum / 16.0, 1.0);
}
fragment float4 focusBox(Pixel in [[stage_in]], texture2d<float> src [[texture(0)]], constant FocusU& u [[buffer(0)]]) {
    constexpr sampler nearest(filter::nearest, address::clamp_to_edge);
    const float2 st = flip(in.uv);
    const float2 step = (u.k.y > 0.5 ? float2(1.0, 0.0) : float2(0.0, 1.0)) / u.size.zw;
    float3 c = src.sample(nearest, st - step).rgb + src.sample(nearest, st).rgb + src.sample(nearest, st + step).rgb;
    return float4(c / 3.0, 1.0);
}
fragment float4 focusBlend(Pixel in [[stage_in]], texture2d<float> scene [[texture(0)]], texture2d<float> soft [[texture(1)]],
                           constant FocusU& u [[buffer(0)]]) {
    const float2 st = flip(in.uv);
    const float3 sharp = scene.sample(bilinear, st).rgb;
    const float2 n = in.uv * 2.0 - 1.0;
    const float t = (length(n) - 0.3) / 0.55;
    const float w = t > 0.0 ? smoothstep(0.0, 1.0, min(1.0, t)) * u.k.x : 0.0;
    return float4(mix(sharp, soft.sample(bilinear, st).rgb, w), 1.0);   // linear HDR, tone mapped later
}

bool sweat0(float kind) { return kind > 0.5 && kind < 1.5; }
float hash12(float2 p) { return fract(sin(dot(p, float2(12.9898, 78.233))) * 43758.5453); }

float tube(float L, float haloL, float avgL, float gainIn) {
    const float gain = gainIn * 5.0 / (1.0 + avgL * gainIn * 5.0 * 1.2);
    const float e = L * gain + smoothstep(0.35, 0.85, haloL) * 0.9 + 0.03;
    return 1.0 - exp(-e * 1.5);
}

float2 warp(float2 uv, float k, float aspect) {
    float2 p = uv * 2.0 - 1.0;
    const float2 q = float2(p.x * aspect, p.y);
    p *= (1.0 + k * dot(q, q)) / (1.0 + k * aspect * aspect);
    return p * 0.5 + 0.5;
}

// Legacy kLensFs, line for line.
fragment float4 lensPixel(Pixel in [[stage_in]], constant Uniforms& u [[buffer(0)]],
                          texture2d<float> texture0 [[texture(0)]], texture2d<float> uBright [[texture(1)]],
                          texture2d<float> uDirt [[texture(2)]], texture2d<float> uPrev [[texture(3)]]) {
    const float uAspect = u.a.x, uDistort = u.a.y, uAberr = u.a.z, uGlare = u.a.w;
    const float uDirtAmt = u.b.x, uDesat = u.b.y, uBlur = u.b.z, uTunnel = u.b.w;
    const float uDim = u.c.x, uGrain = u.c.y, uTime = u.c.z, uLodBias = u.c.w;
    const float3 uVig = u.vig.xyz;
    const float uNvg = u.vig.w, uNvgGain = u.nvg.w;
    const float3 uNvgTint = u.nvg.rgb;
    const float2 uRes = u.res.xy;
    const float uPersist = u.res.z;
    const float2 fragTexCoord = in.uv;
    float2 uv = fragTexCoord;
    float glowOut = 1.0;

    const float2 qp = (uv * 2.0 - 1.0) * float2(uAspect, 1.0);
    float2 refrQ = float2(0.0);
    float blood = 0.0, grime = 0.0, rim = 0.0, spec = 0.0;
    for (int i = 0; i < 64; i++) {
        if (i >= u.drops.x) break;
        const float4 a = u.dropA[i];
        const float4 b = u.dropB[i];
        if (abs(qp.x - a.x) > a.z * 1.3 || qp.y < a.y - a.z * 1.3 || qp.y > a.y + b.x + a.z * 1.3) continue;
        float2 dv = qp - a.xy;
        const float fi = float(i);
        const float2 rad = length(a.xy) > 0.001 ? normalize(a.xy) : float2(0.0, 1.0);
        const float stretch = sweat0(b.y) ? 1.0 : 1.0 + 0.5 * fract(fi * 0.618);
        dv = float2(dot(dv, rad) / stretch, dot(dv, float2(-rad.y, rad.x)));
        const float ang = atan2(dv.y, dv.x);
        const float wob = 1.0 + 0.05 * sin(3.0 * ang + fi * 1.7) + 0.035 * sin(7.0 * ang + fi * 2.9) + 0.02 * sin(13.0 * ang + fi * 0.6);
        float d = length(dv) / (a.z * wob);
        float h = d < 1.0 ? sqrt(1.0 - d * d) : 0.0;
        float edge = 1.0 - smoothstep(0.85, 1.0, d);
        if (b.x > 0.0005 && qp.y > a.y && qp.y < a.y + b.x) {
            const float ty = (qp.y - a.y) / b.x;
            const float dt = abs(qp.x - a.x) / (a.z * mix(0.42, 0.15, ty));
            const float th = dt < 1.0 ? (1.0 - dt * dt) * 0.5 * (1.0 - 0.6 * ty) : 0.0;
            if (th > h) {
                h = th;
                edge = 1.0 - smoothstep(0.7, 1.0, dt);
                d = dt;
            }
        }
        if (h <= 0.0) continue;
        const float w = a.w * edge;
        const bool sweat = b.y > 0.5 && b.y < 1.5;
        refrQ += (a.xy - qp) * (sweat ? 1.4 : 0.25) * h * w;
        const float thick = pow(h, 1.6) * w;
        if (b.y < 0.5) blood = max(blood, thick); else if (b.y > 1.5) grime = max(grime, thick);
        const float shine = sweat ? 1.0 : 0.6;
        rim = max(rim, w * smoothstep(0.6, 0.97, d) * shine);
        spec = max(spec, a.w * shine * (1.0 - smoothstep(0.0, 0.35, length(qp - (a.xy + float2(-0.30, 0.34) * a.z)) / a.z)));
    }
    uv += refrQ / float2(uAspect, 1.0) * 0.5;

    const float2 uvG = warp(uv, uDistort, uAspect);
    const float2 q = (uv * 2.0 - 1.0) * float2(uAspect, 1.0);
    const float fr = uAberr * dot(q, q);
    const float2 uvR = 0.5 + (uvG - 0.5) * (1.0 + fr);
    const float2 uvB = 0.5 + (uvG - 0.5) * (1.0 - fr);
    float3 tapR = texture0.sample(trilinear, flip(clamp(uvR, 0.0, 1.0)), level(0.0)).rgb;
    float3 tapG = texture0.sample(trilinear, flip(clamp(uvG, 0.0, 1.0)), level(0.0)).rgb;
    float3 tapB = texture0.sample(trilinear, flip(clamp(uvB, 0.0, 1.0)), level(0.0)).rgb;
    // A small light on a dark field can land in just one radial tap.
    // Restore the centre sample at both the point and its displaced ghosts.
    float3 lumaWeights = float3(0.2126, 0.7152, 0.0722);
    float3 levels = float3(dot(tapR, lumaWeights), dot(tapG, lumaWeights), dot(tapB, lumaWeights));
    float peak = max(levels.x, max(levels.y, levels.z));
    float floorL = min(levels.x, min(levels.y, levels.z));
    float midL = levels.x + levels.y + levels.z - peak - floorL;
    float pointMask = (1.0 - smoothstep(0.12, 0.30, midL)) * smoothstep(0.025, 0.14, peak - midL);
    float3 col = mix(float3(tapR.r, tapG.g, tapB.b), tapG, pointMask);

    // Lightning painted into the picture before the lens (legacy's canvas colour 235, 240, 255).
    col = mix(col, float3(235.0, 240.0, 255.0) / 255.0, u.flash.x);

    const float rEdge = uNvg > 0.5 ? length((fragTexCoord * 2.0 - 1.0) * float2(uAspect, 1.0)) / 0.97
                                   : length(fragTexCoord * 2.0 - 1.0);
    const float soft = uBlur * (0.3 + 0.7 * smoothstep(0.15, 1.0, rEdge));
    if (soft > 0.01) {
        const float lod = uLodBias + soft * 2.2;
        const float2 o = float2(1.0 / uAspect, 1.0) * (0.004 + 0.012 * soft);
        float3 b = texture0.sample(trilinear, flip(clamp(uvG, 0.0, 1.0)), level(lod)).rgb * 0.28;
        b += texture0.sample(trilinear, flip(clamp(uvG + float2(o.x, o.y * 0.3), 0.0, 1.0)), level(lod)).rgb * 0.18;
        b += texture0.sample(trilinear, flip(clamp(uvG - float2(o.x, o.y * 0.3), 0.0, 1.0)), level(lod)).rgb * 0.18;
        b += texture0.sample(trilinear, flip(clamp(uvG + float2(-o.x * 0.3, o.y), 0.0, 1.0)), level(lod)).rgb * 0.18;
        b += texture0.sample(trilinear, flip(clamp(uvG + float2(o.x * 0.3, -o.y), 0.0, 1.0)), level(lod)).rgb * 0.18;
        col = mix(col, b, min(1.0, soft * 1.3));
    }

    float3 avg = float3(0.0);
    const float3 d = uDirt.sample(bilinear, uv).rgb;   // (legacy reads the dirt map unflipped)
    if ((uGlare > 0.0 || uDirtAmt > 0.0) && uNvg < 0.5) {
        const float3 g1 = uBright.sample(trilinear, flip(uvG), level(1.0)).rgb;
        const float3 g2 = uBright.sample(trilinear, flip(uvG), level(3.0)).rgb;
        const float3 g3 = uBright.sample(trilinear, flip(uvG), level(5.0)).rgb;
        const float3 g4 = uBright.sample(trilinear, flip(uvG), level(6.5)).rgb;
        col += (g1 * 0.18 + g2 * 0.30 + g3 * 0.32 + g4 * 0.18) * (0.5 * uGlare);
        col += uBright.sample(trilinear, flip(float2(1.0) - uvG), level(4.5)).rgb * float3(0.45, 0.65, 1.0) * (0.10 * uGlare);
        avg = uBright.sample(trilinear, float2(0.5), level(12.0)).rgb;
        col += avg * (0.05 * uGlare);
        const float dust = d.r + d.b * 0.5;
        const float3 local = uBright.sample(trilinear, flip(uvG), level(3.5)).rgb;
        const float3 wide = uBright.sample(trilinear, flip(uvG), level(7.0)).rgb;
        float3 pointy = max(local - wide, float3(0.0));
        pointy = pointy * pointy * 3.0;
        col += (dust * (pointy * 1.6 + wide * 0.12) + d.g * pointy * 1.4) * uDirtAmt;
        col *= 1.0 - 0.035 * uDirtAmt * d.r;
    } else {
        avg = float3(0.25);
    }

    col = col * exp(-blood * float3(0.7, 5.0, 5.6)) + float3(0.11, 0.008, 0.006) * smoothstep(0.0, 0.3, blood);
    col = mix(col, col * float3(0.30, 0.26, 0.22) + float3(0.02, 0.018, 0.015), clamp(grime * 1.6, 0.0, 0.9));
    col *= 1.0 - rim * 0.35;
    col += spec * (0.12 + avg * 0.8) * float3(1.0, 0.97, 0.94);
    const float dropT = dot(exp(-blood * float3(0.7, 5.0, 5.6)), float3(0.2126, 0.7152, 0.0722))
                      * (1.0 - 0.73 * clamp(grime * 1.6, 0.0, 0.9)) * (1.0 - rim * 0.35);

    if (uNvg > 0.5) {
        const float3 lw = float3(0.2126, 0.7152, 0.0722);
        float L = dot(col, lw);
        const float haloL = dot(texture0.sample(trilinear, flip(clamp(uvG, 0.0, 1.0)), level(uLodBias + 3.5)).rgb, lw) * 0.55
                          + dot(texture0.sample(trilinear, flip(clamp(uvG, 0.0, 1.0)), level(uLodBias + 5.5)).rgb, lw) * 0.45;
        const float avgL = dot(texture0.sample(trilinear, float2(0.5), level(14.0)).rgb, lw);
        const float2 tp = (fragTexCoord * 2.0 - 1.0) * float2(uAspect, 1.0);
        const float tr = length(tp) / 0.97;
        const float Lsoft = dot(texture0.sample(trilinear, flip(clamp(uvG, 0.0, 1.0)), level(uLodBias + 2.0)).rgb, lw) * dropT;
        L = mix(L, Lsoft, smoothstep(0.62, 0.98, tr));
        float v = tube(L, haloL, avgL, uNvgGain);
        v *= 1.0 - 0.4 * smoothstep(0.45, 1.0, tr);
        v *= 1.0 - smoothstep(0.965, 1.0, tr);
        v = max(v, uPrev.sample(bilinear, flip(fragTexCoord)).a * uPersist);
        glowOut = v;
        const float2 pix = floor(fragTexCoord * uRes);
        const float tq = glmod(floor(uTime * 30.0), 89.0);
        const float n = hash12(pix + float2(tq * 13.0, tq * 29.0));
        v += (n - 0.5) * 0.28 * (1.0 - smoothstep(0.0, 0.75, v));
        v += step(0.9975, hash12(pix * 0.73 + float2(tq * 7.0, tq * 3.0))) * 0.45 * (1.0 - v);
        const float2 hp = fragTexCoord * uRes / 2.6;
        const float2 hr = float2(1.0, 1.7320508);
        const float2 ha = glmod(hp, hr) - hr * 0.5;
        const float2 hb = glmod(hp - hr * 0.5, hr) - hr * 0.5;
        const float hx = length(dot(ha, ha) < dot(hb, hb) ? ha : hb);
        v *= 1.0 - 0.06 * smoothstep(0.32, 0.52, hx);
        v *= smoothstep(0.004, 0.012, length(tp - float2(0.31, -0.22)));
        v *= smoothstep(0.002, 0.008, length(tp - float2(-0.44, 0.37)));
        v *= smoothstep(0.003, 0.009, length(tp - float2(0.12, 0.58)));
        v *= 1.0 - smoothstep(0.965, 1.0, tr);
        col = uNvgTint * v + (float3(1.0) - uNvgTint) * (v * v * v * 0.55);
    }

    const float lum = dot(col, float3(0.2126, 0.7152, 0.0722));
    col = mix(col, float3(lum) * float3(1.0, 0.98, 0.96), uDesat);
    col *= 1.0 - uDim;
    col *= 1.0 - uTunnel * smoothstep(0.25, 1.15, rEdge);

    if (uGrain > 0.0) {
        const float lumG = dot(col, float3(0.2126, 0.7152, 0.0722));
        const float2 pix = floor(fragTexCoord * uRes);
        const float tq = glmod(floor(uTime * 24.0), 97.0);
        const float n = fract(sin(dot(pix + float2(tq * 17.0, tq * 31.0), float2(12.9898, 78.233))) * 43758.5453) - 0.5;
        col += n * 0.05 * uGrain * (1.0 - smoothstep(0.04, 0.45, lumG));
    }

    const float r = length(uv * 2.0 - 1.0);
    col *= 1.0 - smoothstep(uVig.x, uVig.y, r) * uVig.z;
    const float2 e = min(uvG, float2(1.0) - uvG);
    col *= clamp(min(e.x, e.y) * 30.0 + 1.0, 0.0, 1.0);
    // Lightning over the finished picture (legacy's canvas fill after the lens, 235, 240, 255), in display values.
    col = mix(clamp(col, 0.0, 1.0), float3(235.0, 240.0, 255.0) / 255.0, u.flash.y);   // over the clipped picture

    // Legacy writes display values. The window is sRGB: hand it linear light. Night vision keeps display values and
    // the glow in alpha in its own frame for the next one (copyPixel then decodes).
    return u.res.w > 0.5 ? float4(toLinear(col), 1.0) : float4(clamp(col, 0.0, 1.0), glowOut);
}
)";

constexpr int kDirtW = 640, kDirtH = 427;

} // namespace

struct MetalLens::Impl {
    id<MTLDevice> device = nil;
    id<MTLRenderPipelineState> lensToWindow = nil, lensToHistory = nil, bright = nil, copy = nil;
    id<MTLRenderPipelineState> direct = nil, smoothScene = nil, smoothWindow = nil, contact = nil;
    int lastSmooth = -1;
    NSUInteger lastWidth = 0, lastHeight = 0;
    id<MTLRenderPipelineState> focusDown = nil, focusBox = nil, focusBlend = nil;
    id<MTLTexture> small[2] = {nil, nil};
    id<MTLTexture> focusCopy = nil, ldr = nil, meterTex = nil;
    id<MTLRenderPipelineState> resolve = nil, meter = nil;
    static constexpr int kMeterSlots = 4;   // more than the frames in flight
    id<MTLBuffer> meterOut[kMeterSlots] = {};
    int meterSlot = 0;
    float gain = 1;
    // Written by the GPU's completion handler, so metering never waits on the GPU.
    std::shared_ptr<std::atomic<float>> metered = std::make_shared<std::atomic<float>>(NAN);
    MTLPixelFormat windowFormat = MTLPixelFormatInvalid;
    id<MTLTexture> scene = nil, sceneView = nil, brightTex = nil, dirt = nil, history[2] = {nil, nil};
    int historyCur = 0;
    bool historyValid = false;

    id<MTLRenderPipelineState> pipeline(id<MTLLibrary> lib, NSString* fragment, MTLPixelFormat format, bool multiply = false) {
        auto desc = [MTLRenderPipelineDescriptor new];
        desc.vertexFunction = [lib newFunctionWithName:@"lensVertex"];
        desc.fragmentFunction = [lib newFunctionWithName:fragment];
        desc.colorAttachments[0].pixelFormat = format;
        if (multiply) {
            desc.colorAttachments[0].blendingEnabled = YES;
            desc.colorAttachments[0].sourceRGBBlendFactor = MTLBlendFactorZero;
            desc.colorAttachments[0].destinationRGBBlendFactor = MTLBlendFactorSourceColor;
            desc.colorAttachments[0].sourceAlphaBlendFactor = MTLBlendFactorZero;
            desc.colorAttachments[0].destinationAlphaBlendFactor = MTLBlendFactorOne;
        }
        NSError* error = nil;
        auto state = [device newRenderPipelineStateWithDescriptor:desc error:&error];
        if (!state) throw std::runtime_error(std::string("Lens pipeline: ") + error.localizedDescription.UTF8String);
        return state;
    }

    void load(id<MTLDevice> d, MTLPixelFormat format) {
        if (device == d && windowFormat == format) return;
        device = d;
        windowFormat = format;
        NSError* error = nil;
        auto lib = [device newLibraryWithSource:kShader options:nil error:&error];
        if (!lib) throw std::runtime_error(std::string("Lens shader: ") + error.localizedDescription.UTF8String);
        lensToWindow = pipeline(lib, @"lensPixel", format);
        lensToHistory = pipeline(lib, @"lensPixel", MTLPixelFormatBGRA8Unorm);
        bright = pipeline(lib, @"brightPixel", MTLPixelFormatRGBA8Unorm);
        direct = pipeline(lib, @"directPixel", format);
        smoothWindow = pipeline(lib, @"smoothPixel", format);
        smoothScene = pipeline(lib, @"smoothPixel", MTLPixelFormatBGRA8Unorm_sRGB);
        contact = nil;   // made for the frame's format on first use
        resolve = pipeline(lib, @"resolvePixel", format);
        meter = pipeline(lib, @"meterPixel", MTLPixelFormatR16Float);
        focusCopy = ldr = meterTex = nil;
        copy = pipeline(lib, @"copyPixel", format);
        focusDown = pipeline(lib, @"focusDown", MTLPixelFormatRGBA16Float);
        focusBox = pipeline(lib, @"focusBox", MTLPixelFormatRGBA16Float);
        focusBlend = nil;   // made for the frame's format on first use
        const std::vector<uint8_t> px = lens::dirtMap(kDirtW, kDirtH, 0x5EEDu);
        auto desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:kDirtW
                                                                       height:kDirtH mipmapped:NO];
        dirt = [device newTextureWithDescriptor:desc];
        [dirt replaceRegion:MTLRegionMake2D(0, 0, kDirtW, kDirtH) mipmapLevel:0 withBytes:px.data() bytesPerRow:kDirtW * 4];
        scene = sceneView = brightTex = nil;
        history[0] = history[1] = nil;
        small[0] = small[1] = nil;
        library = lib;
    }
    id<MTLLibrary> library = nil;

    id<MTLTexture> target(id<MTLTexture> old, MTLPixelFormat format, NSUInteger w, NSUInteger h, bool mips = false) {
        if (old && old.pixelFormat == format && old.width == w && old.height == h) return old;
        auto desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format width:w height:h mipmapped:mips];
        desc.usage = MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget;
        desc.storageMode = MTLStorageModePrivate;
        return [device newTextureWithDescriptor:desc];
    }

    // Eases the gain toward the last finished reading, then queues this frame's reading.
    void adapt(id<MTLCommandBuffer> buffer, id<MTLTexture> frame, float dt) {
        gain = eyeadapt::step(gain, eyeadapt::target(std::exp2(metered->load())), dt);
        meterTex = target(meterTex, MTLPixelFormatR16Float, 64, 64, true);
        pass(buffer, meterTex, meter, ^(id<MTLRenderCommandEncoder> e) { [e setFragmentTexture:frame atIndex:0]; });
        if (!meterOut[meterSlot])
            meterOut[meterSlot] = [device newBufferWithLength:sizeof(__fp16) options:MTLResourceStorageModeShared];
        id<MTLBuffer> out = meterOut[meterSlot];
        meterSlot = (meterSlot + 1) % kMeterSlots;
        auto blit = [buffer blitCommandEncoder];
        [blit generateMipmapsForTexture:meterTex];
        [blit copyFromTexture:meterTex sourceSlice:0 sourceLevel:meterTex.mipmapLevelCount - 1
                 sourceOrigin:MTLOriginMake(0, 0, 0) sourceSize:MTLSizeMake(1, 1, 1) toBuffer:out destinationOffset:0
       destinationBytesPerRow:sizeof(__fp16) destinationBytesPerImage:sizeof(__fp16)];
        [blit endEncoding];
        std::shared_ptr<std::atomic<float>> into = metered;
        [buffer addCompletedHandler:^(id<MTLCommandBuffer>) {
            into->store(float(*static_cast<const __fp16*>(out.contents)));
        }];
    }

    // The frame's copy (mipmapped, sRGB like the frame) and its display-value view; the bright parts at half the
    // logical size; night vision's two frames.
    void size(id<MTLTexture> frame, int logicalW, int logicalH, bool nvg) {
        if (!scene || scene.width != frame.width || scene.height != frame.height || scene.pixelFormat != frame.pixelFormat) {
            auto desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:frame.pixelFormat width:frame.width
                                                                           height:frame.height mipmapped:YES];
            desc.usage = MTLTextureUsageShaderRead | MTLTextureUsagePixelFormatView | MTLTextureUsageRenderTarget;
            desc.storageMode = MTLStorageModePrivate;
            scene = [device newTextureWithDescriptor:desc];
            const MTLPixelFormat raw = frame.pixelFormat == MTLPixelFormatBGRA8Unorm_sRGB ? MTLPixelFormatBGRA8Unorm
                                     : frame.pixelFormat == MTLPixelFormatRGBA8Unorm_sRGB ? MTLPixelFormatRGBA8Unorm
                                                                                            : frame.pixelFormat;
            sceneView = [scene newTextureViewWithPixelFormat:raw];
            history[0] = history[1] = nil;
            historyValid = false;
        }
        const NSUInteger bw = NSUInteger(std::max(1, logicalW / 2)), bh = NSUInteger(std::max(1, logicalH / 2));
        if (!brightTex || brightTex.width != bw || brightTex.height != bh) {
            auto desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:bw
                                                                           height:bh mipmapped:YES];
            desc.usage = MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget;
            desc.storageMode = MTLStorageModePrivate;
            brightTex = [device newTextureWithDescriptor:desc];
        }
        // focus() also calls size() before the lens pass, without knowing the tube state.
        // Release the pair only in draw(), where the actual frame settings are known.
        const NSUInteger hw = NSUInteger(std::max(1, logicalW)), hh = NSUInteger(std::max(1, logicalH));
        if (nvg)
            for (auto& h : history)
                if (!h || h.width != hw || h.height != hh) {
                    auto desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                                   width:hw height:hh
                                                                               mipmapped:NO];
                    desc.usage = MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget;
                    desc.storageMode = MTLStorageModePrivate;
                    h = [device newTextureWithDescriptor:desc];
                    historyValid = false;
                }
    }

    void pass(id<MTLCommandBuffer> buffer, id<MTLTexture> target, id<MTLRenderPipelineState> state,
              void (^bind)(id<MTLRenderCommandEncoder>), bool load = false) {
        auto desc = [MTLRenderPassDescriptor renderPassDescriptor];
        desc.colorAttachments[0].texture = target;
        desc.colorAttachments[0].loadAction = load ? MTLLoadActionLoad : MTLLoadActionDontCare;
        desc.colorAttachments[0].storeAction = MTLStoreActionStore;
        auto encoder = [buffer renderCommandEncoderWithDescriptor:desc];
        [encoder setRenderPipelineState:state];
        bind(encoder);
        [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        [encoder endEncoding];
    }
};

void MetalLens::focus(void* devicePtr, void* bufferPtr, void* framePtr, float strength, int logicalW, int logicalH) {
    Impl& I = *impl_;
    id<MTLDevice> device = (__bridge id<MTLDevice>)devicePtr;
    id<MTLCommandBuffer> buffer = (__bridge id<MTLCommandBuffer>)bufferPtr;
    id<MTLTexture> frame = (__bridge id<MTLTexture>)framePtr;
    I.load(device, I.windowFormat == MTLPixelFormatInvalid ? MTLPixelFormatBGRA8Unorm_sRGB : I.windowFormat);
    I.focusCopy = I.target(I.focusCopy, frame.pixelFormat, frame.width, frame.height);
    if (!I.focusBlend) I.focusBlend = I.pipeline(I.library, @"focusBlend", frame.pixelFormat);
    const NSUInteger sw = NSUInteger(std::max(1, logicalW / 4)), sh = NSUInteger(std::max(1, logicalH / 4));
    for (auto& t : I.small)
        t = I.target(t, MTLPixelFormatRGBA16Float, sw, sh);
    auto blit = [buffer blitCommandEncoder];
    [blit copyFromTexture:frame sourceSlice:0 sourceLevel:0 toTexture:I.focusCopy destinationSlice:0
         destinationLevel:0 sliceCount:1 levelCount:1];
    [blit endEncoding];
    struct { float size[4]; float k[4]; } u = {{float(logicalW), float(logicalH), float(sw), float(sh)}, {strength, 0, 0, 0}};
    id<MTLTexture> view = I.focusCopy, a = I.small[0], b = I.small[1];
    I.pass(buffer, a, I.focusDown, ^(id<MTLRenderCommandEncoder> e) {
        [e setFragmentTexture:view atIndex:0];
        [e setFragmentBytes:&u length:sizeof(u) atIndex:0];
    });
    for (int pass = 0; pass < 4; ++pass) {   // two box passes each way: across, down, across, down
        auto v = u;
        v.k[1] = pass % 2 == 0 ? 1.0f : 0.0f;
        id<MTLTexture> src = pass % 2 == 0 ? a : b, dst = pass % 2 == 0 ? b : a;
        I.pass(buffer, dst, I.focusBox, ^(id<MTLRenderCommandEncoder> e) {
            [e setFragmentTexture:src atIndex:0];
            [e setFragmentBytes:&v length:sizeof(v) atIndex:0];
        });
    }
    I.pass(buffer, frame, I.focusBlend, ^(id<MTLRenderCommandEncoder> e) {
        [e setFragmentTexture:view atIndex:0];
        [e setFragmentTexture:a atIndex:1];
        [e setFragmentBytes:&u length:sizeof(u) atIndex:0];
    });
}

MetalLens::MetalLens() : impl_(std::make_unique<Impl>()) {}
MetalLens::~MetalLens() = default;

void MetalLens::contacts(void* devicePtr, void* bufferPtr, void* framePtr, void* depthPtr, PostQuality q) {
    if (!depthPtr || q.nearZ <= 0 || q.farZ <= q.nearZ) return;
    auto frame = (__bridge id<MTLTexture>)framePtr;
    auto depth = (__bridge id<MTLTexture>)depthPtr;
    Impl& I = *impl_;
    I.load((__bridge id<MTLDevice>)devicePtr,
           I.windowFormat == MTLPixelFormatInvalid ? MTLPixelFormatBGRA8Unorm_sRGB : I.windowFormat);
    if (!I.contact) I.contact = I.pipeline(I.library, @"contactPixel", frame.pixelFormat, true);
    const float values[] = {q.nearZ, q.farZ, .5f * std::abs(q.projectionY) * frame.height, q.reverse ? 1.f : 0.f};
    const float* data = values;
    I.pass((__bridge id<MTLCommandBuffer>)bufferPtr, frame, I.contact, ^(id<MTLRenderCommandEncoder> e) {
        [e setFragmentTexture:depth atIndex:0];
        [e setFragmentBytes:data length:4 * sizeof(float) atIndex:0];
    }, true);
}

void MetalLens::draw(void* devicePtr, void* bufferPtr, void* framePtr, void* windowPtr, const lens::Params& p,
                     int logicalW, int logicalH, bool smooth) {
    Impl& I = *impl_;
    id<MTLDevice> device = (__bridge id<MTLDevice>)devicePtr;
    id<MTLCommandBuffer> buffer = (__bridge id<MTLCommandBuffer>)bufferPtr;
    id<MTLTexture> frame = (__bridge id<MTLTexture>)framePtr;
    id<MTLTexture> window = (__bridge id<MTLTexture>)windowPtr;
    I.load(device, window.pixelFormat);
    if (I.lastSmooth != smooth || I.lastWidth != frame.width || I.lastHeight != frame.height) {
        std::fprintf(stderr, "Metal AA %s, frame %lux%lu, logical %dx%d\n", smooth ? "spatial" : "off",
                     (unsigned long)frame.width, (unsigned long)frame.height, logicalW, logicalH);
        I.lastSmooth = smooth;
        I.lastWidth = frame.width;
        I.lastHeight = frame.height;
    }
    if (!p.nvg) {
        I.history[0] = I.history[1] = nil;
        I.historyValid = false;
        I.historyCur = 0;
    }

    const bool sameSize = frame.width == window.width && frame.height == window.height;
    if (frame.pixelFormat == MTLPixelFormatRGBA16Float) {
        const bool adapting = p.adapt && !p.nvg;
        if (adapting && !p.holdAdapt) I.adapt(buffer, frame, p.dt);
        id<MTLTexture> hdr = frame;
        const bool direct = p.identity() && !smooth && sameSize;
        if (!direct) I.ldr = I.target(I.ldr, window.pixelFormat, frame.width, frame.height);
        const struct { float gain, knee; } r = {adapting ? I.gain : 1.0f, float(bal::TONE_KNEE)};
        const auto* bytes = &r;
        I.pass(buffer, direct ? window : I.ldr, I.resolve, ^(id<MTLRenderCommandEncoder> e) {
            [e setFragmentTexture:hdr atIndex:0];
            [e setFragmentBytes:bytes length:sizeof(r) atIndex:0];
        });
        if (direct) return;
        frame = I.ldr;
    }

    auto source = ^(id<MTLRenderCommandEncoder> e) { [e setFragmentTexture:frame atIndex:0]; };
    if (p.identity() && sameSize && frame.pixelFormat == window.pixelFormat) {
        I.pass(buffer, window, smooth ? I.smoothWindow : I.direct, source);
        return;
    }
    I.size(frame, logicalW, logicalH, p.nvg);
    // AA writes the lens input directly. Aim focus has already used the original world frame.
    if (smooth) I.pass(buffer, I.scene, I.smoothScene, source);
    const bool mipsNeeded = p.blur > 0.005f || p.nvg;
    if (!smooth || mipsNeeded) {
        auto blit = [buffer blitCommandEncoder];
        if (!smooth) [blit copyFromTexture:frame sourceSlice:0 sourceLevel:0 toTexture:I.scene destinationSlice:0
                         destinationLevel:0 sliceCount:1 levelCount:1];
        if (mipsNeeded) [blit generateMipmapsForTexture:I.sceneView];
        [blit endEncoding];
    }

    const bool glow = (p.glare > 0 || p.dirt > 0) && !p.nvg;
    if (glow) {
        const struct { float w, h; } size = {float(I.brightTex.width), float(I.brightTex.height)};
        id<MTLTexture> view = I.sceneView;
        I.pass(buffer, I.brightTex, I.bright, ^(id<MTLRenderCommandEncoder> e) {
            [e setFragmentTexture:view atIndex:0];
            [e setFragmentBytes:&size length:sizeof(size) atIndex:0];
        });
        auto mips = [buffer blitCommandEncoder];
        [mips generateMipmapsForTexture:I.brightTex];
        [mips endEncoding];
    }

    Uniforms u{};
    const float aspect = float(logicalW) / float(std::max(1, logicalH));
    u.a[0] = aspect, u.a[1] = p.distortion, u.a[2] = p.aberration, u.a[3] = p.glare;
    u.b[0] = p.dirt, u.b[1] = p.desat, u.b[2] = p.blur, u.b[3] = p.tunnel;
    u.c[0] = p.dim, u.c[1] = p.grain, u.c[2] = p.time;
    u.c[3] = std::log2(std::max(1.0f, float(frame.width) / float(std::max(1, logicalW))));
    u.vig[0] = p.vigR0, u.vig[1] = p.vigR1, u.vig[2] = p.vigMax, u.vig[3] = p.nvg ? 1.0f : 0.0f;
    u.nvg[0] = p.nvgTint[0], u.nvg[1] = p.nvgTint[1], u.nvg[2] = p.nvgTint[2], u.nvg[3] = p.nvgGain;
    u.res[0] = float(logicalW), u.res[1] = float(logicalH);
    const bool toHistory = p.nvg && I.history[0] && I.history[1];
    u.res[2] = toHistory && I.historyValid ? std::pow(0.55f, std::max(0.0f, p.dt) * 60.0f) : 0.0f;
    u.res[3] = toHistory ? 0.0f : 1.0f;
    u.flash[0] = std::clamp(p.flash, 0.0f, 1.0f);
    u.flash[1] = std::clamp(p.flashOver, 0.0f, 1.0f);
    u.drops[0] = std::clamp(p.drops, 0, lens::Params::kMaxDrops);
    std::memcpy(u.dropA, p.dropA, sizeof(u.dropA));
    std::memcpy(u.dropB, p.dropB, sizeof(u.dropB));

    id<MTLTexture> view = I.sceneView, brightTex = I.brightTex, dirt = I.dirt;
    id<MTLTexture> prev = toHistory && I.historyValid ? I.history[1 - I.historyCur] : I.dirt;
    auto bind = ^(id<MTLRenderCommandEncoder> e) {
        [e setFragmentBytes:&u length:sizeof(u) atIndex:0];
        [e setFragmentTexture:view atIndex:0];
        [e setFragmentTexture:brightTex atIndex:1];
        [e setFragmentTexture:dirt atIndex:2];
        [e setFragmentTexture:prev atIndex:3];
    };
    if (toHistory) {
        id<MTLTexture> out = I.history[I.historyCur];
        I.pass(buffer, out, I.lensToHistory, bind);
        I.pass(buffer, window, I.copy, ^(id<MTLRenderCommandEncoder> e) { [e setFragmentTexture:out atIndex:0]; });
        I.historyCur = 1 - I.historyCur;
        I.historyValid = true;
    } else {
        I.pass(buffer, window, I.lensToWindow, bind);
        I.historyValid = false;
    }
}

} // namespace platform
