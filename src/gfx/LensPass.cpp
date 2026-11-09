#include "gfx/LensPass.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "raylib.h"
#include "rlgl.h"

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
uniform float uTunnel;
uniform float uDim;
uniform float uLodBias;       // log2(window pixels per logical pixel): the blur is as wide on any screen
uniform int uDropCount;
uniform vec4 uDropA[24];      // x, y (aspect-scaled, y up, half-height units), radius, alpha
uniform vec4 uDropB[24];      // trail length upward, kind (0 blood, 1 sweat, 2 grime)
out vec4 finalColor;

// Same as lens::warp (core/Lens.cpp): barrel distortion, the left and right edge midpoints stay put.
vec2 warp(vec2 uv, float k) {
    vec2 p = uv * 2.0 - 1.0;
    vec2 q = vec2(p.x * uAspect, p.y);
    p *= (1.0 + k * dot(q, q)) / (1.0 + k * uAspect * uAspect);
    return p * 0.5 + 0.5;
}

void main() {
    vec2 uv = fragTexCoord;

    // Drops on the outside of the lens: each is a little lens of its own (the picture behind it is seen
    // shrunk and turned round), tinted by what it is, with a dark rim and a highlight.
    vec2 qp = (uv * 2.0 - 1.0) * vec2(uAspect, 1.0);
    vec2 refrQ = vec2(0.0);
    float blood = 0.0, grime = 0.0, rim = 0.0, spec = 0.0;
    for (int i = 0; i < 24; i++) {
        if (i >= uDropCount) break;
        vec4 a = uDropA[i];
        vec4 b = uDropB[i];
        float ty = b.x > 0.0005 ? clamp((qp.y - a.y) / b.x, 0.0, 1.0) : 0.0;
        vec2 c = vec2(a.x, a.y + ty * b.x);
        float rr = a.z * mix(1.0, 0.32, ty);
        float d = length(qp - c) / rr;
        if (d < 1.0) {
            float body = ty < 0.02 ? 1.0 : 0.5;          // the streak is thinner and fainter than the bead
            float h = sqrt(1.0 - d * d);                 // dome height
            float w = a.w * body * (1.0 - smoothstep(0.8, 1.0, d));
            refrQ += (c - qp) * 1.4 * h * w;
            if (b.y < 0.5) blood = max(blood, w); else if (b.y > 1.5) grime = max(grime, w);
            rim = max(rim, w * smoothstep(0.55, 0.95, d));
            spec = max(spec, a.w * body * (1.0 - smoothstep(0.0, 0.38, length(qp - (c + vec2(-0.32, 0.36) * rr)) / rr)));
        }
    }
    uv += refrQ / vec2(uAspect, 1.0) * 0.5;

    vec2 uvG = warp(uv, uDistort);
    // Colour fringing: red a touch larger, blue a touch smaller, about the middle, growing with the radius.
    vec2 q = (uv * 2.0 - 1.0) * vec2(uAspect, 1.0);
    float fr = uAberr * dot(q, q);
    vec2 uvR = 0.5 + (uvG - 0.5) * (1.0 + fr);
    vec2 uvB = 0.5 + (uvG - 0.5) * (1.0 - fr);
    vec3 col = vec3(textureLod(texture0, clamp(uvR, 0.0, 1.0), 0.0).r,
                    textureLod(texture0, clamp(uvG, 0.0, 1.0), 0.0).g,
                    textureLod(texture0, clamp(uvB, 0.0, 1.0), 0.0).b);

    // Hurt: the picture goes soft, more toward the edges (and everywhere for a moment after a hit).
    float rEdge = length(fragTexCoord * 2.0 - 1.0);
    float soft = uBlur * (0.3 + 0.7 * smoothstep(0.15, 1.0, rEdge));
    if (soft > 0.01) {
        // Five taps at a lower mip, spread over the blur's width: soft, without the squares of one deep mip.
        float lod = uLodBias + soft * 2.2;
        vec2 o = vec2(1.0 / uAspect, 1.0) * (0.004 + 0.012 * soft);
        vec3 b = textureLod(texture0, clamp(uvG, 0.0, 1.0), lod).rgb * 0.28;
        b += textureLod(texture0, clamp(uvG + vec2(o.x, o.y * 0.3), 0.0, 1.0), lod).rgb * 0.18;
        b += textureLod(texture0, clamp(uvG - vec2(o.x, o.y * 0.3), 0.0, 1.0), lod).rgb * 0.18;
        b += textureLod(texture0, clamp(uvG + vec2(-o.x * 0.3, o.y), 0.0, 1.0), lod).rgb * 0.18;
        b += textureLod(texture0, clamp(uvG + vec2(o.x * 0.3, -o.y), 0.0, 1.0), lod).rgb * 0.18;
        col = mix(col, b, min(1.0, soft * 1.3));
    }

    vec3 avg = vec3(0.0);
    vec3 d = texture(uDirt, uv).rgb;
    if (uGlare > 0.0 || uDirtAmt > 0.0) {
    // Glare: a tight halo and a wide soft one round anything bright.
    vec3 g1 = textureLod(uBright, uvG, 1.0).rgb;
    vec3 g2 = textureLod(uBright, uvG, 3.0).rgb;
    vec3 g3 = textureLod(uBright, uvG, 5.0).rgb;
    vec3 g4 = textureLod(uBright, uvG, 6.5).rgb;
    col += (g1 * 0.18 + g2 * 0.30 + g3 * 0.32 + g4 * 0.25) * (0.5 * uGlare);
    // A faint ghost of bright things mirrored through the middle (a reflection between lens surfaces).
    col += textureLod(uBright, vec2(1.0) - uvG, 4.5).rgb * vec3(0.45, 0.65, 1.0) * (0.10 * uGlare);
    // Veiling glare: a view full of bright sky lifts the shadows a little.
    avg = textureLod(uBright, vec2(0.5), 12.0).rgb;
    col += avg * (0.10 * uGlare);

    // Dust and scratches on the lens itself (they do not bend with the picture) catch the light near them.
    float dirt = d.r + d.g * 0.9 + d.b * 0.6;
    vec3 nearGlow = textureLod(uBright, uvG, 4.0).rgb * 0.7 + textureLod(uBright, uvG, 6.0).rgb * 0.8 + avg * 0.2;
    col += dirt * nearGlow * (1.5 * uDirtAmt);
    col *= 1.0 - 0.035 * uDirtAmt * d.r;   // a speck blocks a little light everywhere
    } else {
        avg = vec3(0.25);   // no bright pass (optics off): a fixed light level for the drops' highlights
    }

    // What is on the lens: blood (dark red, thick), grime (dark brown), sweat (clear: only rim and highlight).
    col = mix(col, col * vec3(0.40, 0.035, 0.03) + vec3(0.09, 0.0, 0.0), blood * 0.85);
    col = mix(col, col * vec3(0.30, 0.26, 0.22), grime * 0.8);
    col *= 1.0 - rim * 0.4;
    col += spec * (0.18 + avg * 0.8) * vec3(1.0, 0.97, 0.94);

    // Hurt: colour drains away, a moment of dimming after a hit, the view closing in on the heartbeat.
    float lum = dot(col, vec3(0.2126, 0.7152, 0.0722));
    col = mix(col, vec3(lum) * vec3(1.0, 0.98, 0.96), uDesat);
    col *= 1.0 - uDim;
    col *= 1.0 - uTunnel * smoothstep(0.25, 1.15, rEdge);

    // Optical vignette (ellipse fitted to the screen, as the old overlay).
    float r = length(uv * 2.0 - 1.0);
    col *= 1.0 - smoothstep(uVig.x, uVig.y, r) * uVig.z;
    // The lens housing: the sliver past the picture's corners (edge pixels stretched) goes softly dark.
    vec2 e = min(uvG, vec2(1.0) - uvG);
    col *= clamp(min(e.x, e.y) * 30.0 + 1.0, 0.0, 1.0);

    finalColor = vec4(col, 1.0);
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
    RenderTexture2D scene{}, bright{};
    int rw = 0, rh = 0, lw = 0, lh = 0;
    Shader brightSh{}, lensSh{};
    Texture2D dirt{};
    int locThreshold = -1;
    int locDesat = -1, locBlur = -1, locTunnel = -1, locDim = -1, locDropCount = -1, locDropA = -1, locDropB = -1;
    int sceneMips = 1;
    int locLodBias = -1;
    int locAspect = -1, locDistort = -1, locAberr = -1, locGlare = -1, locDirtAmt = -1, locVig = -1, locBright = -1,
        locDirt = -1;
    Matrix savedProj{}, savedView{};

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

    // The picture at the window's real resolution; the bright copy at half the logical size, so the glare (read
    // at fixed mip levels) is as wide on a Retina screen as on a plain one.
    void sizeTo(int w, int h, int logicalW, int logicalH) {
        if (w == rw && h == rh && scene.id != 0) {
            return;
        }
        if (scene.id != 0) {
            UnloadRenderTexture(scene);
            UnloadRenderTexture(bright);
        }
        rw = w;
        rh = h;
        sceneMips = 1;
        scene = LoadRenderTexture(w, h);
        SetTextureFilter(scene.texture, TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(scene.texture, TEXTURE_WRAP_CLAMP);
        bright = LoadRenderTexture(std::max(1, logicalW / 2), std::max(1, logicalH / 2));
        SetTextureWrap(bright.texture, TEXTURE_WRAP_CLAMP);
    }

    void unload() {
        if (scene.id != 0) {
            UnloadRenderTexture(scene);
            UnloadRenderTexture(bright);
            scene = {};
            bright = {};
        }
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

bool LensPass::begin(int logicalW, int logicalH) {
    Impl& I = *impl_;
    if (active_ || I.failed || (!I.loaded && !I.load())) {
        return false;
    }
    const int rw = std::max(1, GetRenderWidth()), rh = std::max(1, GetRenderHeight());
    I.sizeTo(rw, rh, logicalW, logicalH);
    if (I.scene.id == 0) {
        I.failed = true;
        return false;
    }
    I.lw = logicalW;
    I.lh = logicalH;
    rlDrawRenderBatchActive();
    I.savedProj = rlGetMatrixProjection();
    I.savedView = rlGetMatrixModelview();
    BeginTextureMode(I.scene);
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
    rlScissor(static_cast<int>(x * sx), static_cast<int>(I.rh - (y + h) * sy), static_cast<int>(w * sx),
              static_cast<int>(h * sy));
}

void LensPass::end(const lens::Params& p) {
    if (!active_) {
        return;
    }
    active_ = false;
    Impl& I = *impl_;
    EndTextureMode();

    // The blur of being hurt reads the picture's mipmaps: made only while it is needed.
    if (p.blur > 0.005f) {
        int m = 1;
        rlGenTextureMipmaps(I.scene.texture.id, I.scene.texture.width, I.scene.texture.height, I.scene.texture.format, &m);
        if (I.sceneMips != m) {
            I.sceneMips = m;
            I.scene.texture.mipmaps = m;
            SetTextureFilter(I.scene.texture, TEXTURE_FILTER_TRILINEAR);
        }
    }

    // Bright parts, half size, then mipmaps of them (not needed with the optics off).
    const bool glow = p.glare > 0 || p.dirt > 0;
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

    // Back to the screen exactly as the frame had it, then the picture through the lens.
    rlSetMatrixProjection(I.savedProj);
    rlSetMatrixModelview(I.savedView);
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
    SetShaderValue(I.lensSh, I.locBlur, &p.blur, SHADER_UNIFORM_FLOAT);
    SetShaderValue(I.lensSh, I.locTunnel, &p.tunnel, SHADER_UNIFORM_FLOAT);
    SetShaderValue(I.lensSh, I.locDim, &p.dim, SHADER_UNIFORM_FLOAT);
    const int dropCount = std::max(0, std::min(p.drops, lens::Params::kMaxDrops));
    SetShaderValue(I.lensSh, I.locDropCount, &dropCount, SHADER_UNIFORM_INT);
    if (dropCount > 0) {
        SetShaderValueV(I.lensSh, I.locDropA, p.dropA, SHADER_UNIFORM_VEC4, dropCount);
        SetShaderValueV(I.lensSh, I.locDropB, p.dropB, SHADER_UNIFORM_VEC4, dropCount);
    }
    SetShaderValueTexture(I.lensSh, I.locBright, I.bright.texture);
    SetShaderValueTexture(I.lensSh, I.locDirt, I.dirt);
    quad(I.scene.texture.id, 0, 0, static_cast<float>(I.lw), static_cast<float>(I.lh));
    EndShaderMode();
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
