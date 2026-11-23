#include "gfx/Canvas.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr double kTau = 6.283185307179586;
constexpr double kHalfPi = 1.5707963267948966;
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
    vertex(p0.x, p0.y, color_);
    vertex(p1.x, p1.y, color_);
    vertex(p2.x, p2.y, color_);
}

void Canvas::emitQuad(Pt p0, Pt p1, Pt p2, Pt p3) {
    emitTri(p0, p1, p2);
    emitTri(p0, p2, p3);
}

void Canvas::emitFan(const std::vector<Pt>& poly) {
    if (poly.size() < 3) {
        return;
    }
    beginTriangles();
    for (size_t i = 1; i + 1 < poly.size(); i++) {
        emitTri(poly[0], poly[i], poly[i + 1]);
    }
    endTriangles();
}

void Canvas::emitRing(const std::vector<Pt>& outer, const std::vector<Pt>& inner) {
    size_t n = std::min(outer.size(), inner.size());
    if (n < 2) {
        return;
    }
    beginTriangles();
    for (size_t i = 0; i < n; i++) {
        size_t j = (i + 1) % n;
        emitQuad(outer[i], outer[j], inner[j], inner[i]);
    }
    endTriangles();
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
    beginTriangles();
    emitQuad({x, y}, {x + w, y}, {x + w, y + h}, {x, y + h});
    endTriangles();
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

    beginTriangles();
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
    endTriangles();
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
