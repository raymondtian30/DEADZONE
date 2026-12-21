#include <algorithm>
#include <cmath>
#include <cstdint>

#include "game/Game.h"
#include "game/WorldMeshParts.h"
#include "gfx/WorldModel.h"
#include "world/Materials.h"

using namespace cfg;
using namespace worldmesh;

// The level's walls and props as 3D geometry, two of buildWorldMesh's passes: appendWorldWall (building shells and
// facades, and every prop by its material: cars, crates, desks, hedges, trees, racks...) and appendWorldOpenings
// (the windows painted on distant upper facades, and the wall, casing and gutter over each doorway).

namespace {

// The paint on the room side of an outside wall (its plaster skin), by the wall's look: off-white, grey, cream, sage.
uint32_t roomPaint(uint8_t tint) {
    static const uint32_t kPaints[] = {0xebe6dc, 0xe4e6e2, 0xece3d2, 0xe2e6dc};
    return kPaints[(tint & kTintLook) % 4];
}
constexpr float kDoorCasingW = 3.0f, kDoorCasingProud = 1.0f;   // a door casing's width and how far it stands proud

uint32_t pickColour(const uint32_t* colours, int n, uint32_t h) { return colours[h % static_cast<uint32_t>(n)]; }

// A cluster of leaf cards round c (radius rad): `cards` cards of about `size` half-width, each turned its own way,
// so from any side the crown shows a ragged, see-through mass of leaves instead of a smooth blob.
// Leaves stay within maxR of the trunk (tx, ty) across and above minZ, so the crown neither hangs at eye height
// (the sight and shooting checks know only the trunk) nor reaches through a building's wall.
void leafCluster(w3d::MeshData& m, float cx, float cy, float cz, float rad, float size, int cards, uint32_t seed,
                 uint32_t leaf, float tx, float ty, float maxR, float minZ) {
    for (int k = 0; k < cards; k++) {
        const uint32_t h = hash2(static_cast<int>(seed) + k * 7, 313);
        auto f = [h](int sh) { return ((h >> sh) & 255) / 255.0f; };
        // A random point in the cluster, a random facing.
        const float a = f(0) * 6.2831853f, b = std::acos(1 - 2 * f(8)), rr = rad * (0.35f + 0.65f * f(16));
        float c[3] = {cx + std::cos(a) * std::sin(b) * rr, cy + std::sin(a) * std::sin(b) * rr,
                      cz + std::cos(b) * rr * 0.75f};
        const float ya = f(24) * 6.2831853f, tilt = (f(4) - 0.5f) * 1.6f;
        const float s = size * (0.75f + 0.5f * f(12));
        float* cc = c;
        const float ox = cc[0] - tx, oy = cc[1] - ty, od = std::sqrt(ox * ox + oy * oy), lim = std::max(0.0f, maxR - s);
        if (od > lim && od > 1e-3f) {
            cc[0] = tx + ox / od * lim;
            cc[1] = ty + oy / od * lim;
        }
        cc[2] = std::max(cc[2], minZ + s);
        const float u[3] = {std::cos(ya) * s, std::sin(ya) * s, 0};
        const float v[3] = {-std::sin(ya) * std::sin(tilt) * s, std::cos(ya) * std::sin(tilt) * s, std::cos(tilt) * s};
        const uint32_t shade = ((h >> 20) & 1) ? leaf : (leaf & 0xfefefe) + 0x080a04;
        // Keep internal twigs short and tucked deep inside the leaf cluster so bare sticks never poke through.
        const float origin[3] = {cx, cy, cz};
        const float dx = c[0] - cx, dy = c[1] - cy, dz = c[2] - cz;
        if (std::hypot(dx, dy, dz) > s * 0.45f) {
            const float end[3] = {cx + dx * 0.55f, cy + dy * 0.55f, cz + dz * 0.55f};
            m.limb(origin, end, std::max(0.8f, s * 0.032f), std::max(0.5f, s * 0.016f), 4, 0x625344, w3d::kBark);
        }
        m.card(c, u, v, shade);
    }
}

// A parked six-wheel field truck: tall cab, open slatted cargo bed, separate axles and deep tyres.
void truckBody(w3d::MeshData& m, float len, float wid, float top) {
    using namespace w3d;
    const float L = len * 0.5f, W = wid * 0.5f;
    const float wheelR = std::min(top * 0.19f, W * 0.38f);
    const float cab0 = L * 0.20f, cab1 = L * 0.86f;
    const uint32_t olive = 0x928368, dark = 0x45473e, trim = 0x615f50;
    m.box(-L + 4, -W * 0.65f, wheelR * 1.25f, L - 3, W * 0.65f, wheelR * 1.55f, dark, kPlastic);
    m.box(-L + 5, -W * 0.82f, top * 0.39f, cab0 + 4, W * 0.82f, top * 0.48f, trim, kCorrugated);
    for (float side : {-1.0f, 1.0f}) {
        const float y = side * W;
        // Open slatted bed: daylight between the boards gives the truck its cargo silhouette.
        for (int rail = 0; rail < 3; ++rail) {
            const float z = top * (0.49f + 0.10f * rail);
            m.box(-L + 5, y - 3.0f, z, cab0 + 4, y + 3.0f, z + top * 0.065f,
                  rail & 1 ? olive : trim, kCorrugated);
        }
        m.box(-L + 5, y - 5.0f, top * 0.75f, cab0 + 4, y + 5.0f, top * 0.79f, trim, kPlastic);
        for (float x = -L + 13; x < cab0; x += 48) {
            m.box(x, y - 5, top * 0.43f, x + 5, y + 5, top * 0.79f, dark, kPlastic);
        }
        m.box(cab0 + 9, y * 0.84f - 1, top * 0.29f, cab1 - 5, y * 0.84f + 1,
              top * 0.78f, olive, kPlastic);
        m.box(cab0 + 14, y * 0.84f - 2, top * 0.52f, cab1 - 10, y * 0.84f + 2,
              top * 0.76f, 0x596a70, kGlass);
        m.box(cab0 + 15, y * 0.84f - 3, top * 0.49f, cab1 - 8, y * 0.84f + 3,
              top * 0.52f, olive, kPlastic);
        m.box(cab0 + 18, y - 6, top * 0.44f, cab0 + 30, y + 6, top * 0.47f,
              0x9a9881, kPlastic); // door handle
        m.box(cab1 - 19, y - 10, top * 0.53f, cab1 - 15, y + 10, top * 0.60f,
              dark, kPlastic); // mirror
    }
    m.box(cab0, -W * 0.84f, wheelR * 1.25f, cab1, W * 0.84f, top * 0.53f, olive, kCorrugated);
    m.box(cab0, -W * 0.84f, top * 0.77f, cab1, W * 0.84f, top * 0.88f, olive, kCorrugated);
    m.box(cab1 - 3, -W * 0.66f, top * 0.53f, cab1 + 2, W * 0.66f, top * 0.77f,
          0x596a70, kGlass); // windscreen
    m.box(cab1, -W * 0.54f, top * 0.31f, L - 2, W * 0.54f, top * 0.51f, olive, kCorrugated); // bonnet
    m.box(L - 3, -W * 0.48f, top * 0.27f, L + 2, W * 0.48f, top * 0.44f, dark, kDiamond);
    m.box(L - 5, -W, top * 0.20f, L + 4, W, top * 0.27f, 0x515149, kPlastic);
    for (float side : {-1.0f, 1.0f}) {
        const float y = side * W * 0.72f;
        m.box(L - 2, y - 9, top * 0.42f, L + 2, y + 9, top * 0.48f,
              0xd5caa2, kGlass, 0.2f);
        for (float x : {-L * 0.72f, -L * 0.30f, L * 0.64f}) {
            m.wheel(x, side * (W * 0.85f), wheelR, wheelR, 9, true, 18, 0x171919, kRubber);
            m.wheel(x, side * (W * 0.85f + 8), wheelR, wheelR * 0.42f, 1.5f,
                    true, 12, 0x77766a, kPlastic);
        }
    }
}

} // namespace

void Game::wallLook(size_t i, w3d::Mat& mat, uint32_t& rgb) const {
    using namespace w3d;
    static const uint32_t kBricks[] = {0xa4513b, 0x8f4733, 0xb26a4c, 0x9a5e46};
    static const uint32_t kConcretes[] = {0xb9b6ad, 0xaaa69b, 0xc4bdad};
    static const uint32_t kPlasters[] = {0xe6e0d2, 0xd8dee2, 0xe6d8c2, 0xdfe6d6};
    const IRect& r = walls[i];
    const uint32_t h = hash2(static_cast<int>(i), r.x + r.y * 7);
    mat = wallMat[i] == WallMat::Brick ? kBrick : wallMat[i] == WallMat::Plaster ? kPlaster : kConcrete;
    rgb = wallMat[i] == WallMat::Brick ? pickColour(kBricks, 4, h)
        : wallMat[i] == WallMat::Plaster ? pickColour(kPlasters, 4, h) : pickColour(kConcretes, 3, h);
    // A building's outer shell carries its look: one colour of its material for the whole building, so it
    // reads as one building and differs from the one next door (pieces without a look keep a shade by hash).
    const int look = wallTint[i] & kTintLook;
    if (look && !(wallTint[i] & kTintStep)
        && (wallMat[i] == WallMat::Brick || wallMat[i] == WallMat::Plaster || wallMat[i] == WallMat::Concrete)) {
        // red, dark red, orange, buff, grey, brown, whitewashed
        static const uint32_t kBrickLooks[7] = {0xa4513b, 0x7e3d2e, 0xb8704e, 0xc9a36a, 0x8d8780, 0x7a5240, 0xd6cfc2};
        // light, mid, warm, green-grey, blue-grey, dark, pale
        static const uint32_t kConcreteLooks[7] = {0xbdb9af, 0xa29e94, 0xc6b9a2, 0x9fa898, 0x98a3ad, 0x85827c, 0xd2cec4};
        // cream, pale blue, sand, pale green, terracotta, ochre, white
        static const uint32_t kPlasterLooks[7] = {0xe6e0d2, 0xcfdbe3, 0xe3d2b4, 0xd3e0cc, 0xd9a58a, 0xe2c078, 0xf0eee8};
        rgb = (wallMat[i] == WallMat::Brick ? kBrickLooks : wallMat[i] == WallMat::Plaster ? kPlasterLooks : kConcreteLooks)[look - 1];
    }
    if (wallTint[i] & kTintStep) {
        mat = kConcrete;
        // Alternate treads a shade apart, so a flight reads as steps even from straight above.
        rgb = ((r.x + r.y) / std::max(1, std::min(r.width, r.height)) & 1) ? 0xb6b2a8 : 0x96928a;
    }
}

struct Game::WallMeshBuilder {
    const Game& game;
    w3d::MeshData& m;
    size_t i;
    int hiddenUpper;
    const IRect& r = game.walls[i];
    float hgt = game.wallHeight[i];
    uint8_t tint = game.wallTint[i];
    float x0 = static_cast<float>(r.x), y0 = static_cast<float>(r.y);
    float x1 = static_cast<float>(r.x + r.width), y1 = static_cast<float>(r.y + r.height);
    float cxw = (x0 + x1) * 0.5f, cyw = (y0 + y1) * 0.5f;
    bool alongX = r.width >= r.height;
    float A0 = alongX ? x0 : y0, A1 = alongX ? x1 : y1;
    int idx = static_cast<int>(i);
    bool full = hgt > 0.99f;
    bool upperReal = (tint & kTintStorey) && (game.upperDrawnOver(cxw, cyw) ||
                     (hiddenUpper >= 0 && game.levels[hiddenUpper].footprint.contains(r.x + r.width / 2, r.y + r.height / 2)));
    bool storey = full && (tint & kTintStorey) && !upperReal &&
                  !(game.otherDz > 0 && game.otherLevel > 0 && game.levels[game.otherLevel].kind == 1 &&
                    game.levels[game.otherLevel].footprint.contains(r.x + r.width / 2, r.y + r.height / 2));
    float top = storey ? 2 * kH : hgt * kH;

    bool scanned(const char* name, float x0, float y0, float z0, float x1, float y1, float z1, bool solidOnly = false, int turns = 0) const {
        using namespace w3d;
        const float dx = (x0 + x1) * 0.5f - static_cast<float>(game.player.x);
        const float dy = (y0 + y1) * 0.5f - static_cast<float>(game.player.y);
        const float distance2 = dx * dx + dy * dy;
        if (!worldmodel::recordingPlacements() && distance2 > 1000.0f * 1000.0f) return false; // distant silhouettes use the cheaper built-in mesh
        const bool lod = !worldmodel::recordingPlacements() && distance2 > 350.0f * 350.0f;
        return worldmodel::append(m, game.assetsDir + "/models/world/" + name + ".mdl", x0, y0, z0, x1, y1, z1, lod,
                                  solidOnly, turns);
    }

