#include "gfx/Canvas.h"
#include "core/Config.h"
#include "core/FontFiles.h"
#include "gfx/LensPass.h"

#include <algorithm>
#include <cmath>

#include "raylib.h"
#include "rlgl.h"

namespace {

Color toColor(RGBA c) { return Color{c.r, c.g, c.b, c.a}; }

inline void put(const Affine& t, double x, double y) {
    rlVertex2f(static_cast<float>(t.a * x + t.c * y + t.e),
               static_cast<float>(t.b * x + t.d * y + t.f));
}

} // namespace

struct Canvas::FontSlot {
    Font font{};
    float size = 0;      // logical pixel size requested by the game
    float baseline = 0;  // baseline offset from the glyph-box top, in em
    float spacing = 0;
};

struct Canvas::ScreenTexture {
    Texture2D tex{};
    int w = 0;
    int h = 0;
    int filter = -1;
};

// Colour from the world texture, coverage from the mask (one byte per screen pixel, top-down): see drawGlTextureMasked.
struct Canvas::MaskShader {
    Shader shader{};
    int maskLoc = -1, fullLoc = -1;
};

namespace {
const char* kMaskFs = R"(#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
uniform sampler2D texture0;
uniform sampler2D maskTex;
uniform vec2 fullSize;
out vec4 finalColor;
void main() {
    vec2 uv = fragTexCoord;
    float k = texelFetch(maskTex, ivec2(uv.x * fullSize.x, (1.0 - uv.y) * fullSize.y), 0).r;
    finalColor = vec4(texture(texture0, uv).rgb, k);
}
)";
} // namespace

Canvas::Canvas() = default;

Canvas::~Canvas() = default;

void Canvas::init(const std::string& assetsDir, float dpiScale) {
    assetsDir_ = assetsDir;
    dpiScale_ = std::max(1.0f, dpiScale);
    lens_ = std::make_unique<LensPass>();
    lens_->preload();
}

void Canvas::shutdown() {
    for (auto& entry : fonts_) {
        UnloadFont(entry.second->font);  // no-op for the built-in default font
    }
    fonts_.clear();
    if (screen_ && screen_->tex.id != 0) {
        UnloadTexture(screen_->tex);
    }
    for (auto& o : overlays_) {
        if (o && o->tex.id != 0) {
            UnloadTexture(o->tex);
        }
        o.reset();
    }
    for (auto& m : masks_) {
        if (m && m->tex.id != 0) {
            UnloadTexture(m->tex);
        }
        m.reset();
    }
    if (maskShader_) {
        UnloadShader(maskShader_->shader);
        maskShader_.reset();
    }
    screen_.reset();
    if (lens_) {
        lens_->shutdown();
        lens_.reset();
    }
}

bool Canvas::beginLens() {
    if (!lens_) {
        lens_ = std::make_unique<LensPass>();
    }
    return lens_->begin(cfg::WIDTH, cfg::HEIGHT, frameTarget_);
}

void Canvas::endLens(const lens::Params& p) {
    if (lens_) {
        lens_->end(p);
    }
}

void Canvas::setClip(double x, double y, double w, double h) {
    clipOn_ = true;
    clipX_ = static_cast<int>(x);
    clipY_ = static_cast<int>(y);
    clipW_ = static_cast<int>(w);
    clipH_ = static_cast<int>(h);
    if (lens_ && lens_->active()) {
        lens_->scissor(clipX_, clipY_, clipW_, clipH_);   // the offscreen picture is window size, not logical size
        return;
    }
    if (frameTarget_) {
        const float sx = static_cast<float>(frameTarget_->texture.width) / cfg::WIDTH;
        const float sy = static_cast<float>(frameTarget_->texture.height) / cfg::HEIGHT;
        rlDrawRenderBatchActive();
        rlEnableScissorTest();
        rlScissor(static_cast<int>(clipX_ * sx), static_cast<int>((cfg::HEIGHT - clipY_ - clipH_) * sy),
                  static_cast<int>(clipW_ * sx), static_cast<int>(clipH_ * sy));
        return;
    }
    BeginScissorMode(clipX_, clipY_, clipW_, clipH_);
}

