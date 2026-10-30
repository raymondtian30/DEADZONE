#pragma once

#include <vector>

#include "core/Rgba.h"

// A tiny software 3D layer for first-person weapon models: convex polygons
// built from boxes, prisms and cylinders, transformed, culled, lit and
// projected with perspective, then painted back to front through whatever
// 2D surface the caller has. No GPU or window needed, so the same code is
// used by the game and by the offline model viewer.
//
// View space: x right, y up, z forward (into the screen). Units: metres.

namespace m3 {

struct V3 {
    double x = 0, y = 0, z = 0;
};

inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
inline double dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 cross(V3 a, V3 b);
V3 normalized(V3 v);
double length(V3 v);

struct Mat3 {
    double m[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    V3 mul(V3 v) const;
    Mat3 operator*(const Mat3& o) const;
    static Mat3 rotX(double a);
    static Mat3 rotY(double a);
    static Mat3 rotZ(double a);
};

// Rotate about the model origin, then translate.
struct Xform {
    Mat3 r;
    V3 t;
    V3 apply(V3 p) const { return r.mul(p) + t; }
};

struct Poly3 {
    int n = 0;
    V3 p[6];
    V3 normal;          // outward, in model space
    RGBA color;
    int layer = 0;      // drawn after lower layers regardless of depth
    bool twoSided = false;
    bool emissive = false;   // ignores lighting (lenses, glowing dots)
};

class Model {
public:
    std::vector<Poly3> polys;

    // Axis-aligned box.
    void box(V3 mn, V3 mx, RGBA c, int layer = 0);
    // Box with a centre, half sizes and a rotation about its own centre.
    void boxRot(V3 center, V3 half, const Mat3& rot, RGBA c, int layer = 0);
    // Cylinder / frustum between two points (n sides, end caps included).
    void cylinder(V3 a, V3 b, double ra, double rb, int n, RGBA c, int layer = 0, bool caps = true);
    // One flat face, optionally lit from both sides.
    void quad(V3 a, V3 b, V3 c, V3 d, RGBA col, int layer = 0, bool twoSided = false, bool emissive = false);
    void append(const Model& other);
};

struct Camera {
    double f = 800;           // focal length in pixels
    double cx = 600, cy = 400;
    double nearZ = 0.04;
};

struct Poly2 {
    int n = 0;
    double x[8], y[8];
    RGBA color;
    double depth = 0;
    int layer = 0;
};

struct Light {
    V3 dir{-0.35, 0.8, -0.45};   // towards the light, view space
    double ambient = 0.62;
    double brightness = 1.0;     // overall scene light (night, rain ...)
};

// Transform, cull, light and project. Output is sorted back to front.
void render(const Model& m, const Xform& model, const Camera& cam, const Light& light, std::vector<Poly2>& out);

V3 project(V3 viewPoint, const Camera& cam, bool* visible = nullptr);

} // namespace m3