    void seg(float a0, float a1, float z0, float z1, uint32_t rgb, w3d::Mat mat, float grow = 0, float glow = 0) const {
        using namespace w3d;
        if (alongX) {
            m.box(a0, y0 - grow, z0, a1, y1 + grow, z1, rgb, mat, glow);
        } else {
            m.box(x0 - grow, a0, z0, x1 + grow, a1, z1, rgb, mat, glow);
        }
    }

    // An outside wall's face toward the rooms (outFace: the side outdoorFace says is open air): a box on that face
    // only, from a tenth of a unit inside the wall to `depth` proud of it.
    static constexpr float kSkin = 0.3f;
    void innerFace(int outFace, float a0, float a1, float z0, float z1, uint32_t rgb, w3d::Mat mat, float depth) const {
        const float c0 = alongX ? y0 : x0, c1 = alongX ? y1 : x1;
        const float lo = outFace > 0 ? c0 - depth : c1 - 0.1f, hi = outFace > 0 ? c0 + 0.1f : c1 + depth;
        if (alongX) {
            m.box(a0, lo, z0, a1, hi, z1, rgb, mat);
        } else {
            m.box(lo, a0, z0, hi, a1, z1, rgb, mat);
        }
    }

    // The indoor skin of an outside wall, up to the ceiling and cut round the windows: painted plaster in a room
    // (returns 1), or the wall's own material a shade darker in a warehouse hall (returns 2).
    int appendInnerSkin(int outFace, uint32_t rgb, w3d::Mat mat) const {
        using namespace w3d;
        const float across = outFace > 0 ? (alongX ? y0 : x0) - 24 : (alongX ? y1 : x1) + 24;
        const float mid = (A0 + A1) * 0.5f;
        const bool hall = game.zoneAt(alongX ? mid : across, alongX ? across : mid) == ZoneType::Warehouse;
        const uint32_t c = hall ? shade32(rgb, 0.8f) : roomPaint(tint);
        const Mat mt = hall ? mat : kPlaster;
        const float zTop = std::min(top, kH);
        float cursor = A0;
        if (game.isWindowWall(idx)) {
            const float zLow = static_cast<float>((1.0 - windows::kBottom) * kH);
            const float zHigh = static_cast<float>((1.0 - windows::kTop) * kH);
            const float W = static_cast<float>(windows::kWidth);
            const windows::Row row = game.windowRow(idx);
            for (int k = 0; k < row.count; k++) {
                if (!row.has(k)) continue;
                const float start = static_cast<float>(row.windowStart(k));
                const float ws = std::max(A0, start), we = std::min(A1, start + W);
                if (ws - cursor > 0.25f) innerFace(outFace, cursor, ws, 0, zTop, c, mt, kSkin);
                if (we - ws > 0.25f) {
                    innerFace(outFace, ws, we, 0, zLow, c, mt, kSkin);
                    innerFace(outFace, ws, we, zHigh, zTop, c, mt, kSkin);
                }
                cursor = std::max(cursor, we);
            }
        }
        if (A1 - cursor > 0.25f) innerFace(outFace, cursor, A1, 0, zTop, c, mt, kSkin);
        return hall ? 2 : 1;
    }

    void appendPerimeter() const {
        using namespace w3d;
        // Weathered chain-link panels rise above the low compound wall on the field approach.
        // Keep the concrete collision and its gaps intact. The world mesh is cached, so
        // all panels must be present even when the player starts far away.
        const bool perimeter = game.compound.width > 0 && game.compound.height > 0 &&
                game.wallMat[i] == WallMat::Concrete && std::fabs(hgt - 0.72f) < 0.01f &&
                (alongX ? (r.y == game.compound.y || r.y + r.height == game.compound.y + game.compound.height)
                        : (r.x == game.compound.x || r.x + r.width == game.compound.x + game.compound.width));
        if (perimeter) {
            const int panels = std::max(1, static_cast<int>(std::ceil((A1 - A0) / 185.0f)));
            for (int k = 0; k < panels; ++k) {
                const float a = A0 + (A1 - A0) * k / panels;
                const float b = A0 + (A1 - A0) * (k + 1) / panels;
                const float px = alongX ? (a + b) * 0.5f : cxw;
                const float py = alongX ? cyw : (a + b) * 0.5f;
                const float dx = px - static_cast<float>(game.player.x), dy = py - static_cast<float>(game.player.y);
                const bool lod = !worldmodel::recordingPlacements() && dx * dx + dy * dy > 350.0f * 350.0f;
                const char* panel = alongX ? "chainlink_panel" : "chainlink_panel_y";
                const float fz0 = top - 28.0f, fz1 = top + 137.0f;
                const float inset = 2.0f;
                if (worldmodel::append(m, game.assetsDir + "/models/world/" + panel + ".mdl",
                                   alongX ? a : x0 - inset, alongX ? y0 - inset : a, fz0,
                                   alongX ? b : x1 + inset, alongX ? y1 + inset : b, fz1, lod)) {
                    // Shared uprights get one mounting shoe each, seated in the coping.
                    for (int end = 0; end <= (k == panels - 1 ? 1 : 0); ++end) {
                        const float at = end ? b - 6 : a + (k ? 0 : 6);
                        const float x = alongX ? at : cxw, y = alongX ? cyw : at;
                        m.box(x - 6, y - 6, top - 1, x + 6, y + 6, top + 1.5f, 0x414240, kDiamond);
                        m.box(x - 4, y - 4, top + 1.5f, x + 4, y + 4, top + 5, 0x676966, kPlastic);
                    }
                }
            }
        }
    }

    void appendFacade() const {
        using namespace w3d;
        Mat mat;
        uint32_t rgb;
        game.wallLook(i, mat, rgb);
        if (!game.isWindowWall(idx)) {
            m.box(x0, y0, 0, x1, y1, top, rgb, mat);
        } else {
            // Real window openings: wall pieces between them, a sill below and a lintel above each, a
            // frame and a centre bar, and glass in every pane that is still whole.
            const float zLow = static_cast<float>((1.0 - windows::kBottom) * kH);
            const float zHigh = static_cast<float>((1.0 - windows::kTop) * kH);
            const float W = static_cast<float>(windows::kWidth);
            const float fr = static_cast<float>(windows::kFrame);
            const windows::Row row = game.windowRow(idx);
            float cursor = A0;
            // Only whole windows (windows::rowFor keeps them clear of the ends); clipping stays as a guard.
            auto clipSeg = [&](float a0, float a1, float z0, float z1, uint32_t c, Mat mt, float grow = 0, float glow = 0) {
                a0 = std::max(a0, A0);
                a1 = std::min(a1, A1);
                if (a1 - a0 > 0.25f) {
                    seg(a0, a1, z0, z1, c, mt, grow, glow);
                }
            };
            for (int k = 0; k < row.count; k++) {
                if (!row.has(k)) {
                    continue;
                }
                const float ws = static_cast<float>(row.windowStart(k)), we = ws + W;
                clipSeg(cursor, ws, 0, top, rgb, mat);
                clipSeg(ws, we, 0, zLow, rgb, mat);
                clipSeg(ws, we, zHigh, top, rgb, mat);
                clipSeg(ws - 4, we + 4, zLow - 5, zLow + 0.5f, 0xd6d0c4, kConcrete, 4);   // stone sill
                clipSeg(ws, ws + fr, zLow, zHigh, 0xece8e0, kPlastic, 1);
                clipSeg(we - fr, we, zLow, zHigh, 0xece8e0, kPlastic, 1);
                clipSeg(ws + W / 2 - 3, ws + W / 2 + 3, zLow, zHigh, 0xece8e0, kPlastic, 0.5f);
                for (int pane = 0; pane < 2; pane++) {
                    const int key = idx * 64 + k * 2 + pane;
                    if (game.paneBroken(key)) {
                        continue;
                    }
                    const float p0 = std::max(A0, pane == 0 ? ws + fr : ws + W / 2 + 3);
                    const float p1 = std::min(A1, pane == 0 ? ws + W / 2 - 3 : we - fr);
                    if (p1 - p0 < 0.25f) {
                        continue;
                    }
                    const float lit = game.envLook.lampsOn && (hash2(key, 3) % 3 != 0) ? 0.55f : 0.0f;
                    const uint32_t glass = lit > 0 ? 0xffd28a : 0x677574;
                    const size_t paneStart = m.v.size();
                    // Thin sheet across the middle of the wall's thickness.
                    const float mid = alongX ? (y0 + y1) * 0.5f : (x0 + x1) * 0.5f;
                    if (alongX) {
                        m.box(p0, mid - 1, zLow, p1, mid + 1, zHigh, glass, kGlass, lit);
                    } else {
                        m.box(mid - 1, p0, zLow, mid + 1, p1, zHigh, glass, kGlass, lit);
                    }
                    // The sill shades the bottom of unlit panes. Leave alpha and lit panes alone.
                    if (!lit) for (size_t j = paneStart; j < m.v.size(); ++j) {
                        auto& v = m.v[j];
                        if (v.z == zLow) v.r = 62, v.g = 67, v.b = 65;
                    }
                }
                cursor = std::min(we, A1);
            }
            clipSeg(cursor, A1, 0, top, rgb, mat);
        }
        if (storey || (full && upperReal)) {
            seg(A0, A1, kH - 4, kH + 6, 0xcfc6b4, kConcrete, 4);   // belt course between the storeys
        }
        if (full && !(tint & kTintStep)) {
            game.addFacadeDetail(m, i, rgb, top, storey);
        }
        if (full && !(tint & kTintStep)) {
            seg(A0, A1, top - 5, top, game.wallMat[i] == WallMat::Plaster ? 0xf2efe8 : 0xcfc6b4, kConcrete, 2);   // coping
        }
        // Exterior walls are plastered and painted inside: a thin skin over the face toward the rooms, cut round the
        // windows, so a room is not lined in street brick (a warehouse hall keeps its bare wall, a shade darker).
        const int outFace = full && !(tint & kTintStep) ? game.outdoorFace(i) : 0;
        const int skin = outFace != 0 ? appendInnerSkin(outFace, rgb, mat) : 0;   // 1 plaster, 2 bare
        // Skirting along the foot of a wall and, on plaster, a few notices and a picture rail: rooms less bare.
        if (full && !(tint & kTintStep) && (A1 - A0) > 24) {
            seg(A0, A1, 0, 5, game.wallMat[i] == WallMat::Brick ? 0x6a4a3c : 0x7a7870, kConcrete, 0.6f);
            // Carry the profile across window bays too. The coping projects two units
            // into the room, so the crown must clear it to show below the ceiling.
            const bool partition = game.wallMat[i] == WallMat::Plaster && outFace == 0;
            if (partition || skin == 1) {
                auto trim = [&](float lo, float hi, uint32_t colour, float depth) {
                    if (partition) seg(A0, A1, lo, hi, colour, kPlastic, depth);
                    else innerFace(outFace, A0, A1, lo, hi, colour, kPlastic, kSkin + depth);
                };
                const float ceiling = std::min(top, kH);
                trim(0, 6, 0x69665f, 1.2f);
                trim(6, 7, 0xb5afa3, 1.6f);
                trim(ceiling - 7, ceiling - 5, 0xb4ada0, 1.6f);
                trim(ceiling - 5, ceiling - 0.1f, 0xebe7df, 2.8f);
            }
            // Room dressing (picture rail, sockets, a switch, notices): on both faces of a plaster
            // partition, and on the plastered inner face of an outside wall. Never on a facade or round windows.
            auto dress = [&](auto put, float tp) {
                put(A0, A1, tp - 12, tp - 10.5f, 0xcfc8b8, kPlaster, 0.5f);   // picture rail
                // Power sockets low on the wall, a light switch near each end.
                {
                    const float len0 = A1 - A0;
                    const int sockets = static_cast<int>(len0 / 130);
                    for (int k = 0; k < sockets; k++) {
                        const float at = A0 + len0 * (k + 0.5f) / std::max(1, sockets);
                        put(at - 2.4f, at + 2.4f, 9, 13.5f, 0xf2f0ea, kPlastic, 0.45f);
                        put(at - 1.6f, at - 0.9f, 10.6f, 11.9f, 0x3a3a3a, kPlastic, 0.55f);
                        put(at + 0.9f, at + 1.6f, 10.6f, 11.9f, 0x3a3a3a, kPlastic, 0.55f);
                    }
                    if (len0 > 60) {
                        const float sw = (hash2(idx, 29) & 1) ? A0 + 12 : A1 - 12;
                        put(sw - 2, sw + 2, tp * 0.55f, tp * 0.55f + 5, 0xf2f0ea, kPlastic, 0.45f);
                        put(sw - 0.7f, sw + 0.7f, tp * 0.55f + 1.4f, tp * 0.55f + 3.6f, 0xd8d6d0, kPlastic, 0.6f);
                    }
                }
                const float len = A1 - A0;
                const uint32_t hp = hash2(idx, 313);
                static const uint32_t kPoster[] = {0xc24a3a, 0x3a6cb0, 0xe0b840, 0x4a9a5a, 0xe8e4d8};
                const int count = len > 260 ? 3 : len > 140 ? 2 : len > 70 ? 1 : 0;
                for (int k = 0; k < count; k++) {
                    const uint32_t hq = hash2(idx * 11 + k, 7);
                    if ((hq & 3) == 0) {
                        continue;
                    }
                    const float at = A0 + len * (k + 0.5f) / count + static_cast<float>((hq >> 4) & 15) - 7;
                    const float pw = 9 + static_cast<float>((hq >> 8) & 7), ph = 13 + static_cast<float>((hq >> 12) & 7);
                    const float pz = tp * 0.42f + static_cast<float>((hp >> (k * 3)) & 7);
                    put(at - pw / 2 - 0.8f, at + pw / 2 + 0.8f, pz - 0.8f, pz + ph + 0.8f, 0x2e2a26, kPlastic, 0.35f);   // frame
                    put(at - pw / 2, at + pw / 2, pz, pz + ph, kPoster[(hq >> 16) % 5], kPlastic, 0.55f);
                    put(at - pw / 2 + 2, at + pw / 2 - 2, pz + ph * 0.5f, pz + ph - 2, 0xf0ece0, kPlastic, 0.7f);
                }
            };
            if (game.wallMat[i] == WallMat::Plaster && outFace == 0 && !game.isWindowWall(idx)) {
                dress([&](float a0, float a1, float z0, float z1, uint32_t c, Mat mt, float grow) { seg(a0, a1, z0, z1, c, mt, grow); }, top);
            } else if (skin == 1 && !game.isWindowWall(idx)) {
                dress([&](float a0, float a1, float z0, float z1, uint32_t c, Mat mt, float grow) {
                    innerFace(outFace, a0, a1, z0, z1, c, mt, kSkin + grow);
                }, std::min(top, kH));
            }
        }
    }

