#pragma once

#include <cstdint>
#include <array>
#include <memory>
#include <string>
#include <vector>

// The world drawn as real 3D geometry on the GPU: textured, lit by the sun with cast shadows, lamps and a
// flashlight, under a sky with clouds and fog. The game describes the level as meshes (no raylib here); the
// renderer draws a frame into an off-screen buffer and hands back its colour and depth, so sprites, soldiers
// and effects drawn afterwards are hidden by nearer scenery exactly as before.
//
// World space: x and y are the map plane (the map's units), z is up (a wall is cfg::WALL_WORLD_HEIGHT tall).

namespace cover { struct Placement; }

namespace w3d {

// Surface materials: each is a tileable texture with a bump map, tinted by the vertex colour.
enum Mat : uint8_t {
    kPlastic, kStuds, kBrick, kConcrete, kPlanks, kGrass, kAsphalt, kDiamond, kCorrugated, kFabric, kTiles,
    kCarpet, kGravel, kLeaves, kCeiling, kGlass, kPavers, kWater, kRubber, kPlaster,
    kFoliage,   // leaf cards: a cluster of leaves cut out by the texture's alpha (MeshData::card)
    kBark,      // tree trunks and branches
    kRockSoil,  // scanned rocky outdoor ground
    kCarPaint,  // a car's painted panels: smooth glossy lacquer (#239; flat plastic read as a toy beside the scans)
    kMatCount,
    kParticle = 60, // Smoke and dust share effect ordering but receive world fog.
    kVeil = 61,    // F02f: mist banks and lamp dust (Game::addAtmosphere) in the OGRE dynamic mesh: legacy's veil pass.
    kEffect = 63   // Transient scene geometry, outside the world texture table.
};

enum class PaintSurface : uint32_t { None, Floor, UpperBuilding };

struct Vert {
    float x, y, z;
    float nx, ny, nz;
    uint8_t r, g, b, a;
    float mat;       // Mat
    float glow;      // 0..1: lights itself (lamp heads, light panels)
    float u = 0, v = 0, modelTex = -1; // scanned model UV and texture layer; -1 uses the world material
    PaintSurface paintSurface = PaintSurface::None;
};

struct MeshData {
    std::vector<Vert> v;
    std::vector<uint32_t> idx;
    void clear() { v.clear(); idx.clear(); }
    // Axis-aligned box from (x0, y0, z0) to (x1, y1, z1). skipBottom leaves out the face resting on the floor.
    void box(float x0, float y0, float z0, float x1, float y1, float z1, uint32_t rgb, Mat m, float glow = 0,
             bool skipBottom = true);
    // A faceted rock mass inside a rectangular collision footprint. Its uneven sides and crown avoid box silhouettes.
    void rock(float x0, float y0, float z0, float x1, float y1, float z1, uint32_t rgb, Mat m, uint32_t seed,
              bool flatTop = false);
    // Upright cylinder (n sides) with a top cap.
    void cylinder(float cx, float cy, float z0, float z1, float r, int n, uint32_t rgb, Mat m, float glow = 0);
    // A smooth ground surface over x0..x1, y0..y1: (nx + 1) x (ny + 1) heights z (row by row from y0), shaded with
    // per-corner normals from the slope (a hill, #188).
    void heightfield(float x0, float y0, float x1, float y1, int nx, int ny, const float* z, uint32_t rgb, Mat m);
    // Ellipsoid (smooth normals), radii rx, ry, rz, `seg` slices round and `rings` from pole to pole.
    void ellipsoid(float cx, float cy, float cz, float rx, float ry, float rz, int seg, int rings, uint32_t rgb, Mat m,
                   float glow = 0);
    // A leaf card: a flat quad centred at c spanning c +- u +- v, seen from both sides, textured with a cluster of
    // leaves whose outline the texture's alpha cuts out (kFoliage). The card's own texture coordinates ride in the
    // vertex's glow (u) and alpha (v): foliage neither glows nor blends.
    void card(const float* c, const float* u, const float* v, uint32_t rgb);
    // A round limb (branch or trunk segment) from p0 (radius r0) to p1 (radius r1), any direction, no end caps.
    void limb(const float* p0, const float* p1, float r0, float r1, int n, uint32_t rgb, Mat m);
    // Upright cone frustum: radius r0 at z0 and r1 at z1 (smooth sides, a cap at each end that has a radius).
    void frustum(float cx, float cy, float z0, float z1, float r0, float r1, int n, uint32_t rgb, Mat m, float glow = 0);
    // A flat, see-through disc facing up (mist): `alpha` over its inner part, fading to nothing at the rim, which
    // wobbles in and out by up to `wobble` of the radius (phase moves it). Drawn in the veil pass.
    void veilDisc(float cx, float cy, float z, float r, int n, uint32_t rgb, uint8_t alpha, float wobble = 0,
                  float phase = 0);
    // A soft round dot (a dust mote) centred at c in the plane of `right` and `up` (unit vectors), radius r: `alpha`
    // at the middle fading to nothing at the rim. Drawn in the veil pass.
    void veilSpeck(const float* c, const float* right, const float* up, float r, uint32_t rgb, uint8_t alpha);
    // Cylinder lying along x or y (wheels).
    void wheel(float cx, float cy, float cz, float r, float halfWidth, bool alongX, int n, uint32_t rgb, Mat m, int exposedSide = 0);
    // One flat quad, corners in order, with its normal.
    void quad(const float* p0, const float* p1, const float* p2, const float* p3, const float* n, uint32_t rgb, Mat m,
              float glow = 0, uint8_t alpha = 255);
};

constexpr int kMaxLights = 32;  // nearest room/street lamps in a world view

struct PointLight {
    float x, y, z, radius;
    float r, g, b;   // colour times strength
    float floorZ = 0;   // base of the storey containing this light
};

constexpr int kBindBones = 15; // MHSK v1
constexpr int kSoldierBones = kBindBones + 4; // two finger joints per hand
struct SkinStyle {
    int helmet = 0, face = 0, pack = 0, nvg = 0;
    bool down = false;
    int key() const { return (((helmet * 5 + face) * 4 + pack) * 3 + nvg) * 2 + down; }
};
struct SkinAppearance {
    std::array<float, 18> colors;
    SkinStyle style;
    bool operator==(const SkinAppearance& other) const {
        return colors == other.colors && style.key() == other.style.key();
    }
};
struct SkinActor {
    SkinStyle style;
    float x = 0, y = 0, z = 0, facing = 0, height = 1;
    std::array<float, kSoldierBones * 16> bones{}; // column-major bind-to-pose transforms
    std::array<float, 18> colors{}; // uniform, pants, vest, helmet, gear, skin (RGB, 0..1)
    float alpha = 1;                 // C09b: < 1 while a body fades out over its last seconds (bal::bodyFade)
};

struct View {
    int w = 1200, h = 800;           // output size (pixels)
    double ex = 0, ey = 0, ez = 0;   // the eye
    double yaw = 0;                  // view direction in the map plane
    double pitch = 0;                // real tilt of the camera (radians, + up); use with cy at the middle of the screen
    double roll = 0, rollZoom = 1;   // clockwise picture rotation and its corner-covering magnification
    double focal = 800;              // pixels
    double cx = 600, cy = 400;       // where the view axis meets the screen (with pitch 0 a shifted cy slides the view instead)
    double nearZ = 2, farZ = 9000;

