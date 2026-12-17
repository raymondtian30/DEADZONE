#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "core/Lens.h"
#include "core/Rgba.h"

class LensPass;
struct RenderTexture;
namespace platform { class GlCanvasPass; }

// 2D affine transform with java.awt.geom.AffineTransform conventions:
//   x' = a*x + c*y + e
//   y' = b*x + d*y + f
struct Affine {
    double a = 1, b = 0, c = 0, d = 1, e = 0, f = 0;

    // this(m(p)): m is applied first, like Graphics2D concatenation.
    Affine operator*(const Affine& m) const {
        return Affine{a * m.a + c * m.b, b * m.a + d * m.b,
                      a * m.c + c * m.d, b * m.c + d * m.d,
                      a * m.e + c * m.f + e, b * m.e + d * m.f + f};
    }
};

enum class Cap { Butt, Round, Square };

// Immediate-mode 2D drawing API modelled on the subset of java.awt.Graphics2D
// the game used, implemented on the GPU through raylib/rlgl. Geometry is
// tessellated on the CPU in local space, transformed, and submitted as
// triangles, so strokes and shapes scale/rotate exactly like Java2D.
class Canvas {
public:
    Canvas();
    ~Canvas();
    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;

    // Call after the window exists. assetsDir holds the bundled typeface
    // and optional fonts/regular.ttf and fonts/bold.ttf overrides.
    void init(const std::string& assetsDir, float dpiScale);
    void shutdown();

    // Resets transform, colour and stroke. Call once per frame inside
    // BeginDrawing().
    void beginFrame();

    // ---- state ----
    void setColor(RGBA c) { color_ = c; }
    // java.awt.BasicStroke(width) defaults to square caps.
    void setStroke(double width, Cap cap = Cap::Square) {
        strokeW_ = width;
        cap_ = cap;
    }
    void setFont(int size, bool bold);

    const Affine& getTransform() const { return xf_; }
    void setTransform(const Affine& t) { xf_ = t; }
    void translate(double tx, double ty);
    void rotate(double theta);
    void rotate(double theta, double cx, double cy);
    void scale(double sx, double sy);

    // ---- fills ----
    void fillRect(double x, double y, double w, double h);
    void fillOval(double x, double y, double w, double h);
    void fillRoundRect(double x, double y, double w, double h, double arcW, double arcH);
    void fillPolygon(const double* xs, const double* ys, int n);
    // Vertical linear gradient (GradientPaint from (0,y) to (0,y+h)).
    void fillVerticalGradient(double x, double y, double w, double h, RGBA top, RGBA bottom);

    // ---- strokes (use the current stroke width and cap) ----
    void drawLine(double x0, double y0, double x1, double y1);
    void drawRect(double x, double y, double w, double h);
    void drawOval(double x, double y, double w, double h);
    void drawRoundRect(double x, double y, double w, double h, double arcW, double arcH);

    // ---- text (y is the baseline, as in Graphics.drawString) ----
    int stringWidth(const std::string& text);
    void drawString(const std::string& text, double x, double y);

    // ---- images ----
    // Uploads a w*h RGBA8 buffer to a reused streaming texture and draws it
    // at (0,0)-(w,h) under the current transform.
    void drawPixels(const uint32_t* rgba, int w, int h, bool smooth);
    // Draws an rw x rh block of RGBA pixels (alpha respected) at (rx, ry) of
    // a fullW x fullH layer, through the current transform. Used to put
    // nearer scenery back over sprites.
    void drawPixelsRegion(const uint32_t* region, int rx, int ry, int rw, int rh, int fullW, int fullH, bool smooth);
    // Draws an existing GPU texture (an OpenGL id, w x h, rows bottom-up) opaquely at (0,0)-(w,h) under the current
    // transform, with no upload. False where the canvas cannot (the Metal one): use drawPixels instead (#205).
    bool drawGlTexture(unsigned id, int w, int h, bool smooth);
    // Whether drawGlTexture and drawGlTextureMasked work here (an OpenGL canvas).
    bool canDrawGl() const;
    // Draws the (x0, y0, w, h) block of a fullW x fullH GPU texture (rows bottom-up) where mask (w*h bytes, rows
    // top-down, 255 = draw) says so, through the current transform: nearer scenery put back over a sprite with no
    // CPU copy of the picture (#205). False where the canvas cannot.
    bool drawGlTextureMasked(unsigned id, int fullW, int fullH, int x0, int y0, int w, int h, const uint8_t* mask,
                             bool smooth);