void Canvas::clearClip() {
    clipOn_ = false;
    EndScissorMode();
}

void Canvas::beginFrame() {
    xf_ = Affine{};
    color_ = RGBA(255, 255, 255);
    strokeW_ = 1;
    cap_ = Cap::Square;
    // Tessellated shapes are emitted without regard to winding.
    rlDisableBackfaceCulling();
}

// ============================================================
// VERTEX-COLOURED TRIANGLES
// ============================================================

void Canvas::beginTriangles() {
    rlBegin(RL_TRIANGLES);
}

void Canvas::vertex(double x, double y, RGBA c) {
    rlColor4ub(c.r, c.g, c.b, c.a);
    put(xf_, x, y);
}

void Canvas::endTriangles() {
    rlEnd();
}

// ============================================================
// TEXT
// ============================================================

void Canvas::setFont(int size, bool bold) {
    fontKey_ = size * 2 + (bold ? 1 : 0);
}

Canvas::FontSlot& Canvas::currentFont() {
    auto it = fonts_.find(fontKey_);
    if (it != fonts_.end()) {
        return *it->second;
    }

    int size = fontKey_ / 2;
    bool bold = (fontKey_ & 1) != 0;
    auto slot = std::make_unique<FontSlot>();
    slot->size = static_cast<float>(size);

    // An override in assets/fonts, then the bundled typeface, then system fonts.
    const std::vector<std::string> candidates = fontfiles::candidates(assetsDir_, bold);

    bool loaded = false;
    for (const std::string& path : candidates) {
        if (!FileExists(path.c_str())) {
            continue;
        }
        // Rasterise at device resolution so text stays sharp on HiDPI.
        int atlasSize = static_cast<int>(std::lround(size * dpiScale_));
        Font font = LoadFontEx(path.c_str(), atlasSize, nullptr, 0);
        if (font.texture.id != 0 && font.texture.id != GetFontDefault().texture.id) {
            SetTextureFilter(font.texture, TEXTURE_FILTER_BILINEAR);
            slot->font = font;
            loaded = true;
            break;
        }
    }
    if (!loaded) {
        slot->font = GetFontDefault();
        slot->spacing = slot->size / 10.0f;
    }

    // The bottom of 'H' sits on the baseline.
    int gi = GetGlyphIndex(slot->font, 'H');
    float bottom = slot->font.glyphs[gi].offsetY + slot->font.recs[gi].height;
    slot->baseline = bottom / static_cast<float>(slot->font.baseSize);

    FontSlot& ref = *slot;
    fonts_.emplace(fontKey_, std::move(slot));
    return ref;
}

int Canvas::stringWidth(const std::string& text) {
    FontSlot& f = currentFont();
    return static_cast<int>(std::lround(MeasureTextEx(f.font, text.c_str(), f.size, f.spacing).x));
}

void Canvas::drawString(const std::string& text, double x, double y) {
    FontSlot& f = currentFont();
    // Column-major 4x4 form of the current affine transform.
    const float m[16] = {
            static_cast<float>(xf_.a), static_cast<float>(xf_.b), 0, 0,
            static_cast<float>(xf_.c), static_cast<float>(xf_.d), 0, 0,
            0, 0, 1, 0,
            static_cast<float>(xf_.e), static_cast<float>(xf_.f), 0, 1};
    rlPushMatrix();
    rlMultMatrixf(m);
    DrawTextEx(f.font, text.c_str(),
               Vector2{static_cast<float>(x), static_cast<float>(y - f.baseline * f.size)},
               f.size, f.spacing, toColor(color_));
    rlPopMatrix();
}

// ============================================================
// IMAGES
// ============================================================

