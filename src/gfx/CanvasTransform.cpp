#include "gfx/Canvas.h"
#include <cmath>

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
