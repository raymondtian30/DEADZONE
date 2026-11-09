#include "gfx/Canvas.h"
#include "core/Config.h"
#include "gfx/LensPass.h"

#include <algorithm>
#include <cmath>

#include "raylib.h"
#include "rlgl.h"

namespace {

constexpr double kTau = 6.283185307179586;
constexpr double kHalfPi = 1.5707963267948966;

// System fonts that look close to Java's logical "SansSerif" font.
const char* const kRegularFonts[] = {
        "/System/Library/Fonts/Supplemental/Arial.ttf",
        "/Library/Fonts/Arial.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "C:/Windows/Fonts/arial.ttf",
};
const char* const kBoldFonts[] = {
        "/System/Library/Fonts/Supplemental/Arial Bold.ttf",
        "/Library/Fonts/Arial Bold.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
        "C:/Windows/Fonts/arialbd.ttf",
};

Color toColor(RGBA c) { return Color{c.r, c.g, c.b, c.a}; }

inline void put(const Affine& t, double x, double y) {
    rlVertex2f(static_cast<float>(t.a * x + t.c * y + t.e),
               static_cast<float>(t.b * x + t.d * y + t.f));
}

inline void beginShape(RGBA c) {
    rlBegin(RL_TRIANGLES);
    rlColor4ub(c.r, c.g, c.b, c.a);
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
    return lens_->begin(cfg::WIDTH, cfg::HEIGHT);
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
// TRANSFORM
// ============================================================

void Canvas::translate(double tx, double ty) {
    xf_ = xf_ * Affine{1, 0, 0, 1, tx, ty};
}

void Canvas::rotate(double theta) {
    double c = std::cos(theta);
    double s = std::sin(theta);
    xf_ = xf_ * Affine{c, s, -s, c, 0, 0};
}

void Canvas::rotate(double theta, double cx, double cy) {
    translate(cx, cy);
    rotate(theta);
    translate(-cx, -cy);
}

void Canvas::scale(double sx, double sy) {
    xf_ = xf_ * Affine{sx, 0, 0, sy, 0, 0};
}

double Canvas::transformScale() const {
    return std::sqrt(std::fabs(xf_.a * xf_.d - xf_.b * xf_.c)) * dpiScale_;
}

// Enough segments that each chord spans ~3 device pixels.
int Canvas::arcSegments(double radius, double sweep) const {
    double px = radius * transformScale() * sweep / 3.0;
    return std::max(2, std::min(64, static_cast<int>(std::ceil(px))));
}

// ============================================================
// TESSELLATION
// ============================================================

void Canvas::emitTri(Pt p0, Pt p1, Pt p2) {
    put(xf_, p0.x, p0.y);
    put(xf_, p1.x, p1.y);
    put(xf_, p2.x, p2.y);
}

void Canvas::emitQuad(Pt p0, Pt p1, Pt p2, Pt p3) {
    emitTri(p0, p1, p2);
    emitTri(p0, p2, p3);
}

void Canvas::emitFan(const std::vector<Pt>& poly) {
    if (poly.size() < 3) {
        return;
    }
    beginShape(color_);
    for (size_t i = 1; i + 1 < poly.size(); i++) {
        emitTri(poly[0], poly[i], poly[i + 1]);
    }
    rlEnd();
}

void Canvas::emitRing(const std::vector<Pt>& outer, const std::vector<Pt>& inner) {
    size_t n = std::min(outer.size(), inner.size());
    if (n < 2) {
        return;
    }
    beginShape(color_);
    for (size_t i = 0; i < n; i++) {
        size_t j = (i + 1) % n;
        emitQuad(outer[i], outer[j], inner[j], inner[i]);
    }
    rlEnd();
}

void Canvas::ellipsePath(std::vector<Pt>& out, double cx, double cy, double rx, double ry, int n) const {
    out.clear();
    for (int i = 0; i < n; i++) {
        double t = kTau * i / n;
        out.push_back({cx + rx * std::cos(t), cy + ry * std::sin(t)});
    }
}

// Clockwise (on a y-down screen) from the top-left corner. Every corner
// contributes k + 1 points so two paths with the same k pair up 1:1.
void Canvas::roundRectPath(std::vector<Pt>& out, double x, double y, double w, double h,
                           double rx, double ry, int k) const {
    out.clear();
    const Pt centers[4] = {
            {x + rx, y + ry}, {x + w - rx, y + ry}, {x + w - rx, y + h - ry}, {x + rx, y + h - ry}};
    const double starts[4] = {kHalfPi * 2, kHalfPi * 3, 0, kHalfPi};
    for (int corner = 0; corner < 4; corner++) {
        for (int j = 0; j <= k; j++) {
            double t = starts[corner] + kHalfPi * j / k;
            out.push_back({centers[corner].x + rx * std::cos(t), centers[corner].y + ry * std::sin(t)});
        }
    }
}

// ============================================================
// FILLS
// ============================================================

void Canvas::fillRect(double x, double y, double w, double h) {
    if (w <= 0 || h <= 0) {
        return;
    }
    beginShape(color_);
    emitQuad({x, y}, {x + w, y}, {x + w, y + h}, {x, y + h});
    rlEnd();
}

void Canvas::fillOval(double x, double y, double w, double h) {
    if (w <= 0 || h <= 0) {
        return;
    }
    double rx = w / 2.0;
    double ry = h / 2.0;
    ellipsePath(pathA_, x + rx, y + ry, rx, ry, std::max(12, arcSegments(std::max(rx, ry), kTau)));
    emitFan(pathA_);
}

void Canvas::fillRoundRect(double x, double y, double w, double h, double arcW, double arcH) {
    if (w <= 0 || h <= 0) {
        return;
    }
    double rx = std::min(std::fabs(arcW) / 2.0, w / 2.0);
    double ry = std::min(std::fabs(arcH) / 2.0, h / 2.0);
    if (rx <= 0 || ry <= 0) {
        fillRect(x, y, w, h);
        return;
    }
    roundRectPath(pathA_, x, y, w, h, rx, ry, arcSegments(std::max(rx, ry), kHalfPi));
    emitFan(pathA_);
}

void Canvas::fillPolygon(const double* xs, const double* ys, int n) {
    pathA_.clear();
    for (int i = 0; i < n; i++) {
        pathA_.push_back({xs[i], ys[i]});
    }
    emitFan(pathA_);
}

void Canvas::fillVerticalGradient(double x, double y, double w, double h, RGBA top, RGBA bottom) {
    if (w <= 0 || h <= 0) {
        return;
    }
    beginTriangles();
    vertex(x, y, top);
    vertex(x + w, y, top);
    vertex(x + w, y + h, bottom);
    vertex(x, y, top);
    vertex(x + w, y + h, bottom);
    vertex(x, y + h, bottom);
    endTriangles();
}

// ============================================================
// STROKES
// ============================================================

void Canvas::drawLine(double x0, double y0, double x1, double y1) {
    double r = strokeW_ / 2.0;
    double dx = x1 - x0;
    double dy = y1 - y0;
    double len = std::hypot(dx, dy);
    double ux = 1;
    double uy = 0;
    if (len > 1e-9) {
        ux = dx / len;
        uy = dy / len;
    } else if (cap_ == Cap::Butt) {
        return;
    }
    // n = unit normal scaled to the half width.
    double nx = -uy * r;
    double ny = ux * r;
    Pt a{x0, y0};
    Pt b{x1, y1};
    if (cap_ == Cap::Square) {
        a = {x0 - ux * r, y0 - uy * r};
        b = {x1 + ux * r, y1 + uy * r};
    }

    beginShape(color_);
    emitQuad({a.x + nx, a.y + ny}, {b.x + nx, b.y + ny}, {b.x - nx, b.y - ny}, {a.x - nx, a.y - ny});
    if (cap_ == Cap::Round) {
        // Half discs that continue the quad's edges around each endpoint.
        int k = std::max(4, arcSegments(r, kHalfPi * 2));
        for (int i = 0; i < k; i++) {
            double t0 = kHalfPi * 2 * i / k;
            double t1 = kHalfPi * 2 * (i + 1) / k;
            emitTri(a,
                    {a.x + nx * std::cos(t0) - ux * r * std::sin(t0), a.y + ny * std::cos(t0) - uy * r * std::sin(t0)},
                    {a.x + nx * std::cos(t1) - ux * r * std::sin(t1), a.y + ny * std::cos(t1) - uy * r * std::sin(t1)});
            emitTri(b,
                    {b.x - nx * std::cos(t0) + ux * r * std::sin(t0), b.y - ny * std::cos(t0) + uy * r * std::sin(t0)},
                    {b.x - nx * std::cos(t1) + ux * r * std::sin(t1), b.y - ny * std::cos(t1) + uy * r * std::sin(t1)});
        }
    }
    rlEnd();
}

void Canvas::drawRect(double x, double y, double w, double h) {
    drawRoundRect(x, y, w, h, 0, 0);
}

void Canvas::drawOval(double x, double y, double w, double h) {
    double hw = strokeW_ / 2.0;
    double rx = w / 2.0;
    double ry = h / 2.0;
    double cx = x + rx;
    double cy = y + ry;
    int n = std::max(16, arcSegments(std::max(rx, ry) + hw, kTau));
    ellipsePath(pathA_, cx, cy, rx + hw, ry + hw, n);
    ellipsePath(pathB_, cx, cy, std::max(0.0, rx - hw), std::max(0.0, ry - hw), n);
    emitRing(pathA_, pathB_);
}

// Outline centred on the shape edge. Rounded corners offset to concentric
// arcs; square corners stay mitred (Java's default JOIN_MITER).
void Canvas::drawRoundRect(double x, double y, double w, double h, double arcW, double arcH) {
    double hw = strokeW_ / 2.0;
    double rx = std::min(std::fabs(arcW) / 2.0, std::fabs(w) / 2.0);
    double ry = std::min(std::fabs(arcH) / 2.0, std::fabs(h) / 2.0);
    bool rounded = rx > 0 && ry > 0;
    int k = rounded ? arcSegments(std::max(rx, ry) + hw, kHalfPi) : 1;

    roundRectPath(pathA_, x - hw, y - hw, w + 2 * hw, h + 2 * hw,
                  rounded ? rx + hw : 0, rounded ? ry + hw : 0, k);
    double iw = w - 2 * hw;
    double ih = h - 2 * hw;
    if (iw <= 0 || ih <= 0) {
        emitFan(pathA_);
        return;
    }
    roundRectPath(pathB_, x + hw, y + hw, iw, ih,
                  rounded ? std::max(0.0, rx - hw) : 0, rounded ? std::max(0.0, ry - hw) : 0, k);
    emitRing(pathA_, pathB_);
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

    std::vector<std::string> candidates;
    candidates.push_back(assetsDir_ + (bold ? "/fonts/bold.ttf" : "/fonts/regular.ttf"));
    for (const char* path : bold ? kBoldFonts : kRegularFonts) {
        candidates.emplace_back(path);
    }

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