    float sunDir[3] = {0.4f, 0.3f, 0.85f};   // towards the sun (or moon)
    float sunCol[3] = {1, 0.95f, 0.85f};
    float sunShadow = 1;                      // 0 no cast shadows .. 1 hard
    float exposure = 1;                       // scales the linear light before the tone curve (core/ToneMap.h)
    float ambOut[3] = {0.55f, 0.6f, 0.7f};    // sky light out of doors
    float ambIn[3] = {0.8f, 0.8f, 0.8f};      // room light inside
    float skyTop[3] = {0.38f, 0.54f, 0.78f};
    float skyHorizon[3] = {0.77f, 0.82f, 0.89f};
    float fog[3] = {0.59f, 0.65f, 0.71f};
    float fogPerUnit = 0.00015f;              // fog fraction per unit of distance
    float fogMax = 0.75f;
    float storey = 0;                         // height of one storey (where the other floor's floor sits)
    bool stars = false;
    bool sunDisc = true;
    bool wet = false;
    float rain = 0;                           // 0..1 how hard it is raining now (ripples on wet ground)
    float rainSheet = 0;                      // 0..1 rain seen falling in the air (0 under a roof)
    float fogGlow = 0;                        // 0..1 how much street lamps glow in the air (haze: rain, storm, fog)
    float clouds = 0.5f;                      // 0 clear .. 1 overcast
    float time = 0;
    float flashlight = 0;                     // 0 off, otherwise the torch's strength
    std::vector<PointLight> lights;
    float mapW = 4800, mapH = 3600;
};

// A scanned model placed in the world (W10): the .mdl file (its LOD already chosen) fitted into a box, as
// worldmodel::append would bake it. A renderer that instances models takes these instead of baked triangles.
struct ModelPlacement {
    std::string file;
    float x0, y0, z0, x1, y1, z1;
    bool solidOnly;   // the model's cut-out parts left out
    int turns = 0;    // quarter turns around game Z before fitting to the box
};

// The meshes a world renderer is given. The Metal build's OGRE world takes only these; the legacy GPU renderer
// below also draws and reads back frames.
class WorldMeshSink {
public:
    virtual ~WorldMeshSink() = default;
    virtual void setStatic(const MeshData& m) = 0;    // the level: rebuilt only when it changes
    virtual void setDynamic(const MeshData& m) = 0;   // things that move (doors), every frame
    // W10: a sink that instances scanned models gets them as placements (setModels, sent with each static mesh,
    // which then leaves them out); otherwise their triangles are baked into the static mesh.
    virtual bool wantsWorldSprites() const { return false; }
    virtual bool wantsUpperPaint() const { return wantsWorldSprites(); }
    virtual bool wantsGroundCover() const { return false; }
    virtual void setGroundCover(const std::vector<cover::Placement>&) {}
    virtual bool wantsModelInstances() const { return false; }
    virtual void setModels(const std::vector<ModelPlacement>&) {}
    // Floor paint (road lines, carpets, blood): one RGBA texel per cell, alpha = coverage. cell = map units.
    virtual void setPaint(const uint32_t*, int, int, float, int = 2) {} // stacked floor grids
    // Per map cell: r = indoors (255) or out of doors (0), g = how lit (255 full; less where lights are out).
    virtual void setZones(const uint32_t*, int, int, float) {}   // stacked the same way: this floor, then the other
    // C03: a sink that GPU-skins soldiers gets their bone palettes and colours (setSoldiers, every frame); their rifles
    // come in the dynamic mesh. Otherwise nothing draws them in the world mesh.
    virtual bool wantsSoldiers() const { return false; }
    virtual void setSoldiers(const std::vector<SkinActor>&) {}
    // C10b: the looks (SkinActor::colors) the level's soldiers can wear, handed over when it loads, flash variants
    // included, so a sink that keeps a GPU body per look builds them then and not in the first fight.
    virtual void prewarmSoldiers(const std::vector<std::array<float, 18>>&) {}
    virtual void prewarmAppearances(const std::vector<SkinAppearance>& looks) {
        std::vector<std::array<float,18>> colors;
        for (const auto& look : looks) colors.push_back(look.colors);
        prewarmSoldiers(colors);
    }
    // C08e: a sink that draws the helicopter as geometry (wantsWorldSprites) gets it here, every frame, apart from the
    // dynamic mesh.
    virtual void setVehicles(const MeshData&) {}
};

class WorldRenderer : public WorldMeshSink {
public:
    // False when there is no GPU context (headless) or the shaders did not build; the caller then falls back.
    virtual bool ready() = 0;
    virtual bool skinReady() = 0;