    void appendContainer() const {
        using namespace w3d;
        static const uint32_t kContainers[] = {0xb43c2a, 0x2c5ea0, 0x3a8c4c, 0xd88c1e, 0x8c8c86};

        if ((tint & kTintSiteCabin) &&
            worldmodel::append(m, game.assetsDir + "/models/world/site_cabin.mdl", x0, y0, 0, x1, y1, top, false)) return;
        const uint32_t cc = pickColour(kContainers, 5, tint % 5);
        m.box(x0, y0, 0, x1, y1, top, cc, kCorrugated);
        m.box(x0 - 1, y0 - 1, top - 4, x1 + 1, y1 + 1, top + 0.5f, 0x3a3c40, kDiamond);
        m.box(x0 - 1, y0 - 1, 0, x1 + 1, y1 + 1, 4, 0x34363a, kPlastic);   // base rail
        // Corner castings and the door end's locking rods and handles.
        for (int c = 0; c < 4; c++) {
            const float px = (c & 1) ? x1 - 5 : x0 - 1, py = (c & 2) ? y1 - 5 : y0 - 1;
            m.box(px, py, 0, px + 6, py + 6, top, shade32(cc, 0.62f), kPlastic);
        }
        {
            const float endA = alongX ? x1 : y1;   // the door end
            for (int k = 0; k < 4; k++) {
                const float off = (alongX ? (y1 - y0) : (x1 - x0)) * (0.2f + 0.2f * k);
                const float rod = (alongX ? y0 : x0) + off;
                if (alongX) {
                    m.box(endA, rod - 0.8f, 6, endA + 1.2f, rod + 0.8f, top - 6, 0xaeb2b6, kPlastic);
                    m.box(endA, rod - 2.5f, top * 0.42f, endA + 2.2f, rod + 2.5f, top * 0.42f + 3, 0x7a7e84, kPlastic);
                } else {
                    m.box(rod - 0.8f, endA, 6, rod + 0.8f, endA + 1.2f, top - 6, 0xaeb2b6, kPlastic);
                    m.box(rod - 2.5f, endA, top * 0.42f, rod + 2.5f, endA + 2.2f, top * 0.42f + 3, 0x7a7e84, kPlastic);
                }
            }
        }
    }

    void appendCrate() const {
        using namespace w3d;
        if (scanned((idx & 3) == 0 ? "plastic_crate_01" :
                    (idx & 1) ? "wooden_crate_01" : "wooden_crate_02",
                    x0, y0, 0, x1, y1, top)) return;
        if ((idx & 3) == 0) {
            m.box(x0, y0, 0, x1, y1, top, 0x475963, kPlastic);
            for (float z : {0.0f, top - 3})
                m.box(x0 - 1, y0 - 1, z, x1 + 1, y1 + 1, z + 3, 0x354750, kPlastic);
            return;
        }
        m.box(x0, y0, 0, x1, y1, top, 0xb57d45, kPlanks);
        m.box(x0 - 1, y0 - 1, 0, x1 + 1, y1 + 1, 6, 0x7c5430, kPlanks);
        m.box(x0 - 1, y0 - 1, top - 6, x1 + 1, y1 + 1, top + 0.5f, 0x7c5430, kPlanks);
        // Corner posts and a middle batten on each face, so it reads as a nailed frame.
        for (int c = 0; c < 4; c++) {
            const float px = (c & 1) ? x1 - 3 : x0 - 1, py = (c & 2) ? y1 - 3 : y0 - 1;
            m.box(px, py, 6, px + 4, py + 4, top - 6, 0x7c5430, kPlanks);
        }
        m.box(x0 - 0.8f, y0 - 0.8f, top * 0.5f - 2, x1 + 0.8f, y1 + 0.8f, top * 0.5f + 2, 0x8e623a, kPlanks);
    }

    void appendCar() const {
        using namespace w3d;
        static const uint32_t kCars[] = {0xc0262a, 0x2a56a8, 0xe8e8e4, 0x2c2e34, 0xd8b030};

        MeshData car;
        const bool wreck = i < game.wallHp.size() && game.wallHp[i] < 0;
        if (tint & kTintTruck) {
            if (!wreck && worldmodel::append(m, game.assetsDir + "/models/world/" +
                std::string(alongX ? "cargo_truck.mdl" : "cargo_truck_y.mdl"), x0, y0, 0, x1, y1, top, false)) return;
            truckBody(car, alongX ? x1 - x0 : y1 - y0, alongX ? y1 - y0 : x1 - x0, top);
        } else {
            carBody(car, alongX ? x1 - x0 : y1 - y0, alongX ? y1 - y0 : x1 - x0, top,
                    wreck ? 0x1c1b1a : pickColour(kCars, 5, (tint & 7) % 5),
                    (tint & kTintCarGlassOut) != 0, ((tint & 7) % 5) % 2 != 0, wreck);
        }
        placeMesh(m, car, cxw, cyw, alongX ? 0.0f : 1.5707963f);
    }

    void appendSandbag() const {
        using namespace w3d;
        // Courses of rounded bags laid in a running bond over a core box.
        const float thick = alongX ? y1 - y0 : x1 - x0;
        m.box(x0 + 1, y0 + 1, 0, x1 - 1, y1 - 1, top, 0xa89462, kFabric);
        const int courses = std::max(1, static_cast<int>(top / 9.0f));
        const float ch = top / courses, bagL = 22;
        for (int c = 0; c < courses; c++) {
            const float start = A0 - ((c & 1) ? bagL * 0.5f : 0.0f);
            for (float a = start; a < A1; a += bagL) {
                const float a0 = std::max(a, A0), a1 = std::min(a + bagL, A1);
                if (a1 - a0 < 3) {
                    continue;
                }
                const uint32_t hb = hash2(static_cast<int>(a) + c * 17, idx);
                const float sh = 0.92f + 0.14f * ((hb & 7) / 7.0f);
                const float am = (a0 + a1) * 0.5f, rl = (a1 - a0) * 0.5f;
                const float cz = (c + 0.5f) * ch;
                if (alongX) {
                    m.ellipsoid(am, cyw, cz, rl, thick * 0.5f + 0.6f, ch * 0.62f, 8, 5, shade32(0xb39c6c, sh), kFabric);
                } else {
                    m.ellipsoid(cxw, am, cz, thick * 0.5f + 0.6f, rl, ch * 0.62f, 8, 5, shade32(0xb39c6c, sh), kFabric);
                }
            }
        }
        if (tint >= 1 && tint <= 4) {
            // The front wall of a machine-gun nest (Game::buildNests): a gun on a low tripod on top, its barrel
            // pointing out (tint - 1: 0 east, 1 south, 2 west, 3 north).
            const int dir = tint - 1;
            const float fx = dir == 0 ? 1.0f : dir == 2 ? -1.0f : 0.0f, fy = dir == 1 ? 1.0f : dir == 3 ? -1.0f : 0.0f;
            auto at = [&](float u0, float u1, float v0, float v1, float z0, float z1, uint32_t rgb) {
                const float ax = cxw + fx * u0 - fy * v0, ay = cyw + fy * u0 + fx * v0;
                const float bx = cxw + fx * u1 - fy * v1, by = cyw + fy * u1 + fx * v1;
                m.box(std::min(ax, bx), std::min(ay, by), z0, std::max(ax, bx), std::max(ay, by), z1, rgb, kPlastic);
            };
            const uint32_t steel = 0x222326, olive = 0x4a5234;
            at(-6, 6, -5, -4, top, top + 7, steel);                    // tripod legs
            at(-6, 6, 4, 5, top, top + 7, steel);
            at(-14, 10, -3, 3, top + 7, top + 13, steel);              // receiver
            at(-12, -2, -10, -3, top + 4, top + 11, olive);            // ammo box
            at(10, 38, -1.2f, 1.2f, top + 9, top + 11.4f, steel);      // barrel
            at(-22, -14, -2, 2, top + 6, top + 11, steel);             // stock
        }
    }

    // A filing cabinet against a wall (kTintCabinet): a steel box with three drawer fronts on the side facing the
    // room, the one with no wall right behind it.
    void appendCabinet() const {
        using namespace w3d;
        // Which way it faces: away from the full-height wall it backs onto.
        int back = -1;
        const IRect probes[4] = {{r.x, r.y - 4, r.width, 3}, {r.x + r.width + 1, r.y, 3, r.height},
                                 {r.x, r.y + r.height + 1, r.width, 3}, {r.x - 4, r.y, 3, r.height}};
        for (size_t w = 0; w < game.walls.size() && back < 0; w++) {
            if (w == i || game.wallHeight[w] < 0.99f) continue;
            for (int k = 0; k < 4; k++) {
                if (game.walls[w].intersects(probes[k])) {
                    back = k;
                    break;
                }
            }
        }
        const int front = back < 0 ? 2 : (back + 2) & 3;
        m.box(x0, y0, 0, x1, y1, top - 1, 0x7c8086, kPlastic);
        m.box(x0 - 0.5f, y0 - 0.5f, top - 1, x1 + 0.5f, y1 + 0.5f, top, 0x8a8e94, kPlastic);   // top lip
        for (int d = 0; d < 3; d++) {
            const float dz0 = 3 + d * (top - 5) / 3.0f, dz1 = dz0 + (top - 5) / 3.0f - 1.5f, hz = dz1 - 4;
            switch (front) {
                case 0:
                    m.box(x0 + 2, y0 - 0.8f, dz0, x1 - 2, y0, dz1, 0x8e9298, kPlastic);
                    m.box(cxw - 4, y0 - 1.8f, hz - 0.7f, cxw + 4, y0 - 0.8f, hz + 0.7f, 0xc8cacc, kPlastic);
                    break;
                case 1:
                    m.box(x1, y0 + 2, dz0, x1 + 0.8f, y1 - 2, dz1, 0x8e9298, kPlastic);
                    m.box(x1 + 0.8f, cyw - 4, hz - 0.7f, x1 + 1.8f, cyw + 4, hz + 0.7f, 0xc8cacc, kPlastic);
                    break;
                case 2:
                    m.box(x0 + 2, y1, dz0, x1 - 2, y1 + 0.8f, dz1, 0x8e9298, kPlastic);
                    m.box(cxw - 4, y1 + 0.8f, hz - 0.7f, cxw + 4, y1 + 1.8f, hz + 0.7f, 0xc8cacc, kPlastic);
                    break;
                default:
                    m.box(x0 - 0.8f, y0 + 2, dz0, x0, y1 - 2, dz1, 0x8e9298, kPlastic);
                    m.box(x0 - 1.8f, cyw - 4, hz - 0.7f, x0 - 0.8f, cyw + 4, hz + 0.7f, 0xc8cacc, kPlastic);
                    break;
            }
        }
    }

