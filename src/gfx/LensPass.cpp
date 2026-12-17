#include "gfx/LensPass.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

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

namespace {

// Keeps the bright parts of the picture (lamps, fire, muzzle flash, sunlit sky), half size; mipmapped
// afterwards so the lens shader can read it blurred by any amount.
const char* kBrightFs = R"(#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
uniform sampler2D texture0;
uniform float uThreshold;
out vec4 finalColor;
void main() {
    vec3 c = textureLod(texture0, fragTexCoord, 0.0).rgb;   // the picture may carry stale mipmaps (blur)
    if (uThreshold < 0.0) { finalColor = vec4(c, 1.0); return; }
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    float k = smoothstep(uThreshold, 1.0, max(l, max(c.r, max(c.g, c.b)) * 0.92));
    finalColor = vec4(c * k, 1.0);
}
)";

const char* kLensFs = R"(#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
uniform sampler2D texture0;   // the picture
uniform sampler2D uBright;    // its bright parts, half size, mipmapped
uniform sampler2D uDirt;      // R dust, G scratches, B smear
uniform float uAspect;
uniform float uDistort;
uniform float uAberr;
uniform float uGlare;
uniform float uDirtAmt;
uniform vec3 uVig;            // r0, r1, max
uniform float uDesat;
uniform float uBlur;
uniform sampler2D uSoftScene;
uniform float uSoftBias;
uniform float uTunnel;
uniform float uDim;
uniform float uGrain;
uniform float uTime;
uniform vec2 uRes;           // the logical size (grain is one logical pixel)
uniform float uLodBias;       // log2(window pixels per logical pixel): the blur is as wide on any screen
uniform float uNvg;           // 1: night vision on
uniform float uNvgGain;
uniform vec3 uNvgTint;
uniform sampler2D uPrev;      // last frame's picture; its alpha holds the tube's glow before the noise
uniform float uAdapt;         // fraction of the new exposure to accept this frame
uniform float uPersist;       // how much of last frame's glow is left (phosphor persistence; 0 none)
uniform int uDropCount;
uniform vec4 uDropA[64];      // x, y (aspect-scaled, y up, half-height units), radius, alpha
uniform vec4 uDropB[64];      // trail length upward, kind (0 blood, 1 sweat, 2 grime)
out vec4 finalColor;

bool sweat0(float kind) { return kind > 0.5 && kind < 1.5; }

float hash12(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }

// The image intensifier tube: the light it gathers (the picture's brightness, and wider around for halos)
// multiplied by its gain, which its automatic brightness control turns down when much of the view is bright;
// the phosphor saturates softly. Returns 0..1 brightness before the noise.
float tube(float L, float haloL, float avgL) {
    float gain = uNvgGain * 5.0 / (1.0 + avgL * uNvgGain * 5.0 * 1.2);
    // Halos only round things that are bright in themselves (a lamp, a flash), not a lit wall the gain lifts.
    float e = L * gain + smoothstep(0.35, 0.85, haloL) * 0.9 + 0.03;
    return 1.0 - exp(-e * 1.5);
}

// Same as lens::warp (core/Lens.cpp): barrel distortion, the left and right edge midpoints stay put.
vec2 warp(vec2 uv, float k) {
    vec2 p = uv * 2.0 - 1.0;
    vec2 q = vec2(p.x * uAspect, p.y);
    p *= (1.0 + k * dot(q, q)) / (1.0 + k * uAspect * uAspect);
    return p * 0.5 + 0.5;
}