    virtual void setSoldiers(const std::vector<SkinActor>& actors) = 0;
    virtual void setVeil(const MeshData& m) = 0;
    virtual void setSupersample(int ss) = 0;  // 2 doubles each dimension before downsampling.

    // Draws a frame. rgbaOut gets view.w * view.h RGBA8 pixels (0xAABBGGRR, top row first); depthOut the distance
    // along the view axis of each pixel (1e9 for sky).
    // groundOut (optional) gets the depth of the pixels depthOut leaves at 1e9 because they show the ground (and 1e9
    // for everything else), so something drawn on another floor can still be hidden by this floor.
    // submit() queues the frame and its read-back and returns at once, so the CPU can work
    // while the GPU draws; finish() waits for the pixels and fills the buffers (false: nothing was submitted).
    virtual void submit(const View& view) = 0;
    virtual bool finish(uint32_t* rgbaOut, float* depthOut, float* groundOut = nullptr) = 0;
    // The last finished frame's colour as an OpenGL texture (rows bottom-up, alpha marks ground), valid until the
    // next submit; 0 when there is none. Drawing it saves uploading rgbaOut again (#205).
    virtual unsigned colorTexture() const { return 0; }
};

std::unique_ptr<WorldRenderer> makeWorldRenderer(const std::string& assetsDir);

} // namespace w3d