void Canvas::drawPixels(const uint32_t* rgba, int w, int h, bool smooth) {
    if (!screen_) {
        screen_ = std::make_unique<ScreenTexture>();
    }
    ScreenTexture& s = *screen_;
    // Finish quads sampling the previous pixels before replacing or updating the texture.
    if (s.tex.id != 0) rlDrawRenderBatchActive();
    if (s.w != w || s.h != h) {
        if (s.tex.id != 0) {
            UnloadTexture(s.tex);
        }
        Image blank = GenImageColor(w, h, BLACK);
        s.tex = LoadTextureFromImage(blank);
        UnloadImage(blank);
        s.w = w;
        s.h = h;
        s.filter = -1;
    }
    UpdateTexture(s.tex, rgba);
    int filter = smooth ? TEXTURE_FILTER_BILINEAR : TEXTURE_FILTER_POINT;
    if (filter != s.filter) {
        SetTextureFilter(s.tex, filter);
        s.filter = filter;
    }

    rlSetTexture(s.tex.id);
    rlBegin(RL_QUADS);
    rlColor4ub(255, 255, 255, 255);
    rlNormal3f(0, 0, 1);
    rlTexCoord2f(0, 0);
    put(xf_, 0, 0);
    rlTexCoord2f(0, 1);
    put(xf_, 0, h);
    rlTexCoord2f(1, 1);
    put(xf_, w, h);
    rlTexCoord2f(1, 0);
    put(xf_, w, 0);
    rlEnd();
    rlSetTexture(0);
}

bool Canvas::drawGlTexture(unsigned id, int w, int h, bool smooth) {
    if (id == 0 || w <= 0 || h <= 0) {
        return false;
    }
    const int filter = smooth ? RL_TEXTURE_FILTER_LINEAR : RL_TEXTURE_FILTER_NEAREST;
    rlTextureParameters(id, RL_TEXTURE_MIN_FILTER, filter);
    rlTextureParameters(id, RL_TEXTURE_MAG_FILTER, filter);
    rlDrawRenderBatchActive();
    rlDisableColorBlend();   // opaque: the texture's alpha is a ground mask, not coverage
    rlSetTexture(id);
    rlBegin(RL_QUADS);
    rlColor4ub(255, 255, 255, 255);
    rlNormal3f(0, 0, 1);
    rlTexCoord2f(0, 1);   // (GL rows run bottom-up)
    put(xf_, 0, 0);
    rlTexCoord2f(0, 0);
    put(xf_, 0, h);
    rlTexCoord2f(1, 0);
    put(xf_, w, h);
    rlTexCoord2f(1, 1);
    put(xf_, w, 0);
    rlEnd();
    rlSetTexture(0);
    rlDrawRenderBatchActive();
    rlEnableColorBlend();
    return true;
}

bool Canvas::canDrawGl() const { return true; }