void main() {
    vec2 uv = fragTexCoord;
    float glowOut = 1.0;   // written to alpha: night vision keeps the tube's glow there for next frame

    // Drops on the outside of the lens. Blood and grime are mostly opaque domes (light through them is absorbed,
    // more where they are thick); sweat is clear, a little lens of its own (the picture behind it seen shrunk and
    // turned round). Ragged edges (each drop its own), a thin streak where it ran, a dark rim and a highlight.
    vec2 qp = (uv * 2.0 - 1.0) * vec2(uAspect, 1.0);
    vec2 refrQ = vec2(0.0);
    float blood = 0.0, grime = 0.0, rim = 0.0, spec = 0.0;
    for (int i = 0; i < 64; i++) {
        if (i >= uDropCount) break;
        vec4 a = uDropA[i];
        vec4 b = uDropB[i];
        if (abs(qp.x - a.x) > a.z * 1.3 || qp.y < a.y - a.z * 1.3 || qp.y > a.y + b.x + a.z * 1.3) continue;
        vec2 dv = qp - a.xy;
        float fi = float(i);
        // Splatter is stretched outward, the way it was flung (away from the middle), by up to half again.
        vec2 rad = length(a.xy) > 0.001 ? normalize(a.xy) : vec2(0.0, 1.0);
        float stretch = sweat0(b.y) ? 1.0 : 1.0 + 0.5 * fract(fi * 0.618);
        dv = vec2(dot(dv, rad) / stretch, dot(dv, vec2(-rad.y, rad.x)));
        float ang = atan(dv.y, dv.x);
        float wob = 1.0 + 0.05 * sin(3.0 * ang + fi * 1.7) + 0.035 * sin(7.0 * ang + fi * 2.9) + 0.02 * sin(13.0 * ang + fi * 0.6);
        float d = length(dv) / (a.z * wob);
        float h = d < 1.0 ? sqrt(1.0 - d * d) : 0.0;
        float edge = 1.0 - smoothstep(0.85, 1.0, d);
        if (b.x > 0.0005 && qp.y > a.y && qp.y < a.y + b.x) {
            float ty = (qp.y - a.y) / b.x;
            float dt = abs(qp.x - a.x) / (a.z * mix(0.42, 0.15, ty));
            float th = dt < 1.0 ? (1.0 - dt * dt) * 0.5 * (1.0 - 0.6 * ty) : 0.0;
            if (th > h) {
                h = th;
                edge = 1.0 - smoothstep(0.7, 1.0, dt);
                d = dt;
            }
        }
        if (h <= 0.0) continue;
        float w = a.w * edge;
        bool sweat = b.y > 0.5 && b.y < 1.5;
        refrQ += (a.xy - qp) * (sweat ? 1.4 : 0.25) * h * w;
        float thick = pow(h, 1.6) * w;   // thin and see-through at the edge, deep in the middle
        if (b.y < 0.5) blood = max(blood, thick); else if (b.y > 1.5) grime = max(grime, thick);
        float shine = sweat ? 1.0 : 0.6;
        rim = max(rim, w * smoothstep(0.6, 0.97, d) * shine);
        spec = max(spec, a.w * shine * (1.0 - smoothstep(0.0, 0.35, length(qp - (a.xy + vec2(-0.30, 0.34) * a.z)) / a.z)));
    }
    uv += refrQ / vec2(uAspect, 1.0) * 0.5;

    vec2 uvG = warp(uv, uDistort);
    // Colour fringing: red a touch larger, blue a touch smaller, about the middle, growing with the radius.
    vec2 q = (uv * 2.0 - 1.0) * vec2(uAspect, 1.0);
    float fr = uAberr * dot(q, q);
    vec2 uvR = 0.5 + (uvG - 0.5) * (1.0 + fr);
    vec2 uvB = 0.5 + (uvG - 0.5) * (1.0 - fr);
    vec3 tapR = textureLod(texture0, clamp(uvR, 0.0, 1.0), 0.0).rgb;
    vec3 tapG = textureLod(texture0, clamp(uvG, 0.0, 1.0), 0.0).rgb;
    vec3 tapB = textureLod(texture0, clamp(uvB, 0.0, 1.0), 0.0).rgb;
    // A small light on a dark field can land in just one radial tap.
    // Restore the centre sample at both the point and its displaced ghosts.
    vec3 lumaWeights = vec3(0.2126, 0.7152, 0.0722);
    vec3 levels = vec3(dot(tapR, lumaWeights), dot(tapG, lumaWeights), dot(tapB, lumaWeights));
    float peak = max(levels.x, max(levels.y, levels.z));
    float floorL = min(levels.x, min(levels.y, levels.z));
    float midL = levels.x + levels.y + levels.z - peak - floorL;
    float pointMask = (1.0 - smoothstep(0.12, 0.30, midL)) * smoothstep(0.025, 0.14, peak - midL);
    vec3 col = mix(vec3(tapR.r, tapG.g, tapB.b), tapG, pointMask);

    // Hurt: the picture goes soft, more toward the edges (and everywhere for a moment after a hit).
    // (Under night vision measured in the tube's round view, so tunnel vision and blur close in evenly.)
    float rEdge = uNvg > 0.5 ? length((fragTexCoord * 2.0 - 1.0) * vec2(uAspect, 1.0)) / 0.97
                             : length(fragTexCoord * 2.0 - 1.0);
    float soft = uBlur * (0.3 + 0.7 * smoothstep(0.15, 1.0, rEdge));
    if (soft > 0.01) {
        // Five taps at a lower mip, spread over the blur's width: soft, without the squares of one deep mip.
        float lod = uSoftBias + soft * 2.2;
        vec2 o = vec2(1.0 / uAspect, 1.0) * (0.004 + 0.012 * soft);
        vec3 b = textureLod(uSoftScene, clamp(uvG, 0.0, 1.0), lod).rgb * 0.28;
        b += textureLod(uSoftScene, clamp(uvG + vec2(o.x, o.y * 0.3), 0.0, 1.0), lod).rgb * 0.18;
        b += textureLod(uSoftScene, clamp(uvG - vec2(o.x, o.y * 0.3), 0.0, 1.0), lod).rgb * 0.18;
        b += textureLod(uSoftScene, clamp(uvG + vec2(-o.x * 0.3, o.y), 0.0, 1.0), lod).rgb * 0.18;
        b += textureLod(uSoftScene, clamp(uvG + vec2(o.x * 0.3, -o.y), 0.0, 1.0), lod).rgb * 0.18;
        col = mix(col, b, min(1.0, soft * 1.3));
    }

    vec3 avg = vec3(0.0);
    vec3 d = texture(uDirt, uv).rgb;
    if ((uGlare > 0.0 || uDirtAmt > 0.0) && uNvg < 0.5) {
    // Glare: a tight halo and a wide soft one round anything bright.
    vec3 g1 = textureLod(uBright, uvG, 1.0).rgb;
    vec3 g2 = textureLod(uBright, uvG, 3.0).rgb;
    vec3 g3 = textureLod(uBright, uvG, 5.0).rgb;
    vec3 g4 = textureLod(uBright, uvG, 6.5).rgb;
    col += (g1 * 0.18 + g2 * 0.30 + g3 * 0.32 + g4 * 0.18) * (0.5 * uGlare);
    // A faint ghost of bright things mirrored through the middle (a reflection between lens surfaces).
    col += textureLod(uBright, vec2(1.0) - uvG, 4.5).rgb * vec3(0.45, 0.65, 1.0) * (0.10 * uGlare);
    // Veiling glare: a view full of bright sky lifts the shadows a little.
    avg = textureLod(uBright, vec2(0.5), 12.0).rgb;
    col += avg * (0.05 * uGlare);

    // Dust and scratches on the lens itself (they do not bend with the picture) catch the light near them.
    // Only a compact light (a lamp, a flash, the sun) lights them up, not a bright sky or a white wall.
    float dust = d.r + d.b * 0.5;
    vec3 local = textureLod(uBright, uvG, 3.5).rgb;
    vec3 wide = textureLod(uBright, uvG, 7.0).rgb;
    vec3 pointy = max(local - wide, vec3(0.0));
    pointy = pointy * pointy * 3.0;   // strong lights count, the edge of a cloud hardly
    col += (dust * (pointy * 1.6 + wide * 0.12) + d.g * pointy * 1.4) * uDirtAmt;
    col *= 1.0 - 0.035 * uDirtAmt * d.r;   // a speck blocks a little light everywhere
    } else {
        avg = vec3(0.25);   // no bright pass (optics off): a fixed light level for the drops' highlights
    }

    // What is on the lens. Blood: light through it is absorbed by its thickness (thin: pink-red, thick: deep
    // red to black), plus a little of its own colour. Grime: brown and dull. Sweat: only its rim and highlight.
    col = col * exp(-blood * vec3(0.7, 5.0, 5.6)) + vec3(0.11, 0.008, 0.006) * smoothstep(0.0, 0.3, blood);
    col = mix(col, col * vec3(0.30, 0.26, 0.22) + vec3(0.02, 0.018, 0.015), clamp(grime * 1.6, 0.0, 0.9));
    col *= 1.0 - rim * 0.35;
    col += spec * (0.12 + avg * 0.8) * vec3(1.0, 0.97, 0.94);
    // How much light the visor's drops let through here (night vision keeps it through the tube's soft edge).
    float dropT = dot(exp(-blood * vec3(0.7, 5.0, 5.6)), vec3(0.2126, 0.7152, 0.0722))
                * (1.0 - 0.73 * clamp(grime * 1.6, 0.0, 0.9)) * (1.0 - rim * 0.35);

    // Night vision: the tube images what is in front of it (the visor and what is on it included), in its own
    // phosphor colour, with halos round lights, sparkling noise thickest in the dark, the honeycomb of its fibre
    // plate, a few blemishes, and a round field of view that goes soft at its edge.
    if (uNvg > 0.5) {
        vec3 lw = vec3(0.2126, 0.7152, 0.0722);
        float L = dot(col, lw);
        float haloL = dot(textureLod(texture0, clamp(uvG, 0.0, 1.0), uLodBias + 3.5).rgb, lw) * 0.55
                    + dot(textureLod(texture0, clamp(uvG, 0.0, 1.0), uLodBias + 5.5).rgb, lw) * 0.45;
        // Store the adapted meter in one alpha texel outside the circular
        // tube. The visible RGB and the phosphor inside the tube are untouched.
        float avgL = dot(textureLod(texture0, vec2(0.5), 14.0).rgb, lw);
        if (uAdapt < 1.0) {
            float previous = texelFetch(uPrev, ivec2(0), 0).a;
            avgL = mix(previous, avgL, uAdapt);
        }
        vec2 tp = (fragTexCoord * 2.0 - 1.0) * vec2(uAspect, 1.0);
        float tr = length(tp) / 0.97;                     // 1 at the tube's edge
        // The edge of the tube is out of focus. What is on the visor (it is in front of the tube) keeps its share:
        // the soft picture is dimmed by how much light the drops let through here.
        float Lsoft = dot(textureLod(texture0, clamp(uvG, 0.0, 1.0), uLodBias + 2.0).rgb, lw) * dropT;
        L = mix(L, Lsoft, smoothstep(0.62, 0.98, tr));
        float v = tube(L, haloL, avgL);
        v *= 1.0 - 0.4 * smoothstep(0.45, 1.0, tr);       // dimmer toward the edge
        v *= 1.0 - smoothstep(0.965, 1.0, tr);            // the tube's round field of view
        // Phosphor persistence: a bright thing that moved leaves a fading trace (the glow, not the noise).
        v = max(v, texture(uPrev, fragTexCoord).a * uPersist);
        glowOut = (gl_FragCoord.x < 1.0 && gl_FragCoord.y < 1.0) ? avgL : v;
        vec2 pix = floor(fragTexCoord * uRes);
        float tq = mod(floor(uTime * 30.0), 89.0);
        float n = hash12(pix + vec2(tq * 13.0, tq * 29.0));
        v += (n - 0.5) * 0.28 * (1.0 - smoothstep(0.0, 0.75, v));          // fine grain, mostly in the dark
        v += step(0.9975, hash12(pix * 0.73 + vec2(tq * 7.0, tq * 3.0))) * 0.45 * (1.0 - v);   // scintillation
        vec2 hp = fragTexCoord * uRes / 2.6;
        vec2 hr = vec2(1.0, 1.7320508);
        vec2 ha = mod(hp, hr) - hr * 0.5;
        vec2 hb = mod(hp - hr * 0.5, hr) - hr * 0.5;
        float hx = length(dot(ha, ha) < dot(hb, hb) ? ha : hb);
        v *= 1.0 - 0.06 * smoothstep(0.32, 0.52, hx);    // the fibre plate's honeycomb
        v *= smoothstep(0.004, 0.012, length(tp - vec2(0.31, -0.22)));       // blemishes in the tube
        v *= smoothstep(0.002, 0.008, length(tp - vec2(-0.44, 0.37)));
        v *= smoothstep(0.003, 0.009, length(tp - vec2(0.12, 0.58)));
        v *= 1.0 - smoothstep(0.965, 1.0, tr);            // (the noise stays inside the tube too)
        col = uNvgTint * v + (vec3(1.0) - uNvgTint) * (v * v * v * 0.55);   // highlights burn toward white
    }

    // Hurt: colour drains away, a moment of dimming after a hit, the view closing in on the heartbeat.
    float lum = dot(col, vec3(0.2126, 0.7152, 0.0722));
    col = mix(col, vec3(lum) * vec3(1.0, 0.98, 0.96), uDesat);
    col *= 1.0 - uDim;
    col *= 1.0 - uTunnel * smoothstep(0.25, 1.15, rEdge);

    // Sensor grain in the dark (24 new patterns a second), none in bright light.
    if (uGrain > 0.0) {
        float lumG = dot(col, vec3(0.2126, 0.7152, 0.0722));
        vec2 pix = floor(fragTexCoord * uRes);
        float tq = mod(floor(uTime * 24.0), 97.0);
        float n = fract(sin(dot(pix + vec2(tq * 17.0, tq * 31.0), vec2(12.9898, 78.233))) * 43758.5453) - 0.5;
        col += n * 0.05 * uGrain * (1.0 - smoothstep(0.04, 0.45, lumG));
    }

    // Optical vignette (ellipse fitted to the screen, as the old overlay).
    float r = length(uv * 2.0 - 1.0);
    col *= 1.0 - smoothstep(uVig.x, uVig.y, r) * uVig.z;
    // The lens housing: the sliver past the picture's corners (edge pixels stretched) goes softly dark.
    vec2 e = min(uvG, vec2(1.0) - uvG);
    col *= clamp(min(e.x, e.y) * 30.0 + 1.0, 0.0, 1.0);

    finalColor = vec4(col, glowOut);
}
)";

