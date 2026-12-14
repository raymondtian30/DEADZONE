#pragma once

#include <cmath>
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
// Inline: the software rasteriser calls these for every sample it lights.
inline double length(V3 v) { return std::sqrt(dot(v, v)); }
inline V3 normalized(V3 v) {
    double l = length(v);
    return l < 1e-12 ? V3{0, 0, 0} : v * (1.0 / l);
}

struct Mat3 {
    double m[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    V3 mul(V3 v) const;
    Mat3 operator*(const Mat3& o) const;
    static Mat3 rotX(double a);
    static Mat3 rotY(double a);
    static Mat3 rotZ(double a);
    static Mat3 scale(double sx, double sy, double sz);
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
    // Only the depth-buffered rasteriser (Raster3D) reads these.
    bool smooth = false;     // vn holds per-corner normals: curved parts are shaded smoothly
    V3 vn[6];
    V3 uv[6];                // where each corner was when the part was made: the pattern sticks to the part
    int pattern = 0;         // 0 plain, 1 camouflage blotches in color2 / color3 over color
    RGBA color2, color3;
    float gloss = 0;         // 0 matte .. 1 polished: specular highlight strength (per-pixel lighting only)
    // Surface texture drawn per pixel from uv (per-pixel lighting only): 0 none, 1 brushed metal, 2 stippled polymer,
    // 3 wood grain, 4 anodised aluminium.
    uint8_t surface = 0;
};

class Model {
public:
    std::vector<Poly3> polys;
    // Stamped on every polygon added while set (camouflage on clothing).
    int pattern = 0;
    RGBA patternA, patternB;
    int detail = 1;   // multiplies the sides of every cylinder and ellipsoid made (close-ups)
    // Stamped on every polygon added while set: how shiny it is (see Poly3::gloss).
    float gloss = 0;
    // Edge chamfer (model units) for box() and boxRot(): when above zero, boxes get bevelled, smoothly shaded edges
    // instead of sharp ones, so machined parts catch the light along their edges. Clamped to a third of the box's
    // smallest side.
    double bevel = 0;

    // Axis-aligned box.
    void box(V3 mn, V3 mx, RGBA c, int layer = 0);
    // Box with chamfered edges and corners (b: chamfer size), edge normals blended so the bevel shades round.
    void bevelBox(V3 mn, V3 mx, double b, RGBA c, int layer = 0);
    // Box with a centre, half sizes and a rotation about its own centre.
    void boxRot(V3 center, V3 half, const Mat3& rot, RGBA c, int layer = 0);
    // Cylinder / frustum between two points (n sides, end caps included).
    void cylinder(V3 a, V3 b, double ra, double rb, int n, RGBA c, int layer = 0, bool caps = true);
    // Ellipsoid (or a band of it between two latitudes, in radians from the equator), smoothly shaded.
    void ellipsoid(V3 c, V3 r, int nLon, int nLat, RGBA col, double lat0 = -1.5707963267948966,
                   double lat1 = 1.5707963267948966, int layer = 0);
    // A slab: the outline pts (y, z) in the side plane, any simple polygon (concave is fine), extruded from x0 to
    // x1. Side walls follow the outline (smooth across gentle bends, sharp at corners); the faces are triangulated.
    void prism(const std::vector<std::pair<double, double>>& pts, double x0, double x1, RGBA c, int layer = 0);
    // One flat face, optionally lit from both sides.
    void quad(V3 a, V3 b, V3 c, V3 d, RGBA col, int layer = 0, bool twoSided = false, bool emissive = false);
    // One smoothly shaded face of 3 to 6 corners with a normal per corner (for meshes built point by point), the
    // corners counter-clockwise seen from outside like the box faces.
    void face(int n, const V3* p, const V3* vn, RGBA col, int layer = 0);
    void append(const Model& other);
    // Appends other moved by r then t (normals turned too; the pattern coordinates stay with the part).
    void appendXf(const Model& other, const Mat3& r, V3 t);

private:
    void add(Poly3 p);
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
    double key[3] = {1, 1, 1};     // key-light colour (sun, lamp), multiplies the diffuse and highlight terms
    double ambCol[3] = {1, 1, 1};  // ambient/sky colour, multiplies the ambient and sky-from-above terms
    double flash = 0;            // 0..1: every surface mixed towards white (a hit)
    // Raster3D only: light every pixel from its interpolated normal, with Blinn specular from Poly3::gloss and a
    // soft sky reflection (used for the first-person gun, which fills a lot of the screen).
    bool perPixel = false;
};

// Transform, cull, light and project. Output is sorted back to front.
void render(const Model& m, const Xform& model, const Camera& cam, const Light& light, std::vector<Poly2>& out);

V3 project(V3 viewPoint, const Camera& cam, bool* visible = nullptr);

// Two lights that shade alike to within a fraction of one 8-bit colour step (#545).
bool lightsMatch(const Light& a, const Light& b);

} // namespace m3