    // ---- clipping ----
    // Everything drawn until clearClip() is cut off outside this screen rectangle (no transform applied).
    void setClip(double x, double y, double w, double h);
    void clearClip();
    // The rectangle set by setClip, if one is active (so pixel renderers can skip what would be cut off).
    bool clipRect(int& x, int& y, int& w, int& h) const {
        x = clipX_;
        y = clipY_;
        w = clipW_;
        h = clipH_;
        return clipOn_;
    }

    // ---- lens (gfx/LensPass.h) ----
    // Everything drawn until endLens() is seen through the lens: it goes to an offscreen picture, and endLens() puts
    // that on the screen through the lens shader. false: the lens is unavailable; draw on, nothing is redirected.
    // An outer render target for the frame, or nullptr when drawing directly to the window.
    void setFrameTarget(const RenderTexture* target) { frameTarget_ = target; }
    bool beginLens();
    void endLens(const lens::Params& p);

    // ---- per-vertex coloured triangles (current transform applies) ----
    void beginTriangles();
    void vertex(double x, double y, RGBA c);
    void endTriangles();

private:
    const RenderTexture* frameTarget_ = nullptr;
    struct Pt {
        double x, y;
    };
#ifdef DEADZONE_METAL_CANVAS
    friend class MetalCanvasPass;
    friend class platform::GlCanvasPass;   // F06b: the same state on GL (GlCanvas.mm)
    void texturedQuad(void* handle, double x, double y, double w, double h,
                      float u0, float v0, float u1, float v1, RGBA tint, bool smooth);
    struct MetalState;
    std::unique_ptr<MetalState> metal_;
#endif
    struct FontSlot;

    FontSlot& currentFont();
    double transformScale() const;
    int arcSegments(double radius, double sweep) const;

    void emitFan(const std::vector<Pt>& poly);
    void emitRing(const std::vector<Pt>& outer, const std::vector<Pt>& inner);
    void emitTri(Pt p0, Pt p1, Pt p2);
    void emitQuad(Pt p0, Pt p1, Pt p2, Pt p3);
    void ellipsePath(std::vector<Pt>& out, double cx, double cy, double rx, double ry, int n) const;
    void roundRectPath(std::vector<Pt>& out, double x, double y, double w, double h,
                       double rx, double ry, int k) const;

    Affine xf_;
    bool clipOn_ = false;
    int clipX_ = 0, clipY_ = 0, clipW_ = 0, clipH_ = 0;
    RGBA color_{255, 255, 255};
    double strokeW_ = 1;
    Cap cap_ = Cap::Square;
    int fontKey_ = 0;
    float dpiScale_ = 1;
    std::string assetsDir_;

    std::vector<Pt> pathA_, pathB_;
#ifndef DEADZONE_METAL_CANVAS
    std::map<int, std::unique_ptr<FontSlot>> fonts_;

    struct ScreenTexture;
    std::unique_ptr<ScreenTexture> screen_;
    // Sprite regions go through a ring of textures: rewriting the one texture the GPU has yet to draw from made
    // the driver wait for it on every soldier, gun and restored patch of scenery.
    static constexpr int kOverlayRing = 16;
    std::unique_ptr<ScreenTexture> overlays_[kOverlayRing];
    int overlayNext_ = 0;
    std::unique_ptr<ScreenTexture> masks_[kOverlayRing];   // drawGlTextureMasked's masks, in a ring for the same reason
    int maskNext_ = 0;
    struct MaskShader;
    std::unique_ptr<MaskShader> maskShader_;
    std::unique_ptr<LensPass> lens_;
#endif
};