constexpr int kDirtW = 640, kDirtH = 427;

// A textured quad whose texture rows match the screen's: an offscreen target holds the top of the picture at v = 1.
void quad(unsigned tex, float x, float y, float w, float h) {
    rlSetTexture(tex);
    rlBegin(RL_QUADS);
    rlColor4ub(255, 255, 255, 255);
    rlNormal3f(0, 0, 1);
    rlTexCoord2f(0, 1);
    rlVertex2f(x, y);
    rlTexCoord2f(0, 0);
    rlVertex2f(x, y + h);
    rlTexCoord2f(1, 0);
    rlVertex2f(x + w, y + h);
    rlTexCoord2f(1, 1);
    rlVertex2f(x + w, y);
    rlEnd();
    rlSetTexture(0);
}

} // namespace

struct LensPass::Impl {
    bool failed = false, loaded = false;
    RenderTexture2D scene{}, bright{}, softScene{};
    int locSoftScene = -1, locSoftBias = -1;
    int rw = 0, rh = 0, lw = 0, lh = 0;
    Shader brightSh{}, lensSh{};
    Texture2D dirt{};
    int locThreshold = -1;
    int locDesat = -1, locBlur = -1, locTunnel = -1, locDim = -1, locDropCount = -1, locDropA = -1, locDropB = -1;
    int sceneMips = 1;
    int locLodBias = -1, locGrain = -1, locTime = -1, locRes = -1;
    int locNvg = -1, locNvgGain = -1, locNvgTint = -1, locPrev = -1, locPersist = -1;
    RenderTexture2D hist[2] = {};   // night vision: this frame's picture and the last one
    int locAdapt = -1;
    int histCur = 0;
    bool histValid = false;
    int locAspect = -1, locDistort = -1, locAberr = -1, locGlare = -1, locDirtAmt = -1, locVig = -1, locBright = -1,
        locDirt = -1;
    Matrix savedProj{}, savedView{};
    GLuint msaa = 0, samples = 0;