    // Four square legs inset from the corners, from the floor to z1.
    void legs(float inset, float side, float z1, uint32_t rgb, w3d::Mat mt) const {
        m.box(x0 + inset, y0 + inset, 0, x0 + inset + side, y0 + inset + side, z1, rgb, mt);
        m.box(x1 - inset - side, y0 + inset, 0, x1 - inset, y0 + inset + side, z1, rgb, mt);
        m.box(x0 + inset, y1 - inset - side, 0, x0 + inset + side, y1 - inset, z1, rgb, mt);
        m.box(x1 - inset - side, y1 - inset - side, 0, x1 - inset, y1 - inset, z1, rgb, mt);
    }

    // A clinic bed (Furniture::Bed): a steel frame on legs, a white mattress and a pillow at the head, a blue
    // blanket over the foot half, a headboard rail.
    void appendBed() const {
        using namespace w3d;
        const float frame = top * 0.45f, mat = top - 1.5f;
        legs(1, 3, frame, 0x8c9096, kPlastic);
        m.box(x0, y0, frame, x1, y1, frame + 2.5f, 0x9a9ea4, kPlastic);                        // frame
        m.box(x0 + 1, y0 + 1, frame + 2.5f, x1 - 1, y1 - 1, mat, 0xe8e8e2, kFabric);           // mattress
        const float L = alongX ? x1 - x0 : y1 - y0;
        const float head = alongX ? x0 : y0;   // (the head is at the low end of the long side)
        auto along = [&](float a0, float a1, float in, float z0, float z1, uint32_t rgb, Mat mt) {
            if (alongX) m.box(a0, y0 + in, z0, a1, y1 - in, z1, rgb, mt);
            else m.box(x0 + in, a0, z0, x1 - in, a1, z1, rgb, mt);
        };
        along(head + L * 0.48f, head + L - 0.5f, 0.5f, mat - 2, mat + 1.2f, 0x4a6a9a, kFabric);   // blanket
        along(head + 4, head + L * 0.2f, 5, mat, mat + 3.5f, 0xf4f4f0, kFabric);                // pillow
        along(head - 1, head + 1.5f, 0, frame, top + 9, 0x8c9096, kPlastic);                     // headboard
    }

    // A counter (Furniture::Counter): a closed wooden body with a kick plinth and a pale worktop that overhangs it.
    void appendCounter() const {
        using namespace w3d;
        m.box(x0 + 1, y0 + 1, 0, x1 - 1, y1 - 1, 4, 0x2e2a26, kPlastic);                   // plinth
        m.box(x0, y0, 4, x1, y1, top - 2.5f, 0x7a5636, kPlanks);                             // body
        m.box(x0 - 1.5f, y0 - 1.5f, top - 2.5f, x1 + 1.5f, y1 + 1.5f, top, 0xcfc6b4, kPlaster, 0, false);   // worktop
        // Panel seams down the long faces.
        const float L = alongX ? x1 - x0 : y1 - y0;
        for (float a = 40; a < L - 20; a += 40) {
            if (alongX) {
                m.box(x0 + a - 0.6f, y0 - 0.4f, 6, x0 + a + 0.6f, y1 + 0.4f, top - 5, 0x5e4228, kPlanks);
            } else {
                m.box(x0 - 0.4f, y0 + a - 0.6f, 6, x1 + 0.4f, y0 + a + 0.6f, top - 5, 0x5e4228, kPlanks);
            }
        }
    }

    // A table (Furniture::Table): a plain wooden top on four wooden legs, no drawers and nothing on it.
    void appendTable() const {
        using namespace w3d;
        m.box(x0, y0, top - 3, x1, y1, top, 0x9c7048, kPlanks, 0, false);
        m.box(x0 + 3, y0 + 3, top - 6, x1 - 3, y1 - 3, top - 3, 0x7a5636, kPlanks);   // apron
        legs(4, 3.5f, top - 3, 0x7a5636, kPlanks);
    }

    // A workbench (Furniture::Bench): a thick butcher-block top on a steel frame with a lower shelf of parts.
    void appendBench() const {
        using namespace w3d;
        m.box(x0, y0, top - 4.5f, x1, y1, top, 0xb08454, kPlanks, 0, false);
        legs(2, 3, top - 4.5f, 0x4c5056, kPlastic);
        m.box(x0 + 2, y0 + 2, 6, x1 - 2, y1 - 2, 7.5f, 0x5a5e64, kPlastic);   // shelf
        const uint32_t hb = hash2(idx, 41);
        const float a0 = alongX ? x0 : y0, L = alongX ? x1 - x0 : y1 - y0;
        for (int k = 0; k < 3; k++) {   // a toolbox and parts bins on the shelf
            const float p = a0 + L * (0.12f + 0.3f * k) + ((hb >> (k * 3)) & 7);
            const float q = 10 + ((hb >> (k * 2 + 9)) & 7);
            const uint32_t c = k == 0 ? 0xb02a22 : 0x3a5a7a;
            if (alongX) m.box(p, y0 + 5, 7.5f, p + q, y1 - 5, 7.5f + 6 + k, c, kPlastic);
            else m.box(x0 + 5, p, 7.5f, x1 - 5, p + q, 7.5f + 6 + k, c, kPlastic);
        }
        // A vice at one end of the top.
        if (alongX) m.box(x1 - 14, y0 - 2, top, x1 - 6, y0 + 6, top + 5, 0x3a5a3a, kPlastic);
        else m.box(x0 - 2, y1 - 14, top, x0 + 6, y1 - 6, top + 5, 0x3a5a3a, kPlastic);
    }

    void appendDesk() const {
        using namespace w3d;
        if (tint & kTintCabinet) {
            appendCabinet();
            return;
        }
        switch (furnitureOf(tint)) {
            case Furniture::Bed: appendBed(); return;
            case Furniture::Counter: appendCounter(); return;
            case Furniture::Table: appendTable(); return;
            case Furniture::Bench: appendBench(); return;
            case Furniture::Desk: break;
        }
        const bool positive = tint == kTintDeskPositive;
        const int turns = alongX ? (positive ? 2 : 0) : (positive ? 1 : 3);
        if (scanned((idx & 3) == 0 ? "woodentable_01" :
                    (idx & 3) == 1 ? "schooldesk_01" : "metal_office_desk",
                    x0, y0, 0, x1, y1, top, false, turns)) return;
        const size_t first = m.v.size();
        const float legs = 4;
        m.box(x0, y0, top - 5, x1, y1, top, 0xa57b4f, kPlanks, 0, false);
        m.box(x0 - 0.5f, y0 - 0.5f, top - 1.2f, x1 + 0.5f, y1 + 0.5f, top, 0xb88c5c, kPlanks, 0, false);   // edge band
        m.box(x0 + 2, y0 + 2, 0, x0 + 2 + legs, y0 + 2 + legs, top - 5, 0x3c3c40, kPlastic);
        m.box(x1 - 2 - legs, y0 + 2, 0, x1 - 2, y0 + 2 + legs, top - 5, 0x3c3c40, kPlastic);
        m.box(x0 + 2, y1 - 2 - legs, 0, x0 + 2 + legs, y1 - 2, top - 5, 0x3c3c40, kPlastic);
        m.box(x1 - 2 - legs, y1 - 2 - legs, 0, x1 - 2, y1 - 2, top - 5, 0x3c3c40, kPlastic);
        if (alongX) {
            m.box(x1 - (x1 - x0) * 0.3f, y0 + 4, 0, x1 - 4, y1 - 4, top - 5, 0x55565a, kPlastic);
        } else {
            m.box(x0 + 4, y1 - (y1 - y0) * 0.3f, 0, x1 - 4, y1 - 4, top - 5, 0x55565a, kPlastic);
        }
        // Drawer fronts with handles on the pedestal.
        {
            const float pLen = (alongX ? x1 - x0 : y1 - y0) * 0.3f;
            const float pa0 = (alongX ? x1 : y1) - pLen, pa1 = (alongX ? x1 : y1) - 4;
            for (int d = 0; d < 3; d++) {
                const float dz0 = 3 + d * (top - 11) / 3.0f, dz1 = dz0 + (top - 11) / 3.0f - 1.2f;
                const float hm = (pa0 + pa1) * 0.5f, hz = (dz0 + dz1) * 0.5f;
                if (alongX) {
                    m.box(pa0 + 2, y0 + 3.2f, dz0, pa1 - 2, y0 + 4.4f, dz1, 0x6a6c70, kPlastic);
                    m.box(hm - 3, y0 + 2.4f, hz - 0.6f, hm + 3, y0 + 3.4f, hz + 0.6f, 0xc4c6ca, kPlastic);
                } else {
                    m.box(x0 + 3.2f, pa0 + 2, dz0, x0 + 4.4f, pa1 - 2, dz1, 0x6a6c70, kPlastic);
                    m.box(x0 + 2.4f, hm - 3, hz - 0.6f, x0 + 3.4f, hm + 3, hz + 0.6f, 0xc4c6ca, kPlastic);
                }
            }
        }
        // Things on the desk: a monitor on a foot, a keyboard, a paper stack and a mug (varies by desk).
        {
            const uint32_t hb = hash2(idx, 77);
            const float u0 = alongX ? x0 : y0, u1 = alongX ? x1 : y1, w0 = alongX ? y0 : x0, w1 = alongX ? y1 : x1;
            const float um = u0 + (u1 - u0) * (0.25f + 0.2f * ((hb & 3) / 3.0f)), wm = (w0 + w1) * 0.5f;
            auto on = [&](float ua0, float wa0, float za0, float ua1, float wa1, float za1, uint32_t c, Mat mt) {
                if (alongX) {
                    m.box(ua0, wa0, za0, ua1, wa1, za1, c, mt, 0, false);
                } else {
                    m.box(wa0, ua0, za0, wa1, ua1, za1, c, mt, 0, false);
                }
            };
            if (w1 - w0 > 30 && (hb & 12) != 12) {
                on(um - 1.5f, wm - 3, top, um + 1.5f, wm + 3, top + 1.2f, 0x2a2b2e, kPlastic);   // foot
                on(um - 0.8f, wm - 0.8f, top + 1, um + 0.8f, wm + 0.8f, top + 5, 0x2a2b2e, kPlastic);   // neck
                on(um - 1, wm - 8, top + 4, um + 1, wm + 8, top + 14, 0x1a1c20, kPlastic);   // screen
                on(um - 1.2f, wm - 8.8f, top + 3.4f, um - 0.9f, wm + 8.8f, top + 14.6f, 0x2e3036, kPlastic);   // bezel
                on(um + 6, wm - 6, top, um + 11, wm + 6, top + 0.9f, 0x3a3c40, kPlastic);   // keyboard
            }
            if ((hb & 48) != 0 && u1 - u0 > 50) {
                const float pu = u0 + (u1 - u0) * 0.78f;
                on(pu, wm - 3, top, pu + 5, wm + 3, top + 1.4f, 0xe8e6de, kPlastic);   // paper
                on(pu + 8, wm + 3, top, pu + 11, wm + 6, top + 4, 0xc23a30, kPlastic);   // mug
            }
        }
        // The built-in desk already follows the long axis. Turn its drawers and contents together.
        if (positive) {
            for (size_t j = first; j < m.v.size(); ++j) {
                auto& v = m.v[j];
                v.x = x0 + x1 - v.x;
                v.y = y0 + y1 - v.y;
                v.nx = -v.nx;
                v.ny = -v.ny;
            }
        }
    }