bool Canvas::drawGlTextureMasked(unsigned id, int fullW, int fullH, int x0, int y0, int w, int h, const uint8_t* mask,
                                 bool smooth) {
    if (id == 0 || w <= 0 || h <= 0 || x0 < 0 || y0 < 0 || x0 + w > fullW || y0 + h > fullH) {
        return false;
    }
    if (!maskShader_) {
        maskShader_ = std::make_unique<MaskShader>();
        maskShader_->shader = LoadShaderFromMemory(nullptr, kMaskFs);
        maskShader_->maskLoc = GetShaderLocation(maskShader_->shader, "maskTex");
        maskShader_->fullLoc = GetShaderLocation(maskShader_->shader, "fullSize");
    }
    if (maskShader_->shader.id == 0 || maskShader_->maskLoc < 0) {
        return false;
    }
    std::unique_ptr<ScreenTexture>& slot = masks_[maskNext_];
    maskNext_ = (maskNext_ + 1) % kOverlayRing;
    if (!slot) {
        slot = std::make_unique<ScreenTexture>();
    }
    ScreenTexture& m = *slot;
    if (m.w != fullW || m.h != fullH) {
        if (m.tex.id != 0) {
            UnloadTexture(m.tex);
        }
        std::vector<uint8_t> blank(static_cast<size_t>(fullW) * fullH, 0);
        Image img{blank.data(), fullW, fullH, 1, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE};
        m.tex = LoadTextureFromImage(img);
        SetTextureFilter(m.tex, TEXTURE_FILTER_POINT);
        m.w = fullW;
        m.h = fullH;
    }
    rlDrawRenderBatchActive();
    UpdateTextureRec(m.tex, Rectangle{static_cast<float>(x0), static_cast<float>(y0), static_cast<float>(w),
                                      static_cast<float>(h)},
                     mask);
    const int filter = smooth ? RL_TEXTURE_FILTER_LINEAR : RL_TEXTURE_FILTER_NEAREST;
    rlTextureParameters(id, RL_TEXTURE_MIN_FILTER, filter);
    rlTextureParameters(id, RL_TEXTURE_MAG_FILTER, filter);
    const float full[2] = {static_cast<float>(fullW), static_cast<float>(fullH)};
    BeginShaderMode(maskShader_->shader);
    SetShaderValue(maskShader_->shader, maskShader_->fullLoc, full, SHADER_UNIFORM_VEC2);
    SetShaderValueTexture(maskShader_->shader, maskShader_->maskLoc, m.tex);
    const float u0 = static_cast<float>(x0) / fullW, u1 = static_cast<float>(x0 + w) / fullW;
    const float v0 = 1.0f - static_cast<float>(y0) / fullH, v1 = 1.0f - static_cast<float>(y0 + h) / fullH;
    rlSetTexture(id);
    rlBegin(RL_QUADS);
    rlColor4ub(255, 255, 255, 255);
    rlNormal3f(0, 0, 1);
    rlTexCoord2f(u0, v0);
    put(xf_, x0, y0);
    rlTexCoord2f(u0, v1);
    put(xf_, x0, y0 + h);
    rlTexCoord2f(u1, v1);
    put(xf_, x0 + w, y0 + h);
    rlTexCoord2f(u1, v0);
    put(xf_, x0 + w, y0);
    rlEnd();
    rlSetTexture(0);
    EndShaderMode();
    return true;
}

void Canvas::drawPixelsRegion(const uint32_t* region, int rx, int ry, int rw, int rh, int fullW, int fullH,
                              bool smooth) {
    if (rw <= 0 || rh <= 0) {
        return;
    }
    std::unique_ptr<ScreenTexture>& slot = overlays_[overlayNext_];
    overlayNext_ = (overlayNext_ + 1) % kOverlayRing;
    if (!slot) {
        slot = std::make_unique<ScreenTexture>();
    }
    ScreenTexture& s = *slot;
    if (s.w != fullW || s.h != fullH) {
        if (s.tex.id != 0) {
            UnloadTexture(s.tex);
        }
        Image blank = GenImageColor(fullW, fullH, BLANK);
        s.tex = LoadTextureFromImage(blank);
        UnloadImage(blank);
        s.w = fullW;
        s.h = fullH;
        s.filter = -1;
    }
    // Quads already queued may sample this texture: flush before changing it.
    rlDrawRenderBatchActive();
    UpdateTextureRec(s.tex, Rectangle{static_cast<float>(rx), static_cast<float>(ry), static_cast<float>(rw),
                                      static_cast<float>(rh)},
                     region);
    int filter = smooth ? TEXTURE_FILTER_BILINEAR : TEXTURE_FILTER_POINT;
    if (filter != s.filter) {
        SetTextureFilter(s.tex, filter);
        s.filter = filter;
    }
    const float u0 = static_cast<float>(rx) / fullW;
    const float v0 = static_cast<float>(ry) / fullH;
    const float u1 = static_cast<float>(rx + rw) / fullW;
    const float v1 = static_cast<float>(ry + rh) / fullH;
    rlSetTexture(s.tex.id);
    rlBegin(RL_QUADS);
    rlColor4ub(255, 255, 255, 255);
    rlNormal3f(0, 0, 1);
    rlTexCoord2f(u0, v0);
    put(xf_, rx, ry);
    rlTexCoord2f(u0, v1);
    put(xf_, rx, ry + rh);
    rlTexCoord2f(u1, v1);
    put(xf_, rx + rw, ry + rh);
    rlTexCoord2f(u1, v0);
    put(xf_, rx + rw, ry);
    rlEnd();
    rlSetTexture(0);
}