    void releaseSamples() {
        if (msaa) glDeleteFramebuffers(1, &msaa);
        if (samples) glDeleteRenderbuffers(1, &samples);
        msaa = samples = 0;
    }

    // Only canvas colour is needed here. The world owns its own depth buffer.
    void prepareSamples() {
        releaseSamples();
        GLint limit = 0;
        glGetIntegerv(GL_MAX_SAMPLES, &limit);
        if (limit < 2) return;
        GLint draw, read, rb;
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
        glGetIntegerv(GL_RENDERBUFFER_BINDING, &rb);
        glGenFramebuffers(1, &msaa);
        glGenRenderbuffers(1, &samples);
        if (msaa && samples) {
            glBindFramebuffer(GL_FRAMEBUFFER, msaa);
            glBindRenderbuffer(GL_RENDERBUFFER, samples);
            glRenderbufferStorageMultisample(GL_RENDERBUFFER, std::min(4, limit), GL_RGBA8, rw, rh);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, samples);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) releaseSamples();
        } else {
            releaseSamples();
        }
        glBindRenderbuffer(GL_RENDERBUFFER, rb);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
    }

    void resolveSamples() const {
        if (!msaa) return;
        rlDrawRenderBatchActive();
        const bool scissor = glIsEnabled(GL_SCISSOR_TEST);
        glDisable(GL_SCISSOR_TEST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, msaa);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, scene.id);
        glBlitFramebuffer(0, 0, rw, rh, 0, 0, rw, rh, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, scene.id);
        if (scissor) glEnable(GL_SCISSOR_TEST);
    }

    bool load() {
        loaded = true;
        brightSh = LoadShaderFromMemory(nullptr, kBrightFs);
        lensSh = LoadShaderFromMemory(nullptr, kLensFs);
        const unsigned def = rlGetShaderIdDefault();
        auto bad = [def](const Shader& s) { return s.id == 0 || s.id == def; };
        if (bad(brightSh) || bad(lensSh)) {
            std::fprintf(stderr, "lens: shader failed to build; drawing without the lens\n");
            if (!bad(brightSh)) UnloadShader(brightSh);
            if (!bad(lensSh)) UnloadShader(lensSh);
            failed = true;
            return false;
        }
        locThreshold = GetShaderLocation(brightSh, "uThreshold");
        locAspect = GetShaderLocation(lensSh, "uAspect");
        locDistort = GetShaderLocation(lensSh, "uDistort");
        locAberr = GetShaderLocation(lensSh, "uAberr");
        locGlare = GetShaderLocation(lensSh, "uGlare");
        locDirtAmt = GetShaderLocation(lensSh, "uDirtAmt");
        locVig = GetShaderLocation(lensSh, "uVig");
        locBright = GetShaderLocation(lensSh, "uBright");
        locDirt = GetShaderLocation(lensSh, "uDirt");
        locDesat = GetShaderLocation(lensSh, "uDesat");
        locLodBias = GetShaderLocation(lensSh, "uLodBias");
        locGrain = GetShaderLocation(lensSh, "uGrain");
        locTime = GetShaderLocation(lensSh, "uTime");
        locRes = GetShaderLocation(lensSh, "uRes");
        locNvg = GetShaderLocation(lensSh, "uNvg");
        locNvgGain = GetShaderLocation(lensSh, "uNvgGain");
        locNvgTint = GetShaderLocation(lensSh, "uNvgTint");
        locPrev = GetShaderLocation(lensSh, "uPrev");
        locAdapt = GetShaderLocation(lensSh, "uAdapt");
        locPersist = GetShaderLocation(lensSh, "uPersist");
        locSoftScene = GetShaderLocation(lensSh, "uSoftScene");
        locSoftBias = GetShaderLocation(lensSh, "uSoftBias");
        locBlur = GetShaderLocation(lensSh, "uBlur");
        locTunnel = GetShaderLocation(lensSh, "uTunnel");
        locDim = GetShaderLocation(lensSh, "uDim");
        locDropCount = GetShaderLocation(lensSh, "uDropCount");
        locDropA = GetShaderLocation(lensSh, "uDropA");
        locDropB = GetShaderLocation(lensSh, "uDropB");
        if (locDropA < 0) locDropA = GetShaderLocation(lensSh, "uDropA[0]");
        if (locDropB < 0) locDropB = GetShaderLocation(lensSh, "uDropB[0]");

        std::vector<uint8_t> px = lens::dirtMap(kDirtW, kDirtH, 0x5EEDu);
        Image img{px.data(), kDirtW, kDirtH, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
        dirt = LoadTextureFromImage(img);
        SetTextureFilter(dirt, TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(dirt, TEXTURE_WRAP_CLAMP);
        return true;
    }

    void clearSoftScene() {
        if (softScene.id) UnloadRenderTexture(softScene);
        softScene = {};
    }

    void clearHistory() {
        for (RenderTexture2D& t : hist) {
            if (t.id != 0) {
                UnloadRenderTexture(t);
                t = {};
            }
        }
        histCur = 0;
        histValid = false;
    }

    // The picture at the frame target resolution; the bright copy at half the logical size, so the glare (read
    // at fixed mip levels) is as wide on a Retina screen as on a plain one.
    void sizeTo(int w, int h, int logicalW, int logicalH) {
        if (w == rw && h == rh && logicalW == lw && logicalH == lh && scene.id != 0) {
            return;
        }
        if (scene.id != 0) {
            UnloadRenderTexture(scene);
            UnloadRenderTexture(bright);
        }
        clearHistory();
        clearSoftScene();
        rw = w;
        rh = h;
        sceneMips = 1;
        scene = LoadRenderTexture(w, h);
        // High-DPI displays already rasterize above logical resolution.
        if (scene.id && w <= logicalW && h <= logicalH) prepareSamples();
        else releaseSamples();
        SetTextureFilter(scene.texture, TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(scene.texture, TEXTURE_WRAP_CLAMP);
        bright = LoadRenderTexture(std::max(1, logicalW / 2), std::max(1, logicalH / 2));
        SetTextureWrap(bright.texture, TEXTURE_WRAP_CLAMP);
    }

    void unload() {
        releaseSamples();
        if (scene.id != 0) {
            UnloadRenderTexture(scene);
            UnloadRenderTexture(bright);
            scene = {};
            bright = {};
        }
        clearHistory();
        clearSoftScene();
        if (loaded && !failed) {
            UnloadShader(brightSh);
            UnloadShader(lensSh);
            UnloadTexture(dirt);
        }
        loaded = false;
        failed = false;
        rw = rh = 0;
    }
};

LensPass::LensPass() : impl_(std::make_unique<Impl>()) {}
LensPass::~LensPass() = default;

bool LensPass::begin(int logicalW, int logicalH, const RenderTexture* target) {
    Impl& I = *impl_;
    if (active_ || I.failed || (!I.loaded && !I.load())) {
        return false;
    }
    const int rw = std::max(1, target ? target->texture.width : GetRenderWidth());
    const int rh = std::max(1, target ? target->texture.height : GetRenderHeight());
    target_ = target;
    rlDrawRenderBatchActive();
    I.savedProj = rlGetMatrixProjection();
    I.savedView = rlGetMatrixModelview();
    I.sizeTo(rw, rh, logicalW, logicalH);
    if (I.scene.id == 0) {
        I.failed = true;
        restoreTarget();
        return false;
    }
    I.lw = logicalW;
    I.lh = logicalH;
    BeginTextureMode(I.scene);
    if (I.msaa) glBindFramebuffer(GL_FRAMEBUFFER, I.msaa);
    ClearBackground(BLACK);
    rlScalef(static_cast<float>(rw) / logicalW, static_cast<float>(rh) / logicalH, 1.0f);
    active_ = true;
    return true;
}

void LensPass::scissor(int x, int y, int w, int h) const {
    const Impl& I = *impl_;
    const float sx = static_cast<float>(I.rw) / I.lw, sy = static_cast<float>(I.rh) / I.lh;
    rlDrawRenderBatchActive();
    rlEnableScissorTest();
    // Round the bounds outward together. Rounding origin and extent separately
    // can crop the last row or column at fractional display scales.
    const int left = static_cast<int>(std::floor(x * sx));
    const int right = static_cast<int>(std::ceil((x + w) * sx));
    const int top = static_cast<int>(std::floor(y * sy));
    const int bottom = static_cast<int>(std::ceil((y + h) * sy));
    rlScissor(left, I.rh - bottom, right - left, bottom - top);
}

void LensPass::restoreTarget() {
    if (target_) {
        BeginTextureMode(*target_);
    }
    rlSetMatrixProjection(impl_->savedProj);
    rlSetMatrixModelview(impl_->savedView);
}

void LensPass::end(const lens::Params& p) {
    if (!active_) {
        return;
    }
    active_ = false;
    Impl& I = *impl_;
    I.resolveSamples();
    EndTextureMode();

    // Only the blurred contribution needs mipmaps. On high-DPI screens
    // downsample once to logical pixels, keeping the sharp scene at native size.
    // Night vision already needs the full mip chain for metering and halos.
    const bool blur = p.blur > 0.01f;
    bool reduced = blur && !p.nvg && I.rw > I.lw && I.rh > I.lh;
    if (reduced && !I.softScene.id) {
        I.softScene = LoadRenderTexture(I.lw, I.lh);
        if (I.softScene.id) SetTextureWrap(I.softScene.texture, TEXTURE_WRAP_CLAMP);
    }
    reduced = reduced && I.softScene.id && I.softScene.texture.id;
    if (reduced) {
        BeginTextureMode(I.softScene);
        ClearBackground(BLACK);
        // Force level zero even if the source still has mips from night vision.
        BeginShaderMode(I.brightSh);
        const float copy = -1.0f;
        SetShaderValue(I.brightSh, I.locThreshold, &copy, SHADER_UNIFORM_FLOAT);
        quad(I.scene.texture.id, 0, 0, static_cast<float>(I.lw), static_cast<float>(I.lh));
        EndShaderMode();
        EndTextureMode();
        Texture2D& tex = I.softScene.texture;
        rlGenTextureMipmaps(tex.id, tex.width, tex.height, tex.format, &tex.mipmaps);
        SetTextureFilter(tex, TEXTURE_FILTER_TRILINEAR);
    }
    if ((blur && !reduced) || p.nvg) {
        int m = 1;
        rlGenTextureMipmaps(I.scene.texture.id, I.scene.texture.width, I.scene.texture.height, I.scene.texture.format, &m);
        if (I.sceneMips != m) {
            I.sceneMips = m;
            I.scene.texture.mipmaps = m;
            SetTextureFilter(I.scene.texture, TEXTURE_FILTER_TRILINEAR);
        }
    }

    // Bright parts, half size, then mipmaps of them (not needed with the optics off).
    const bool glow = (p.glare > 0 || p.dirt > 0) && !p.nvg;
    if (glow) {
    BeginTextureMode(I.bright);
    ClearBackground(BLACK);
    BeginShaderMode(I.brightSh);
    const float threshold = 0.80f;
    SetShaderValue(I.brightSh, I.locThreshold, &threshold, SHADER_UNIFORM_FLOAT);
    quad(I.scene.texture.id, 0, 0, static_cast<float>(I.bright.texture.width), static_cast<float>(I.bright.texture.height));
    EndShaderMode();
    EndTextureMode();
    int mips = 1;
    rlGenTextureMipmaps(I.bright.texture.id, I.bright.texture.width, I.bright.texture.height, I.bright.texture.format,
                        &mips);
    if (I.bright.texture.mipmaps != mips) {
        I.bright.texture.mipmaps = mips;
        SetTextureFilter(I.bright.texture, TEXTURE_FILTER_TRILINEAR);
    }
    }

    // Night vision draws into one of two pictures (the other is last frame's, for the phosphor's persistence)
    // and then that picture to the screen; otherwise straight to the screen.
    if (p.nvg) {
        for (RenderTexture2D& t : I.hist) {
            if (t.id == 0) {
                t = LoadRenderTexture(I.lw, I.lh);
                SetTextureFilter(t.texture, TEXTURE_FILTER_BILINEAR);
                SetTextureWrap(t.texture, TEXTURE_WRAP_CLAMP);
                I.histValid = false;
            }
        }
    } else {
        I.clearHistory();
    }
    const bool toHist = p.nvg && I.hist[0].id != 0 && I.hist[1].id != 0;   // (a failed allocation: no persistence)
    if (toHist) {
        BeginTextureMode(I.hist[I.histCur]);
        ClearBackground(BLACK);
        rlSetBlendFactors(RL_ONE, RL_ZERO, RL_FUNC_ADD);   // keep the glow in alpha as written, not blended
        BeginBlendMode(BLEND_CUSTOM);
    } else {
        I.histValid = false;
        restoreTarget();
        // The picture is opaque and covers the screen; written as it is (the shader may put the tube's glow in
        // alpha, which must not blend with what was there).
        rlSetBlendFactors(RL_ONE, RL_ZERO, RL_FUNC_ADD);
        BeginBlendMode(BLEND_CUSTOM);
    }
    BeginShaderMode(I.lensSh);
    const float aspect = static_cast<float>(I.lw) / I.lh;
    const float vig[3] = {p.vigR0, p.vigR1, p.vigMax};
    SetShaderValue(I.lensSh, I.locAspect, &aspect, SHADER_UNIFORM_FLOAT);
    SetShaderValue(I.lensSh, I.locDistort, &p.distortion, SHADER_UNIFORM_FLOAT);
    SetShaderValue(I.lensSh, I.locAberr, &p.aberration, SHADER_UNIFORM_FLOAT);
    SetShaderValue(I.lensSh, I.locGlare, &p.glare, SHADER_UNIFORM_FLOAT);
    SetShaderValue(I.lensSh, I.locDirtAmt, &p.dirt, SHADER_UNIFORM_FLOAT);
    SetShaderValue(I.lensSh, I.locVig, vig, SHADER_UNIFORM_VEC3);
    SetShaderValue(I.lensSh, I.locDesat, &p.desat, SHADER_UNIFORM_FLOAT);
    const float lodBias = std::log2(std::max(1.0f, static_cast<float>(I.rw) / I.lw));
    SetShaderValue(I.lensSh, I.locLodBias, &lodBias, SHADER_UNIFORM_FLOAT);
    const float res[2] = {static_cast<float>(I.lw), static_cast<float>(I.lh)};
    SetShaderValue(I.lensSh, I.locGrain, &p.grain, SHADER_UNIFORM_FLOAT);
    SetShaderValue(I.lensSh, I.locTime, &p.time, SHADER_UNIFORM_FLOAT);
    SetShaderValue(I.lensSh, I.locRes, res, SHADER_UNIFORM_VEC2);
    const float softBias = reduced ? 0.0f : lodBias;
    SetShaderValue(I.lensSh, I.locSoftBias, &softBias, SHADER_UNIFORM_FLOAT);
    const int sceneUnit = 0;
    if (reduced) SetShaderValueTexture(I.lensSh, I.locSoftScene, I.softScene.texture);
    else SetShaderValue(I.lensSh, I.locSoftScene, &sceneUnit, SHADER_UNIFORM_INT);
    SetShaderValue(I.lensSh, I.locBlur, &p.blur, SHADER_UNIFORM_FLOAT);
    SetShaderValue(I.lensSh, I.locTunnel, &p.tunnel, SHADER_UNIFORM_FLOAT);
    SetShaderValue(I.lensSh, I.locDim, &p.dim, SHADER_UNIFORM_FLOAT);
    const int dropCount = std::max(0, std::min(p.drops, lens::Params::kMaxDrops));
    SetShaderValue(I.lensSh, I.locDropCount, &dropCount, SHADER_UNIFORM_INT);
    if (dropCount > 0) {
        SetShaderValueV(I.lensSh, I.locDropA, p.dropA, SHADER_UNIFORM_VEC4, dropCount);
        SetShaderValueV(I.lensSh, I.locDropB, p.dropB, SHADER_UNIFORM_VEC4, dropCount);
    }
    const float nvgOn = p.nvg ? 1.0f : 0.0f;
    const float persist = toHist && I.histValid ? std::pow(0.55f, std::max(0.0f, p.dt) * 60.0f) : 0.0f;
    SetShaderValue(I.lensSh, I.locNvg, &nvgOn, SHADER_UNIFORM_FLOAT);
    SetShaderValue(I.lensSh, I.locNvgGain, &p.nvgGain, SHADER_UNIFORM_FLOAT);
    SetShaderValue(I.lensSh, I.locNvgTint, p.nvgTint, SHADER_UNIFORM_VEC3);
    // Start with the current scene on activation or resize. A short flash
    // then contributes only its share of a 150 ms exposure response.
    const float adapt = toHist && I.histValid ? -std::expm1(-std::max(0.0f, p.dt) / 0.15f) : 1.0f;
    SetShaderValue(I.lensSh, I.locAdapt, &adapt, SHADER_UNIFORM_FLOAT);
    SetShaderValue(I.lensSh, I.locPersist, &persist, SHADER_UNIFORM_FLOAT);
    SetShaderValueTexture(I.lensSh, I.locPrev, toHist && I.histValid ? I.hist[1 - I.histCur].texture : I.dirt);
    SetShaderValueTexture(I.lensSh, I.locBright, I.bright.texture);
    SetShaderValueTexture(I.lensSh, I.locDirt, I.dirt);
    quad(I.scene.texture.id, 0, 0, static_cast<float>(I.lw), static_cast<float>(I.lh));
    EndShaderMode();
    if (toHist) {
        EndTextureMode();
        restoreTarget();
        quad(I.hist[I.histCur].texture.id, 0, 0, static_cast<float>(I.lw), static_cast<float>(I.lh));   // still ONE, ZERO
        rlDrawRenderBatchActive();
        EndBlendMode();
        I.histCur = 1 - I.histCur;
        I.histValid = true;
    } else {
        rlDrawRenderBatchActive();
        EndBlendMode();
        if (p.nvg) {
            I.histValid = false;
        }
    }
}

void LensPass::preload() {
    if (!impl_->loaded) {
        impl_->load();
    }
}

void LensPass::shutdown() {
    impl_->unload();
    active_ = false;
}
