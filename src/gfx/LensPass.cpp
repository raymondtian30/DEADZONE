#include "gfx/LensPass.h"

#include <algorithm>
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
    vec3 c = texture(texture0, fragTexCoord).rgb;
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
    vec2 uvG = warp(uv, uDistort);
    // Colour fringing: red a touch larger, blue a touch smaller, about the middle, growing with the radius.
    vec2 q = (uv * 2.0 - 1.0) * vec2(uAspect, 1.0);
    float fr = uAberr * dot(q, q);
    vec2 uvR = 0.5 + (uvG - 0.5) * (1.0 + fr);
    vec2 uvB = 0.5 + (uvG - 0.5) * (1.0 - fr);
    vec3 col = vec3(textureLod(texture0, clamp(uvR, 0.0, 1.0), 0.0).r,
                    textureLod(texture0, clamp(uvG, 0.0, 1.0), 0.0).g,
                    textureLod(texture0, clamp(uvB, 0.0, 1.0), 0.0).b);

    // Glare: a tight halo and a wide soft one round anything bright.
    vec3 g1 = textureLod(uBright, uvG, 1.0).rgb;
    vec3 g2 = textureLod(uBright, uvG, 3.0).rgb;
    vec3 g3 = textureLod(uBright, uvG, 5.0).rgb;
    vec3 g4 = textureLod(uBright, uvG, 6.5).rgb;
    col += (g1 * 0.18 + g2 * 0.30 + g3 * 0.32 + g4 * 0.25) * (0.5 * uGlare);
    // A faint ghost of bright things mirrored through the middle (a reflection between lens surfaces).
    col += textureLod(uBright, vec2(1.0) - uvG, 4.5).rgb * vec3(0.45, 0.65, 1.0) * (0.10 * uGlare);
    // Veiling glare: a view full of bright sky lifts the shadows a little.
    vec3 avg = textureLod(uBright, vec2(0.5), 12.0).rgb;
    col += avg * (0.10 * uGlare);

    // Dust and scratches on the lens itself (they do not bend with the picture) catch the light near them.
    vec3 d = texture(uDirt, uv).rgb;
    float dirt = d.r + d.g * 0.9 + d.b * 0.6;
    vec3 nearGlow = textureLod(uBright, uvG, 4.0).rgb * 0.7 + textureLod(uBright, uvG, 6.0).rgb * 0.8 + avg * 0.2;
    col += dirt * nearGlow * (1.5 * uDirtAmt);
    col *= 1.0 - 0.035 * uDirtAmt * d.r;   // a speck blocks a little light everywhere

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

    // Bright parts, half size, then mipmaps of them.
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