    void appendPlanter() const {
        using namespace w3d;
        const float thick = std::min(x1 - x0, y1 - y0);
        const bool useCactus = (idx & 1) == 0;
        auto planterPlants = [&](float soilZ) {
            if (useCactus) {
                const float span = thick * 0.42f;
                const char* cModel = ((idx >> 1) & 1) ? "cactus_02" : "cactus_01";
                if (!scanned(cModel, cxw - span, cyw - span, soilZ - 1.5f,
                             cxw + span, cyw + span, top * 1.92f, false, idx & 3)) {
                    ribbedCactus(m, cxw, cyw, soilZ - 1.0f, std::max(3.0f, thick * 0.14f), top * 1.05f, hash2(idx, 173));
                }
                return;
            }
            const float wlen = A1 - A0;
            const int tufts = std::max(2, static_cast<int>(wlen / 28));
            for (int k = 0; k < tufts; ++k) {
                const uint32_t hb = hash2(idx * 5 + k, 91);
                const float ac = A0 + wlen * (k + 0.5f) / tufts;
                const float px = alongX ? ac : cxw, py = alongX ? cyw : ac;
                const float sh = top * (0.28f + 0.14f * ((hb & 7) / 7.0f));
                const float s = std::max(7.0f, thick * 0.34f);
                const float p0[3] = {px, py, soilZ - 0.5f}, p1[3] = {px, py, soilZ + sh * 0.65f};
                m.limb(p0, p1, 1.3f, 0.7f, 4, 0x625344, kBark);
                for (int c = 0; c < 3; ++c) {
                    const float yaw = ((hb >> (c * 5)) & 31) / 31.0f * 3.14159f + c * 1.0472f;
                    const float tilt = 0.25f * (c - 1);
                    const float cc[3] = {px, py, soilZ + sh * 0.85f};
                    const float u[3] = {std::cos(yaw) * s, std::sin(yaw) * s, 0};
                    const float v[3] = {-std::sin(yaw) * std::sin(tilt) * s, std::cos(yaw) * std::sin(tilt) * s, std::cos(tilt) * s};
                    m.card(cc, u, v, ((hb + c) & 1) ? 0x4b7438 : 0x3b632f);
                }
            }
        };
        if (scanned((idx & 1) ? "planter_box_01" : "planter_box_02",
                    x0, y0, 0, x1, y1, top * 0.8f)) {
            m.box(x0 + 3, y0 + 3, top * 0.72f, x1 - 3, y1 - 3, top * 0.80f, 0x4a3a2a, kGravel);
            planterPlants(top * 0.80f);
            return;
        }
        m.box(x0, y0, 0, x1, y1, top * 0.8f, 0xb0a99c, kConcrete);
        m.box(x0 - 1, y0 - 1, top * 0.74f, x1 + 1, y1 + 1, top * 0.8f, 0xc6c0b4, kConcrete);   // coping
        m.box(x0 + 3, y0 + 3, top * 0.8f, x1 - 3, y1 - 3, top * 0.84f, 0x4a3a2a, kGravel);   // soil
        planterPlants(top * 0.84f);
    }

    void appendBarrier() const {
        using namespace w3d;
        if (std::max(x1 - x0, y1 - y0) < 180 && top < 70 &&
            scanned("concrete_road_barrier", x0, y0, 0, x1, y1, top)) return;
        // Sloped faces: a foot, a haunch and a narrower top (inset across the barrier's thin side).
        const float t = alongX ? y1 - y0 : x1 - x0, sh = t * 0.18f, tp = t * 0.3f;
        m.box(x0, y0, 0, x1, y1, top * 0.18f, 0xc2beb4, kConcrete);
        const float lo = top * 0.18f, mid = top * 0.55f;
        auto slope = [&](float zA, float zB, float inA, float inB) {
            const float ax = alongX ? 0 : 1, ay = alongX ? 1 : 0;
            const float c[8][3] = {{x0 + ax * inA, y0 + ay * inA, zA}, {x1 - ax * inA, y0 + ay * inA, zA},
                                   {x1 - ax * inA, y1 - ay * inA, zA}, {x0 + ax * inA, y1 - ay * inA, zA},
                                   {x0 + ax * inB, y0 + ay * inB, zB}, {x1 - ax * inB, y0 + ay * inB, zB},
                                   {x1 - ax * inB, y1 - ay * inB, zB}, {x0 + ax * inB, y1 - ay * inB, zB}};
            hexa(m, c, 0xc2beb4, kConcrete);
        };
        slope(lo, mid, 0, sh);
        slope(mid, top, sh, tp);
        m.box(x0 + (alongX ? 0 : sh * 0.8f), y0 + (alongX ? sh * 0.8f : 0), top * 0.42f, x1 - (alongX ? 0 : sh * 0.8f),
              y1 - (alongX ? sh * 0.8f : 0), top * 0.52f, 0xe2a62a, kPlastic);   // hazard stripe
    }

    void appendLamp() const {
        using namespace w3d;
        const bool on = game.envLook.lampsOn && !(game.wallLight[i] >= 0 && game.lights[static_cast<size_t>(game.wallLight[i])].broken);
        if (tint & 1) {
            // A floodlight mast: a thicker pole on a footing, a cross arm with two square lamp heads.
            m.box(cxw - 9, cyw - 9, 0, cxw + 9, cyw + 9, 6, 0x9a968c, kConcrete);
            m.cylinder(cxw, cyw, 6, top, 5.0f, 12, 0x5a5c60, kPlastic);
            m.box(cxw - 22, cyw - 3, top - 3, cxw + 22, cyw + 3, top + 1, 0x4a4c50, kPlastic);
            for (float sx : {-14.0f, 14.0f}) {
                m.box(cxw + sx - 8, cyw - 8, top + 1, cxw + sx + 8, cyw + 8, top + 13, 0x34363a, kPlastic);
                m.box(cxw + sx - 6.5f, cyw - 6.5f, top + 0.4f, cxw + sx + 6.5f, cyw + 6.5f, top + 1.2f,
                      on ? 0xf4f6ff : 0xd8d8cc, kPlastic, on ? 1.0f : 0.0f, false);
            }
            return;
        }
        if (scanned("street_lamp_01", x0, y0, 0, x1, y1, top)) {
            // Both scan levels end the post at 86% of the height and start
            // the shade at 89%. Give the thin shaft a continuous metal core
            // and overlap the opaque socket (92–94%) inside the cutout shade.
            const float core = std::clamp(std::min(x1 - x0, y1 - y0) * 0.15f, 1.65f, 2.5f);
            m.cylinder(cxw, cyw, 0.04f * top, 0.93f * top, core, 8, 0x46484e, kPlastic);
            m.frustum(cxw, cyw, 0.85f * top, 0.906f * top, core, 1.5f * core, 8, 0x393c40, kPlastic);
            if (on) m.box(cxw - 8, cyw - 8, top - 4, cxw + 8, cyw + 8, top + 2,
                          0xffe6a8, kPlastic, 0.8f);
            return;
        }
        m.cylinder(cxw, cyw, 0, top, 3.5f, 10, 0x46484e, kPlastic);
        m.box(cxw - 10, cyw - 10, top - 2, cxw + 10, cyw + 10, top + 4, 0x3a3c42, kPlastic);
        m.box(cxw - 8, cyw - 8, top - 5, cxw + 8, cyw + 8, top - 2, on ? 0xffe6a8 : 0xd8d8cc, kPlastic, on ? 1.0f : 0.0f,
              false);
    }

    void appendBarrel() const {
        using namespace w3d;
        static const uint32_t kDrums[] = {0xc03a2e, 0x2c58a8, 0x3a8a4a, 0xd89a26, 0x7a7c80};

        if (scanned(materials::explosive(WallMat::Barrel, tint) ? "barrel_01" :
                    (idx & 1) ? "barrel_02" : "barrel_03",
                    x0, y0, 0, x1, y1, top)) return;
        const uint32_t c = pickColour(kDrums, 5, tint % 5);
        const float rad = std::min(x1 - x0, y1 - y0) * 0.48f;
        m.cylinder(cxw, cyw, 0, top, rad, 20, c, kPlastic);
        if (materials::explosive(WallMat::Barrel, tint)) {
            m.cylinder(cxw, cyw, top * 0.27f, top * 0.41f, rad + 0.4f, 20, 0xf0c430, kPlastic);
        }
        for (float hz : {0.16f, 0.5f, 0.84f}) {
            m.cylinder(cxw, cyw, top * hz - 1.5f, top * hz + 1.5f, rad + 0.8f, 20, 0x505258, kPlastic);
        }
        // Rolled rims at both ends, a lid with two bungs.
        m.frustum(cxw, cyw, top - 1.5f, top + 1.2f, rad + 0.9f, rad + 0.3f, 20, 0x5c5e64, kPlastic);
        m.frustum(cxw, cyw, 0.3f, 2.0f, rad + 0.9f, rad + 0.9f, 20, 0x5c5e64, kPlastic);
        m.cylinder(cxw - rad * 0.4f, cyw, top + 0.2f, top + 1.6f, rad * 0.14f, 8, 0x2a2b2e, kPlastic);
        m.cylinder(cxw + rad * 0.3f, cyw + rad * 0.2f, top + 0.2f, top + 1.4f, rad * 0.1f, 8, 0x2a2b2e, kPlastic);
    }

    void appendDumpster() const {
        using namespace w3d;
        const uint32_t c = (tint & 1) ? 0x2e5288 : 0x2f6e40;
        m.box(x0, y0, 6, x1, y1, top - 5, c, kCorrugated);
        m.box(x0 + 3, y0 + 3, 2, x1 - 3, y1 - 3, 6.5f, 0x1e2022, kPlastic);   // chassis
        m.box(x0 - 2, y0 - 2, top - 5, x1 + 2, y1 + 2, top - 1, 0x222426, kPlastic);   // lid rim
        m.box(x0 - 1, y0 - 1, top - 1.2f, x1 + 1, y1 + 1, top, 0x2b2d30, kDiamond);
        // Fork pockets on the sides, wheels under the corners.
        for (float fa : {0.22f, 0.78f}) {
            const float at = A0 + (A1 - A0) * fa;
            seg(at - 4, at + 4, 8, 14, 0x161719, kPlastic, 0.8f);
        }
        for (int wv = 0; wv < 4; wv++) {
            const float wa = (wv & 1) ? A1 - 6 : A0 + 6, wc = (wv & 2) ? (alongX ? y1 : x1) - 2 : (alongX ? y0 : x0) + 2;
            if (alongX) {
                m.wheel(wa, wc, 3.2f, 3.2f, 1.4f, true, 10, 0x111214, kRubber);
            } else {
                m.wheel(wc, wa, 3.2f, 3.2f, 1.4f, false, 10, 0x111214, kRubber);
            }
        }
    }

    void appendHedge() const {
        using namespace w3d;
        const float wlen = A1 - A0, thick = alongX ? y1 - y0 : x1 - x0;
        if (tint == 1) {
            // Field scrub: use the grounded multi-stem shrub models up close; beyond scanned range fall back
            // to woody stems and crossed foliage cards rooted at z=0 (no bubbly ellipsoid spheres).
            if (scanned((idx & 1) ? "bush_01" : "bush_02", x0 - 4, y0 - 4, 0, x1 + 4, y1 + 4, top, false, idx & 3)) return;
            const float rx = (x1 - x0) * 0.5f, ry = (y1 - y0) * 0.5f;
            m.box(cxw - rx * 0.45f, cyw - ry * 0.45f, 0, cxw + rx * 0.45f, cyw + ry * 0.45f, top * 0.34f,
                  0x293b29, kLeaves);   // dark grounded understory inside the leaf cards
            for (int k = 0; k < 7; k++) {
                const uint32_t h = hash2(idx * 17 + k, 211);
                const float a = 6.2831853f * (k + ((h & 255) / 255.0f) * 0.5f) / 7.0f;
                const float d = 0.42f + (((h >> 8) & 255) / 255.0f) * 0.30f;
                const float x = cxw + std::cos(a) * rx * d;
                const float y = cyw + std::sin(a) * ry * d;
                const float crown = 0.38f + (((h >> 16) & 255) / 255.0f) * 0.32f;
                const uint32_t leaf = (h & 1) ? 0x3b5432 : ((h & 2) ? 0x52623b : 0x455c36);
                const float p0[3] = {cxw + std::cos(a) * rx * 0.12f, cyw + std::sin(a) * ry * 0.12f, 0};
                const float p1[3] = {x, y, top * crown * 0.85f};
                if ((k & 1) == 0) {
                    m.limb(p0, p1, std::max(0.9f, rx * 0.035f), std::max(0.4f, rx * 0.015f), 3, 0x625344, kBark);
                }
                const float s = std::max(10.0f, std::max(rx, ry) * (0.48f + 0.14f * d));
                for (int c = 0; c < 3; ++c) {
                    const uint32_t hc = hash2(idx * 29 + k * 5 + c, 61);
                    const float yaw = a + c * 1.0472f + (((hc & 255) / 255.0f) - 0.5f) * 0.7f;
                    const float tilt = (((hc >> 8) & 255) / 255.0f - 0.5f) * 0.85f;
                    const float cc[3] = {x, y, std::max(s * 0.6f, top * crown)};
                    const float u[3] = {std::cos(yaw) * s, std::sin(yaw) * s, 0};
                    const float v[3] = {-std::sin(yaw) * std::sin(tilt) * s, std::cos(yaw) * std::sin(tilt) * s,
                                        std::cos(tilt) * s * 0.85f};
                    m.card(cc, u, v, leaf);
                }
            }
            return;
        }
        // Trimmed garden hedge: dark shaded recessed core clad in overlapping foliage cards (no bubbly spheres).
        const float coreIn = std::min(2.5f, thick * 0.12f);
        m.box(x0 + coreIn, y0 + coreIn, 0, x1 - coreIn, y1 - coreIn, top * 0.82f, 0x253e24, kLeaves);
        {
            const int n = std::max(2, static_cast<int>(wlen / 9));
            for (int e = 0; e < 2; e++) {
                const float ea = e == 0 ? A0 - 1.5f : A1 + 1.5f;
                for (int row = 0; row < 3; row++) {
                    const float z = top * (0.14f + 0.27f * row);
                    const float c[3] = {alongX ? ea : cxw, alongX ? cyw : ea, z};
                    const float u[3] = {alongX ? 0 : thick * 0.65f, alongX ? thick * 0.65f : 0, 0};
                    const float v[3] = {0, 0, std::max(8.5f, top * 0.24f)};
                    m.card(c, u, v, 0x3d6535);
                }
            }
            for (int k = 0; k < n; k++) {
                const float ac = A0 + wlen * (k + 0.5f) / n;
                for (int side = -1; side <= 1; side += 2) {
                    for (int row = 0; row < 3; row++) {
                        const uint32_t hb = hash2(idx * 7 + k * 5 + row, 41 + side);
                        const float off = thick * 0.5f + 1.0f + ((hb & 15) / 15.0f) * 2.5f;
                        const float z = top * (0.14f + 0.27f * row) + ((hb >> 4) & 15) * 0.6f;
                        const float s = 8.5f + ((hb >> 8) & 7) * 0.7f;
                        const float tilt = (((hb >> 12) & 15) / 15.0f - 0.5f) * 0.75f;
                        const float c[3] = {alongX ? ac : cxw + side * off, alongX ? cyw + side * off : ac, z};
                        const float u[3] = {alongX ? s : 0, alongX ? 0 : s, 0};
                        const float v[3] = {alongX ? 0 : side * std::sin(tilt) * s, alongX ? side * std::sin(tilt) * s : 0,
                                            std::cos(tilt) * s};
                        m.card(c, u, v, ((hb >> 16) & 1) ? 0x4a7040 : 0x3d6535);
                    }
                }
                const uint32_t ht = hash2(idx * 11 + k, 77);
                const float c[3] = {alongX ? ac : cxw, alongX ? cyw : ac, top * 0.86f + (ht & 7) * 0.6f};
                const float u[3] = {alongX ? 8.0f : thick * 0.72f, alongX ? thick * 0.72f : 8.0f, 0};
                const float v[3] = {0, 0, 6.0f};
                m.card(c, u, v, 0x4b7340);
                const float v2[3] = {alongX ? 0 : 4.0f, alongX ? 4.0f : 0, 0};
                const float u2[3] = {alongX ? 9.0f : 0, alongX ? 0 : 9.0f, 0};
                m.card(c, u2, v2, 0x4b7340);
            }
        }
    }

    void appendCardboard() const {
        using namespace w3d;
        if (scanned("cardboard_box_01", x0, y0, 0, x1, y1, top)) return;
        m.box(x0, y0, 0, x1, y1, top, 0xc29a62, kPlastic);
        m.box(x0 - 0.3f, y0 - 0.3f, top * 0.5f - 2, x1 + 0.3f, y1 + 0.3f, top * 0.5f + 2, 0xd9c08a, kPlastic);   // packing tape
        seg(A0 - 0.3f, A1 + 0.3f, top - 0.1f, top + 0.4f, 0xe0c890, kPlastic, -(alongX ? (y1 - y0) : (x1 - x0)) * 0.4f);
    }

    void appendCooler() const {
        using namespace w3d;
        const float cr = std::min(x1 - x0, y1 - y0) * 0.36f;
        m.box(x0, y0, 0, x1, y1, top * 0.6f, 0xe6eaec, kPlastic);
        m.box(x0 + 1.5f, y0 + 1.5f, 0, x1 - 1.5f, y1 - 1.5f, 3, 0x9aa0a4, kPlastic);   // plinth
        m.box(cxw - 3, y0 - 0.5f, top * 0.34f, cxw + 3, y0 + 0.4f, top * 0.4f, 0x2a6ac8, kPlastic);   // cold tap
        m.box(cxw + 5, y0 - 0.5f, top * 0.34f, cxw + 11, y0 + 0.4f, top * 0.4f, 0xc83a2a, kPlastic);   // hot tap
        m.frustum(cxw, cyw, top * 0.6f, top * 0.64f, cr * 1.05f, cr * 1.05f, 16, 0xcfd4d8, kPlastic);   // collar
        m.cylinder(cxw, cyw, top * 0.64f, top * 0.86f, cr, 16, 0x6aa6e0, kGlass);
        m.ellipsoid(cxw, cyw, top * 0.86f, cr, cr, top * 0.1f, 14, 4, 0x6aa6e0, kGlass);   // rounded bottle shoulder
    }

    void appendWater() const {
        using namespace w3d;
        m.box(x0, y0, 0, x1, y1, std::max(2.0f, top), 0x3a7aa4, kWater);
    }

    void appendRock() const {
        using namespace w3d;
        if (game.isSlope(i)) {
            // A hill (#188): one smooth mound over its foot, from the foot ring; the inner rings draw nothing.
            if (game.hillBase(i)) {
                const int n = bal::HILL_GRID;
                std::vector<float> z = game.hillField(i, n);
                for (float& h : z) {
                    h *= kH;
                }
                m.heightfield(x0, y0, x1, y1, n, n, z.data(), 0x8c7a5e, kRockSoil);
            }
            return;
        }
        if (hgt >= 1.4f && top > 130 && std::max(x1 - x0, y1 - y0) > 250) {
            // The map's solid outer wall stays authoritative for collision. Its
            // visible cliff face uses a photographed, irregular rock mesh.
            const char* mountain = r.y == 0 ? "mountainside_n" :
                                   r.y + r.height == game.mapH ? "mountainside_s" :
                                   r.x == 0 ? "mountainside_w" :
                                   r.x + r.width == game.mapW ? "mountainside_e" : nullptr;
            if (mountain && worldmodel::append(m, game.assetsDir + "/models/world/" + mountain + ".mdl",
                                   x0, y0, 0, x1, y1, top, true)) return;
            // The perimeter collision is a continuous wall; render its long face as
            // overlapping crags with unequal peaks so the skyline is not a row of slabs.
            const bool xLong = x1 - x0 > y1 - y0;
            const float length = xLong ? x1 - x0 : y1 - y0;
            const int pieces = std::max(3, static_cast<int>(length / 125.0f));
            for (int k = 0; k < pieces; ++k) {
                const uint32_t h = hash2(idx * 41 + k, 127);
                const float a = static_cast<float>(k) / pieces;
                const float b = static_cast<float>(k + 1) / pieces;
                const float peak = top * (0.73f + ((h >> 8) & 255) / 255.0f * 0.44f);
                const uint32_t stone = (h & 1) ? 0xa5a39c : 0x979791;
                if (xLong) {
                    m.rock(x0 + length * a - 12, y0, 0, x0 + length * b + 12,
                           y1, peak, stone, kRockSoil, h, false);
                } else {
                    m.rock(x0, y0 + length * a - 12, 0, x1,
                           y0 + length * b + 12, peak, stone, kRockSoil, h, false);
                }
            }
            return;
        }
        if (tint == 7 && std::max(x1 - x0, y1 - y0) > 160 &&
            std::min(x1 - x0, y1 - y0) < 80) {
            // Earth banks are broken ridges, not one long tapered slab.
            const bool xLong = x1 - x0 > y1 - y0;
            const float length = xLong ? x1 - x0 : y1 - y0;
            const int pieces = std::max(3, static_cast<int>(length / 65.0f));
            for (int k = 0; k < pieces; k++) {
                const uint32_t h = hash2(idx * 23 + k, 67);
                const float a = static_cast<float>(k) / pieces;
                const float b = static_cast<float>(k + 1) / pieces;
                const float inset = 0.06f + ((h & 15) / 15.0f) * 0.06f;
                const float z = top * (0.73f + ((h >> 4) & 15) / 15.0f * 0.27f);
                if (xLong) {
                    m.rock(x0 + length * a - 4, y0 + (y1 - y0) * inset, 0,
                           x0 + length * b + 4, y1 - (y1 - y0) * inset, z,
                           (h & 1) ? 0x8f785c : 0xa48a66, kRockSoil, h, false);
                } else {
                    m.rock(x0 + (x1 - x0) * inset, y0 + length * a - 4, 0,
                           x1 - (x1 - x0) * inset, y0 + length * b + 4, z,
                           (h & 1) ? 0x8f785c : 0xa48a66, kRockSoil, h, false);
                }
            }
            return;
        }
        if ((tint & 7) < 6 && hgt >= 0.2f && top < 90 &&
            std::max(x1 - x0, y1 - y0) < 160) {
            const char* model = (idx & 3) == 0 ? "boulder_01" : (idx & 3) == 1 ? "rock_07" :
                                (idx & 3) == 2 ? "namaqualand_boulder_03" : "rock_moss_set_01";
            if (scanned(model, x0, y0, 0, x1, y1, top)) return;
        }
        // Collision stays rectangular; the visible mass has fractured sides and an uneven crown.
        // Walkable ledges retain a flat top at the collision height.
        static const uint32_t kStone[6] = {0xbab2a2, 0xa8a090, 0xc6bca8, 0x9a9488, 0xb4a68c, 0xccc4b4};
        const uint32_t h = hash2(idx, 77);
        const uint8_t tn = tint & 7;
        const uint32_t rgb = tn == 7 ? 0x9a7c54 : tn == 6 ? 0xbcb09a : kStone[tn % 6];
        m.rock(x0, y0, 0, x1, y1, top, rgb, kRockSoil, h, tn >= 6 || hgt < 0.7f);
    }

    void appendTree() const {
        using namespace w3d;
        if (tint & 4) {
            // Outdoor conifers: use the procedural pine/spruce models with continuous spiral crossed boughs
            // and organic bark up close; distant silhouettes use golden-angle crossed needle cards with no bare sticks.
            const float span = top * 0.27f;
            if (scanned((idx & 1) ? "conifer_01" : "conifer_02",
                        cxw - span, cyw - span, 0, cxw + span, cyw + span, top, false, idx & 3)) return;
            const float r = (x1 - x0) * 0.5f;
            const uint32_t bark = 0x5c4f41;
            m.frustum(cxw, cyw, 0, top * 0.09f, r * 1.32f, r * 0.88f, 10, bark, kBark);
            m.frustum(cxw, cyw, top * 0.08f, top * 0.94f, r * 0.88f, r * 0.12f, 10, bark, kBark);
            constexpr float kGolden = 2.3999632f;
            for (int k = 0; k < 34; k++) {
                const float t = k / 33.0f;
                const uint32_t b = hash2(idx * 37 + k, 149);
                const float height = top * (0.18f + t * 0.75f);
                const float reach = top * (0.24f - t * 0.18f) * (0.85f + ((b >> 6) & 31) / 100.0f);
                const float angle = k * kGolden + ((b & 31) / 31.0f - 0.5f) * 0.25f;
                const uint32_t leaf = (b & 1) ? 0x2e4835 : 0x3b5138;
                const float c[3] = {cxw + std::cos(angle) * reach * 0.45f,
                                    cyw + std::sin(angle) * reach * 0.45f, height};
                const float cw = reach * 0.52f, ch = reach * 0.46f;
                const float u[3] = {-std::sin(angle) * cw, std::cos(angle) * cw, 0};
                const float v[3] = {std::cos(angle) * ch * 0.9f, std::sin(angle) * ch * 0.9f, -ch * (0.28f - 0.35f * t)};
                m.card(c, u, v, leaf);
                const float u2[3] = {-std::sin(angle) * cw * 0.75f, std::cos(angle) * cw * 0.75f, ch * 0.38f};
                m.card(c, u2, v, leaf);
            }
            for (int s = 0; s < 3; s++) {
                const float ang = s * 1.0472f;
                const float c[3] = {cxw, cyw, top * 0.92f};
                const float u[3] = {std::cos(ang) * top * 0.06f, std::sin(ang) * top * 0.06f, 0};
                const float v[3] = {0, 0, top * 0.09f};
                m.card(c, u, v, 0x324d36);
            }
            return;
        }
        if (scanned(idx % 3 == 0 ? "jacaranda_tree" : idx % 3 == 1 ? "island_tree_02" :
                    "searsia_lucida",
                    cxw - top * 0.65f, cyw - top * 0.5f, 0,
                    cxw + top * 0.65f, cyw + top * 0.5f, top, idx % 3 == 2)) return;
        // A real tree: a bark trunk flaring at the roots and tapering as it rises (with a slight lean),
        // limbs reaching up and out, and a crown of leaf clusters at their ends, see-through and ragged at
        // the edge. Only the trunk blocks.
        const uint32_t h = hash2(idx, 91);
        auto fr = [h](int sh) { return ((h >> sh) & 255) / 255.0f; };
        const float r = (x1 - x0) * 0.5f;
        const uint32_t bark = 0x8a7a68;
        const float lean = (fr(0) - 0.5f) * r * 0.3f, leanY = (fr(8) - 0.5f) * r * 0.3f;   // (inside its square)
        const float trunkTop = top * (0.5f + 0.12f * fr(16));
        m.frustum(cxw, cyw, 0, top * 0.05f, r * 1.45f, r * 1.05f, 12, bark, kBark);   // root flare
        {
            const float p0[3] = {cxw, cyw, top * 0.04f}, p1[3] = {cxw + lean * 0.5f, cyw + leanY * 0.5f, trunkTop * 0.55f};
            const float p2[3] = {cxw + lean, cyw + leanY, trunkTop};
            m.limb(p0, p1, r * 1.05f, r * 0.85f, 12, bark, kBark);
            m.limb(p1, p2, r * 0.85f, r * 0.6f, 10, bark, kBark);
        }
        static const uint32_t kLeaf[4] = {0x334c31, 0x3c5335, 0x344932, 0x43583a};
        const uint32_t leaf = kLeaf[tint & 3];
        const float cr = r * (3.6f + fr(24) * 1.4f);   // the crown's radius (as before)
        const float crownZ = top * 0.7f;
        // A dark inner mass so the crown is never empty in the middle (smaller than the leaves round it).
        m.ellipsoid(cxw + lean, cyw + leanY, crownZ, cr * 0.55f, cr * 0.55f, top * 0.16f, 9, 5,
                    (leaf & 0xfcfcfc) >> 1, kLeaves);
        const int limbs = 5 + static_cast<int>(h % 3);
        for (int k = 0; k < limbs; k++) {
            const uint32_t hk = hash2(idx * 13 + k, 57);
            const float a = 6.2831853f * (k + ((hk & 255) / 255.0f) * 0.6f) / limbs;
            const float z0 = trunkTop * (0.62f + 0.38f * (((hk >> 8) & 255) / 255.0f));
            const float reach = cr * (0.65f + 0.3f * (((hk >> 16) & 255) / 255.0f));
            const float bx = cxw + lean * z0 / trunkTop, by = cyw + leanY * z0 / trunkTop;
            const float p0[3] = {bx, by, z0};
            const float p1[3] = {bx + std::cos(a) * reach, by + std::sin(a) * reach,
                                 z0 + top * (0.14f + 0.12f * (((hk >> 24) & 255) / 255.0f))};
            m.limb(p0, p1, r * 0.42f, r * 0.12f, 6, bark, kBark);
            leafCluster(m, p1[0], p1[1], p1[2], cr * 0.45f, cr * 0.32f, 9, idx * 31 + k * 101, leaf, cxw, cyw,
                        cr * 1.1f, 150.0f);
        }
        // Carry the main stem through the centres of both crown clusters.
        const float stem[3] = {cxw + lean, cyw + leanY, trunkTop};
        const float tip[3] = {cxw + lean, cyw + leanY, crownZ + top * .14f};
        m.limb(stem, tip, r * .46f, r * .12f, 6, bark, kBark);
        // The crown's top and middle.
        leafCluster(m, cxw + lean, cyw + leanY, crownZ + top * 0.14f, cr * 0.55f, cr * 0.34f, 12, idx * 97, leaf,
                    cxw, cyw, cr * 1.1f, 150.0f);
        leafCluster(m, cxw + lean, cyw + leanY, crownZ, cr * 0.75f, cr * 0.3f, 12, idx * 89 + 5, leaf, cxw, cyw,
                    cr * 1.1f, 150.0f);
    }

    bool appendWarehouseBays() const {
        // Repeated bays share a low-detail shelf model to limit geometry along a whole aisle.
        const float run = A1 - A0;
        const int bays = std::max(1, static_cast<int>(std::round(run / 155)));
        const std::string dir = game.assetsDir + "/models/world/";
        const std::string shelf = dir + "steel_frame_shelves_01.mdl";
        for (int bay = 0; bay < bays; ++bay) {
            const float a = A0 + run * bay / bays, b = A0 + run * (bay + 1) / bays;
            auto model = [&](const std::string& path, float start, float end, float inset, float z, float height) {
                return worldmodel::append(m, path, alongX ? start : x0 + inset, alongX ? y0 + inset : start, z,
                                          alongX ? end : x1 - inset, alongX ? y1 - inset : end, z + height, true);
            };
            if (!model(shelf, a, b, 0, 0, top)) return false;
            // Deck heights measured from the shelf model. Leave at least two levels open per bay.
            const uint32_t h = hash2(idx, bay);
            const char* cargo[] = {"cardboard_box_01.mdl", "plastic_crate_01.mdl", "wooden_crate_01.mdl"};
            for (int slot = 0; slot < 2; ++slot) {
                const int deck = slot * 2 + ((h >> slot) & 1);
                const float left = a + (b - a) * (0.10f + 0.32f * ((h >> (slot + 2)) & 1));
                model(dir + cargo[(h / (slot + 1)) % 3], left, left + (b - a) * 0.34f,
                      (alongX ? y1 - y0 : x1 - x0) * 0.12f, top * (0.05f + deck * 0.238f), top * 0.16f);
            }
        }
        return true;
    }

    void appendRack() const {
        using namespace w3d;
        if (std::max(x1 - x0, y1 - y0) < 200 &&
            scanned((idx & 3) == 0 ? "steel_frame_shelves_01" :
                    (idx & 1) ? "steel_frame_shelves_02" : "worn_metal_rack",
                    x0, y0, 0, x1, y1, top)) return;
        const bool warehouseRow = A1 - A0 >= 200 && game.zoneAt(cxw, cyw) == ZoneType::Warehouse;
        const float dx = cxw - static_cast<float>(game.player.x), dy = cyw - static_cast<float>(game.player.y);
        if (warehouseRow && (worldmodel::recordingPlacements() || dx * dx + dy * dy < 700 * 700) && appendWarehouseBays()) return;
        const float post = 6;
        const uint32_t postColor = warehouseRow ? 0x89674a : 0xd8781e;
        const uint32_t beamColor = warehouseRow ? 0x546372 : 0x2c56a6;
        for (int c = 0; c < 4; c++) {
            const float px = (c & 1) ? x1 - post : x0, py = (c & 2) ? y1 - post : y0;
            m.box(px, py, 0, px + post, py + post, top, postColor, kPlastic);
        }
        // Middle uprights every 170 units along.
        for (float a = A0 + 170; a < A1 - 40; a += 170) {
            seg(a, a + post, 0, top, postColor, kPlastic, 0);
        }
        const int levels = 4;
        for (int lv = 0; lv < levels; lv++) {
            const float z = lv * top / levels + 8;
            seg(A0, A1, z - 4, z, beamColor, kPlastic);
            seg(A0 + 2, A1 - 2, z, z + 1, 0x9a7a52, kPlanks, -1);
            // Cartons on the shelf.
            for (float a = A0 + 8; a < A1 - 50; a += 52) {
                const uint32_t hb = hash2(static_cast<int>(a), lv * 31 + idx);
                if ((hb & 3) == 0) {
                    continue;
                }
                const float bh = (top / levels - 14) * (0.55f + 0.4f * ((hb >> 4) & 7) / 7.0f);
                const float inset = 3 + static_cast<float>((hb >> 8) & 3);
                seg(a, a + 44, z + 1, z + 1 + bh, 0xbc9460, kPlastic, -inset);
                if (warehouseRow)
                    seg(a + 19, a + 25, z + 1, z + 1.3f + bh, 0xd9c08a, kPlastic, 0.3f - inset);
            }
        }
    }

    void append() const {
        appendPerimeter();
        switch (game.wallMat[i]) {
            case WallMat::Concrete:
            case WallMat::Brick:
            case WallMat::Plaster: appendFacade(); break;
            case WallMat::Container: appendContainer(); break;
            case WallMat::Crate: appendCrate(); break;
            case WallMat::Car: appendCar(); break;
            case WallMat::Sandbag: appendSandbag(); break;
            case WallMat::Desk: appendDesk(); break;
            case WallMat::Planter: appendPlanter(); break;
            case WallMat::Barrier: appendBarrier(); break;
            case WallMat::Lamp: appendLamp(); break;
            case WallMat::Barrel: appendBarrel(); break;
            case WallMat::Dumpster: appendDumpster(); break;
            case WallMat::Hedge: appendHedge(); break;
            case WallMat::Cardboard: appendCardboard(); break;
            case WallMat::Cooler: appendCooler(); break;
            case WallMat::Water: appendWater(); break;
            case WallMat::Rock: appendRock(); break;
            case WallMat::Tree: appendTree(); break;
            case WallMat::Rack: appendRack(); break;
        }
    }
};

void Game::appendWorldWall(w3d::MeshData& m, size_t i, int hiddenUpper) const {
    if (wallHeight[i] <= 0 || (wallTint[i] & kTintVoid)) return;
    const size_t first = m.v.size();
    if (wallMat[i] == WallMat::Tree || wallMat[i] == WallMat::Hedge) {
        // From the cache when this wall built the same mesh before (see foliageCache_). A tree's detail band follows
        // WallMeshBuilder::scanned: near, the cheaper scan past 350 units, the built-in mesh past 1000.
        const IRect& r = walls[i];
        int band = 0;
        const bool isBush = wallMat[i] == WallMat::Hedge && wallTint[i] == 1;
        if (wallMat[i] == WallMat::Tree || isBush) {
            const float dx = (r.x + r.x + r.width) * 0.5f - static_cast<float>(player.x);
            const float dy = (r.y + r.y + r.height) * 0.5f - static_cast<float>(player.y);
            const float d2 = dx * dx + dy * dy;
            band = d2 > 1000.0f * 1000.0f ? 2 : d2 > 350.0f * 350.0f ? 1 : 0;
        }
        if ((wallMat[i] == WallMat::Tree || (isBush && band < 2)) && worldmodel::recordingPlacements()) {
            // An instanced tree, or a near bush, is a scanned model the renderer places itself: the build must run to
            // record it.
            WallMeshBuilder{*this, m, i, hiddenUpper}.append();
            return;
        }
        if (foliageCache_.size() <= i) foliageCache_.resize(walls.size());
        FoliageChunk& c = foliageCache_[i];
        const bool same = c.r.x == r.x && c.r.y == r.y && c.r.width == r.width && c.r.height == r.height
                          && c.tint == wallTint[i] && c.height == wallHeight[i] && c.mat == static_cast<int>(wallMat[i])
                          && c.band == band && c.hidden == hiddenUpper;
        if (same) {
            const uint32_t base = static_cast<uint32_t>(first);
            m.v.insert(m.v.end(), c.v.begin(), c.v.end());
            m.idx.reserve(m.idx.size() + c.idx.size());
            for (uint32_t k : c.idx) m.idx.push_back(base + k);
            return;
        }
        const size_t firstIdx = m.idx.size();
        WallMeshBuilder{*this, m, i, hiddenUpper}.append();
        c.r = r;
        c.tint = wallTint[i];
        c.height = wallHeight[i];
        c.mat = static_cast<int>(wallMat[i]);
        c.band = band;
        c.hidden = hiddenUpper;
        c.v.assign(m.v.begin() + static_cast<std::ptrdiff_t>(first), m.v.end());
        c.idx.clear();
        c.idx.reserve(m.idx.size() - firstIdx);
        for (size_t k = firstIdx; k < m.idx.size(); ++k) c.idx.push_back(m.idx[k] - static_cast<uint32_t>(first));
        return;   // (a tree or hedge is never a slope or a stair tread)
    }
    const IRect& r = walls[i];
    if (wallTint[i] & kTintStep) {
        for (const Stair& st : stairs) {
            if (!st.up || !st.rect.contains(r.x + r.width / 2, r.y + r.height / 2)) continue;
            // Subdivide the eight scenery blocks only. The player and AI follow the same continuous ramp.
            const bool alongX = st.rect.width > st.rect.height;
            const float a = alongX ? r.x : r.y, c = alongX ? r.y : r.x;
            const float run = (alongX ? r.width : r.height) * 0.5f;
            const float width = alongX ? r.height : r.width;
            const float top = wallHeight[i] * kH, rise = kH / 16;
            auto slab = [&](float lo, float hi, float bottom, float z, uint32_t colour, w3d::Mat mat) {
                if (alongX) m.box(lo, c, bottom, hi, c + width, z, colour, mat);
                else m.box(c, lo, bottom, c + width, hi, z, colour, mat);
            };
            for (int k = 0; k < 2; ++k) {
                const float edge = a + k * run, z = top - (1 - k) * rise;
                slab(edge, edge + run, 0, z - 1, 0x908e88, w3d::kConcrete);
                slab(edge + 2, edge + run, z - 1, z, 0xb6b2a8, w3d::kConcrete);
                slab(std::max(edge - 0.5f, float(alongX ? st.rect.x : st.rect.y)), edge + 2,
                     z - 1, z, 0x555854, w3d::kRubber);
            }
            for (size_t j = first; j < m.v.size(); ++j) m.v[j].paintSurface = w3d::PaintSurface::Floor;
            // Rail sections meet on the original block boundaries. Keep them inside the well
            // so the adjacent floor mesh retains them when clipping its ceiling.
            for (float side : {c + 3, c + width - 3}) {
                const float end = a + 2 * run;
                const float p[] = {alongX ? a : side, alongX ? side : a, top - 2 * rise + 58};
                const float q[] = {alongX ? end : side, alongX ? side : end, top + 58};
                m.limb(p, q, 1.6f, 1.6f, 8, 0x666961, w3d::kPlastic);
                const float post = a + run * 0.5f;
                m.cylinder(alongX ? post : side, alongX ? side : post, top - rise, top - 1.5f * rise + 58,
                           1.1f, 6, 0x525550, w3d::kPlastic);
            }
            return;
        }
    }
    WallMeshBuilder{*this, m, i, hiddenUpper}.append();
    if (isSlope(i))
        for (size_t j = first; j < m.v.size(); ++j) m.v[j].paintSurface = w3d::PaintSurface::Floor;
}

void Game::appendWorldOpenings(w3d::MeshData& m, int hiddenUpper) const {
    using namespace w3d;
    // Paint distant windows from the upstairs walls, including those spanning a ground-floor doorway.
    if (curLevel == 0 && levelKind == 0) {
        for (const UpperFacadeRow& facade : upperFacadeRows_) {
            if (facade.level == hiddenUpper || (otherDz > 0 && facade.level == otherLevel)) continue;
            const IRect& w = facade.wall;
            if (upperDrawnOver(w.x + w.width * 0.5, w.y + w.height * 0.5)) continue;
            const bool alongX = w.width >= w.height;
            auto strip = [&](float a, float b, float z0, float z1, float grow, uint32_t color, Mat mat, float glow = 0) {
                m.box(alongX ? a : w.x - grow, alongX ? w.y - grow : a, z0,
                      alongX ? b : w.x + w.width + grow, alongX ? w.y + w.height + grow : b, z1, color, mat, glow);
            };
            const float bottom = kH * (1 + windows::kLow), top = kH * (1 + windows::kHigh);
            for (int k = 0; k < facade.row.count; ++k) {
                if (!facade.row.has(k)) continue;
                const float a = facade.row.windowStart(k), b = a + windows::kWidth, mid = (a + b) / 2;
                const float glow = envLook.lampsOn && (hash2(k, w.x + w.y) & 1) ? 0.5f : 0;
                strip(a - 4, b + 4, bottom - 5, bottom, 4, 0xd6d0c4, kConcrete);
                strip(a + windows::kFrame, b - windows::kFrame, bottom, top, 1, glow ? 0xffd28a : 0x677574, kGlass, glow);
                strip(a, a + windows::kFrame, bottom, top, 1.5f, 0xece8e0, kPlastic);
                strip(b - windows::kFrame, b, bottom, top, 1.5f, 0xece8e0, kPlastic);
                strip(mid - 3, mid + 3, bottom, top, 1.5f, 0xece8e0, kPlastic);
            }
        }
    }
    // The gutter carried across a doorway or an opening in a building's facade: on the open-air face of the
    // neighbouring wall, under its coping, so the gutter does not stop either side of the gap.
    auto gutterAcross = [&](const IRect& gap, bool alongX, size_t wi) {
        const int face = outdoorFace(wi);
        const WallMeshBuilder wall{*this, m, wi, hiddenUpper};
        if (face == 0 || ((wall.tint & kTintStorey) && !wall.storey)) {
            return;
        }
        const IRect& w = walls[wi];
        const float top = wall.top;
        const float side = face > 0 ? 1.0f : -1.0f;
        const float f = static_cast<float>(alongX ? (face > 0 ? w.y + w.height : w.y) : (face > 0 ? w.x + w.width : w.x));
        const float a0 = static_cast<float>(alongX ? gap.x : gap.y), a1 = static_cast<float>(alongX ? gap.x + gap.width : gap.y + gap.height);
        auto bar = [&](float z0, float z1, float d0, float d1, uint32_t c) {
            const float e0 = std::min(f + side * d0, f + side * d1), e1 = std::max(f + side * d0, f + side * d1);
            if (alongX) {
                m.box(a0, e0, z0, a1, e1, z1, c, kPlastic);
            } else {
                m.box(e0, a0, z0, e1, a1, z1, c, kPlastic);
            }
        };
        bar(top - 10, top - 5, 0, 5, 0x55595e);
        bar(top - 7, top - 5, 5, 6, 0x6a6e72);
    };

    // ---- every doorway (the leaves move, see buildDynamicMesh): the wall over it in the neighbouring wall's own
    // material and colour, a stone lintel over it on a street face of brick or concrete, a threshold, and a casing
    // round the opening (two jambs and a head standing proud of both faces, lining the reveals).
    for (const Door& d : doors) {
        const IRect dr{static_cast<int>(d.x), static_cast<int>(d.y), static_cast<int>(d.w), static_cast<int>(d.h)};   // (closed)
        const bool alongX = d.w > d.h;
        const int cx = dr.x + dr.width / 2, cy = dr.y + dr.height / 2;
        const int probe[2][2] = {{alongX ? dr.x - 6 : cx, alongX ? cy : dr.y - 6},
                                 {alongX ? dr.x + dr.width + 6 : cx, alongX ? cy : dr.y + dr.height + 6}};
        int nb = -1;
        for (const auto& pr : probe) {
            const int wi = wallAt(pr[0], pr[1], 0.99);
            if (wi >= 0 && (wallMat[static_cast<size_t>(wi)] == WallMat::Brick || wallMat[static_cast<size_t>(wi)] == WallMat::Concrete
                            || wallMat[static_cast<size_t>(wi)] == WallMat::Plaster)) {
                nb = wi;
                break;
            }
        }
        const DoorwayLook look = doorwayLook(d.sealed, nb);
        const float x0 = static_cast<float>(d.x), y0 = static_cast<float>(d.y);
        const float x1 = static_cast<float>(d.x + d.w), y1 = static_cast<float>(d.y + d.h);
        m.box(x0, y0, kDoorH, x1, y1, kH, look.rgb, look.mat);
        // In an outside wall the panel over the door is plastered on the room side like the rest of that wall's
        // inside (its skin stops at the doorway), not left in the street's brick (#412).
        if (nb >= 0 && look.mat != kPlaster) {
            const int face = outdoorFace(static_cast<size_t>(nb));
            if (face != 0) {
                const float c0 = alongX ? y0 : x0, c1 = alongX ? y1 : x1;
                const float room = face > 0 ? c0 - 24 : c1 + 24;   // a point in the room beside the doorway
                const float ax = alongX ? (x0 + x1) * 0.5f : room, ay = alongX ? room : (y0 + y1) * 0.5f;
                if (zoneAt(ax, ay) != ZoneType::Warehouse && !outdoor(zoneAt(ax, ay))) {
                    const float s0 = face > 0 ? c0 - 0.3f : c1, s1 = face > 0 ? c0 : c1 + 0.3f;
                    if (alongX) m.box(x0, s0, kDoorH, x1, s1, kH, roomPaint(wallTint[static_cast<size_t>(nb)]), kPlaster);
                    else m.box(s0, y0, kDoorH, s1, y1, kH, roomPaint(wallTint[static_cast<size_t>(nb)]), kPlaster);
                }
            }
        }
        if (!d.sealed) {
            // (along, across) to world: a box spanning a0..a1 along the doorway, e0..e1 across it.
            auto put = [&](float a0, float a1, float e0, float e1, float z0, float z1, uint32_t c, Mat mt) {
                if (alongX) m.box(a0, e0, z0, a1, e1, z1, c, mt);
                else m.box(e0, a0, z0, e1, a1, z1, c, mt);
            };
            const float A0 = alongX ? x0 : y0, A1 = alongX ? x1 : y1, c0 = alongX ? y0 : x0, c1 = alongX ? y1 : x1;
            const float w = kDoorCasingW, p = kDoorCasingProud;
            put(A0 - w, A0 + 0.5f, c0 - p, c1 + p, 0, kDoorH - 0.5f, look.trim, look.trimMat);       // jambs
            put(A1 - 0.5f, A1 + w, c0 - p, c1 + p, 0, kDoorH - 0.5f, look.trim, look.trimMat);
            put(A0 - w, A1 + w, c0 - p, c1 + p, kDoorH - 0.5f, kDoorH + w, look.trim, look.trimMat);   // head
            // Stepped architrave, with a dark stop recessed behind the casing.
            put(A0 - w - 1, A0 - 1, c0 - 2, c1 + 2, 0, kDoorH + 1, look.trim, look.trimMat);
            put(A1 + 1, A1 + w + 1, c0 - 2, c1 + 2, 0, kDoorH + 1, look.trim, look.trimMat);
            put(A0 - w - 1, A1 + w + 1, c0 - 2, c1 + 2, kDoorH + 1, kDoorH + w + 1, look.trim, look.trimMat);
            put(A0 + 0.5f, A0 + 1.5f, c0, c1, 0, kDoorH, 0x433c34, kPlastic);
            put(A1 - 1.5f, A1 - 0.5f, c0, c1, 0, kDoorH, 0x433c34, kPlastic);
            put(A0 + 0.5f, A1 - 0.5f, c0 - p, c1 + p, 0, 0.6f, 0x8a8478, kConcrete);   // threshold
            const int face = nb >= 0 && look.mat != kPlaster ? outdoorFace(static_cast<size_t>(nb)) : 0;
            if (face != 0) {
                const float f = face > 0 ? c1 + p : c0 - p - 1.5f;
                put(A0 - w - 5, A1 + w + 5, f, f + 1.5f, kDoorH + w, kDoorH + w + 6,
                    look.mat == kBrick ? 0xb8b0a2 : 0xd6d0c4, kConcrete);   // lintel
            }
        }
        // In a two-storey facade the storey above the doorway is the neighbouring wall's.
        for (const auto& pr : probe) {
            const int wi = wallAt(pr[0], pr[1], 0.99);
            if (wi >= 0 && WallMeshBuilder{*this, m, static_cast<size_t>(wi), hiddenUpper}.storey) {
                Mat mat;
                uint32_t rgb;
                wallLook(static_cast<size_t>(wi), mat, rgb);
                m.box(x0, y0, kH, x1, y1, 2 * kH, rgb, mat);
                break;
            }
        }
        for (const auto& pr : probe) {
            const int wi = wallAt(pr[0], pr[1], 0.99);
            if (wi >= 0) {
                gutterAcross(dr, alongX, static_cast<size_t>(wi));
                break;
            }
        }
    }

    // ---- the wall over every doorless opening: without it the gap runs to the roof and the building looks
    // as if a piece of its wall were missing. The neighbouring wall is carried across (two storeys of it on a
    // two-storey facade).
    for (const IRect& r : arches) {
        const bool alongX = r.width > r.height;
        const int cx = r.x + r.width / 2, cy = r.y + r.height / 2;
        const int probe[2][2] = {{alongX ? r.x - 6 : cx, alongX ? cy : r.y - 6},
                                 {alongX ? r.x + r.width + 6 : cx, alongX ? cy : r.y + r.height + 6}};
        for (const auto& pr : probe) {
            const int wi = wallAt(pr[0], pr[1], 0.99);
            if (wi < 0) {
                continue;
            }
            Mat mat;
            uint32_t rgb;
            wallLook(static_cast<size_t>(wi), mat, rgb);
            const float top = WallMeshBuilder{*this, m, static_cast<size_t>(wi), hiddenUpper}.storey ? 2 * kH : kH;
            m.box(static_cast<float>(r.x), static_cast<float>(r.y), kH * 0.78f, static_cast<float>(r.x + r.width),
                  static_cast<float>(r.y + r.height), top, rgb, mat);
            gutterAcross(r, alongX, static_cast<size_t>(wi));
            break;
        }
    }
}
