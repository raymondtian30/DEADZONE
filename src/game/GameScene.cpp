#include <algorithm>
#include <cmath>

#include "core/Parallel.h"
#include "game/Game.h"
#include "gfx/Canvas.h"

using namespace cfg;

namespace {

bool plainConcreteSeams(WallMat m) {
    return m == WallMat::Concrete || m == WallMat::Plaster;
}

} // namespace

// ============================================================
// FRAME
// ============================================================

void Game::render(Canvas& g) {
    renderScene(g);
    applyVignette(g);
    drawHUD(g);
}

// ============================================================
// SCENE
// ============================================================

void Game::renderScene(Canvas& g) {
    const Affine sceneTransform = g.getTransform();

    int horizon = static_cast<int>(cameraHorizon());
    horizon = std::max(-HEIGHT, std::min(HEIGHT * 2, horizon));

    // Lean = real eye offset (leanEyeX/Y) + camera roll about the centre.
    if (leanRoll() != 0) {
        // Clear any sliver exposed at the corners by the roll.
        g.setColor(pal::ScopeBlack);
        g.fillRect(0, 0, WIDTH, HEIGHT);
    }
    applyLeanRoll(g);

    // The world pass (floor, ceiling, walls, doors) is rendered on the CPU
    // into worldPx, uploaded once, and drawn through the lean transform.
    renderWorldPixels(horizon);
    g.drawPixels(worldRgba.data(), WIDTH, HEIGHT, leanRoll() != 0);

    // Fine blue haze at the vanishing point hides the transition between
    // distant panels and geometry and gives the space volume.
    int hazeTop = std::max(0, horizon - 46);
    int hazeBottom = std::min(HEIGHT, horizon + 78);
    g.fillVerticalGradient(0, hazeTop, WIDTH, std::max(1, hazeBottom - hazeTop),
                           RGBA(28, 48, 68, 0), RGBA(80, 112, 132, 34));

    drawThirdPersonPlayer(g);
    drawEnemies(g);
    drawDoorHints(g);
    drawTracers(g);
    drawGrenades(g);
    drawParticles(g);

    g.setTransform(sceneTransform);
}

void Game::renderWorldPixels(int horizon) {
    const Vec2 e = eye();
    renderGroundAndCeiling(horizon, e.x, e.y);

    // Each ray owns its own screen columns and zbuffer slot, so the wall
    // pass splits cleanly across threads.
    const double fov = viewFov();
    parallelFor(0, NUM_RAYS, [&](int begin, int end) {
        for (int i = begin; i < end; i++) {
            drawWallColumn(i, horizon, e.x, e.y, fov);
        }
    });

    // 0x00RRGGBB -> RGBA8 bytes (0xAABBGGRR on little-endian) for upload.
    const uint32_t* src = worldPx.data();
    uint32_t* dst = worldRgba.data();
    parallelFor(0, HEIGHT, [&](int yBegin, int yEnd) {
        for (int i = yBegin * WIDTH; i < yEnd * WIDTH; i++) {
            uint32_t c = src[i];
            dst[i] = 0xFF000000u | ((c & 0xFFu) << 16) | (c & 0xFF00u) | ((c >> 16) & 0xFFu);
        }
    });
}

void Game::drawWallColumn(int i, int horizon, double ex, double ey, double fov) {
    uint32_t* px = worldPx.data();

    int sx = i * WIDTH / NUM_RAYS;
    int stripWidth = std::max(1, (i + 1) * WIDTH / NUM_RAYS - sx);

    double rayAngle = player.angle - fov / 2 + (i / static_cast<double>(NUM_RAYS)) * fov;
    RayHit hit = raycast(ex, ey, rayAngle, VIEW_DIST);

    double correctedDistance = std::max(1.0, hit.dist * std::cos(rayAngle - player.angle));
    zbuffer[i] = correctedDistance;

    // Calibrated: walls fill ~100% of screen height at ~360 world units
    // (see WALL_SCALE). Doors/enemies use this same projection.
    int wallHeight = static_cast<int>(HEIGHT * WALL_SCALE / (correctedDistance + 1));

    int xa = sx;
    int xb = std::min(WIDTH, sx + stripWidth);

    // Doors are drawn in the same world-space pass as walls.
    if (hit.door >= 0) {
        int doorH = static_cast<int>(wallHeight * 0.68);
        int dsy = horizon + wallHeight / 2 - doorH;
        int shadeV = std::max(80, std::min(200, static_cast<int>(180 * (1 - correctedDistance / FOG_DIST)) + 40));
        uint32_t darkRgb = static_cast<uint32_t>(shadeRgb(pal::DoorDark, shadeV - 30));
        uint32_t mainRgb = static_cast<uint32_t>(shadeRgb(pal::DoorWood, shadeV));

        int mainTop = dsy + doorH / 8;
        int mainBot = mainTop + doorH * 6 / 8;
        const Door& door = doors[hit.door];
        double along = door.w > door.h
                ? hit.hx - static_cast<int>(door.x + door.slideX * door.open01)
                : hit.hy - static_cast<int>(door.y + door.slideY * door.open01);
        double length = door.w > door.h ? door.w : door.h;
        bool plankSeam = static_cast<int>(along * 4 / length) != static_cast<int>((along + 2) * 4 / length);

        int y0 = std::max(0, dsy);
        int y1 = std::min(HEIGHT, dsy + doorH);
        for (int y = y0; y < y1; y++) {
            uint32_t c = (y >= mainTop && y < mainBot && !plankSeam) ? mainRgb : darkRgb;
            int row = y * WIDTH;
            for (int x = xa; x < xb; x++) {
                px[row + x] = c;
            }
        }
        return;
    }

    if (hit.idx < 0) {
        return;
    }

    int sy = horizon - wallHeight / 2;

    // Much softer lighting.
    int brightness = std::max(70, std::min(190, static_cast<int>(170 * (1 - correctedDistance / FOG_DIST)) + 35));

    // Texture along the face the ray actually struck. (The Java build chose
    // by wall orientation, which smeared one texel across short end caps.)
    const IRect& wall = walls[hit.idx];
    double toX = std::min(std::fabs(hit.hx - wall.x), std::fabs(hit.hx - (wall.x + wall.width)));
    double toY = std::min(std::fabs(hit.hy - wall.y), std::fabs(hit.hy - (wall.y + wall.height)));
    bool xFace = toX < toY;
    double texturePosition = xFace ? hit.hy : hit.hx;

    int pattern = (static_cast<int>(texturePosition) / 30) % 6;
    if (pattern < 0) {
        pattern += 6;
    }
    RGBA base = pattern == 0 || pattern == 5 ? pal::WallDark : pattern == 3 ? pal::WallLight : pal::Wall;

    // Soft fog with distance so far walls melt into the dark.
    double fog = std::max(0.0, std::min(1.0, correctedDistance / FOG_DIST));
    int fogA = static_cast<int>(fog * 110);

    // Side shading + fog blended into one body colour.
    double lit = brightness / 255.0;
    if (xFace) {
        lit *= 230.0 / 255.0;
    }
    // Sky-lit outdoor faces read brighter, the warehouse a touch gloomier.
    {
        double ca = std::cos(rayAngle);
        double sa = std::sin(rayAngle);
        ZoneType z = zoneAt(hit.hx - ca * 8, hit.hy - sa * 8);
        lit *= outdoor(z) ? 1.12 : z == ZoneType::Warehouse ? 0.92 : 1.0;
    }
    double keep = 1.0 - fogA / 255.0;
    int cr = clamp255(static_cast<int>(base.r * lit * keep + 10 * (1 - keep)));
    int cg = clamp255(static_cast<int>(base.g * lit * keep + 10 * (1 - keep)));
    int cb = clamp255(static_cast<int>(base.b * lit * keep + 14 * (1 - keep)));

    // Top highlight (ceiling light catching the wall top) and bottom
    // contact shadow ground the walls in the room.
    int hlH = std::max(1, wallHeight / 14);
    int shH = std::max(2, wallHeight / 8);
    int hlA = static_cast<int>(46 * (1 - fog));
    int shA = static_cast<int>(80 * (1 - fog * 0.5));

    // A little coarse aggregate keeps the procedural fallback material
    // from looking flat up close.
    int grit = static_cast<int>((materialNoise(static_cast<int>(hit.hx * 0.35),
                                               static_cast<int>(hit.hy * 0.35)) >> 27) & 15) - 7;
    cr = clamp255(cr + grit);
    cg = clamp255(cg + grit);
    cb = clamp255(cb + grit);
    uint32_t bodyC = static_cast<uint32_t>((cr << 16) | (cg << 8) | cb);
    uint32_t hlC = static_cast<uint32_t>(mixRgb(cr, cg, cb, 255, 240, 200, hlA));
    uint32_t shC = static_cast<uint32_t>(mixRgb(cr, cg, cb, 0, 0, 0, shA));

    // Panel seams every ~90 world units sell the scale.
    bool seam = plainConcreteSeams(wallMat[hit.idx]) && static_cast<int>(texturePosition / 90) % 2 == 0;

    int hlEnd = sy + hlH;
    int shStart = sy + wallHeight - shH;
    int y0 = std::max(0, sy);
    int y1 = std::min(HEIGHT, sy + wallHeight);
    int m1 = std::max(y0, std::min(y1, hlEnd));
    int m2 = std::max(m1, std::min(y1, shStart));

    const bool textured = !wallTexture.empty();
    const bool plainConcrete = wallMat[hit.idx] == WallMat::Concrete;
    int texU = textured ? floorMod(static_cast<int>(texturePosition * 1.35), wallTexture.width) : 0;

    for (int y = y0; y < y1; y++) {
        uint32_t c;
        if (!textured && plainConcrete) {
            c = y < m1 ? hlC : y < m2 ? bodyC : shC;
        } else {
            // y is within [sy, sy + wallHeight), so texV is already in range.
            int texV = textured ? static_cast<int>(static_cast<long long>(y - sy) * wallTexture.height / wallHeight) : 0;
            double v01 = (y - sy) / static_cast<double>(wallHeight);
            int albedo = materialRgb(hit.idx, xFace, texturePosition, v01, texU, texV);
            c = static_cast<uint32_t>(texturedWallRgb(albedo, lit, fog, y < m1, y >= m2));
        }
        int row = y * WIDTH;
        for (int x = xa; x < xb; x++) {
            px[row + x] = seam && x == sx ? static_cast<uint32_t>(mixPacked(static_cast<int>(c), 0, 0, 0, 35)) : c;
        }
    }
}

// ============================================================
// SPRITES
// ============================================================

void Game::drawParticles(Canvas& g) const {
    const Vec2 e = eye();
    for (const Particle& p : particles) {
        double d = std::hypot(p.x - e.x, p.y - e.y);
        if (d < 20) {
            continue;
        }
        int sx;
        double depth;
        if (!worldToScreen(p.x, p.y, sx, depth) || occluded(sx, depth)) {
            continue;
        }
        int y = projectHeight(std::max(1.0, depth), p.height01).y;
        double f = 1.0 - p.age / std::max(0.01, p.life);
        f = std::max(0.0, std::min(1.0, f));
        double scale = std::max(0.4, std::min(1.8, 420.0 / (d + 150)));
        int sz = std::max(1, static_cast<int>(p.size * scale * (0.5 + f * 0.5)));
        int alpha = static_cast<int>(200 * f) + 20;
        g.setColor(p.color.withAlpha(std::min(255, alpha)));
        g.fillOval(sx - sz / 2, y - sz / 2, sz, sz);
    }
}

// Simple but properly projected operator model for the shoulder camera. It
// uses the same wall-height projection and z-buffer as enemies, so it stands
// on the floor and disappears behind cover.
void Game::drawThirdPersonPlayer(Canvas& g) const {
    if (!thirdPerson) {
        return;
    }
    const Vec2 e = eye();
    double distance = std::hypot(player.x - e.x, player.y - e.y);
    int screenX;
    double depth;
    if (!worldToScreen(player.x, player.y, screenX, depth) || distance < 30 || occluded(screenX, depth)) {
        return;
    }

    double wallH = std::min(HEIGHT * 2.0, HEIGHT * WALL_SCALE / std::max(1.0, depth));
    int bodyH = std::max(110, std::min(380, static_cast<int>(wallH * 0.52)));
    int bodyW = std::max(42, bodyH / 2);
    int feetY = static_cast<int>(cameraHorizon()) + static_cast<int>(wallH / 2.0);
    int top = feetY - bodyH;
    int stride = static_cast<int>(std::sin(bob * 1.8) * bodyW * 0.12);
    // Lean the visible body with Q/E so third person also reads as a lean.
    int x = screenX + static_cast<int>(player.lean * bodyW * 0.35);

    g.setColor(RGBA(0, 0, 0, 75));
    g.fillOval(x - bodyW / 2, feetY - 12, bodyW, 16);
    g.setColor(RGBA(38, 43, 50));
    g.fillRoundRect(x - bodyW / 3 - stride / 2, top + bodyH * 3 / 5, bodyW / 3, bodyH * 2 / 5, 8, 8);
    g.fillRoundRect(x + stride / 2, top + bodyH * 3 / 5, bodyW / 3, bodyH * 2 / 5, 8, 8);
    g.setColor(RGBA(21, 24, 28));
    g.fillRoundRect(x - bodyW / 2, top + bodyH * 2 / 5, bodyW, bodyH * 2 / 5, 12, 12);
    g.setColor(RGBA(63, 76, 62));
    g.fillRoundRect(x - bodyW / 3, top + bodyH * 2 / 5 + 8, bodyW * 2 / 3, bodyH / 5, 8, 8);
    g.setColor(RGBA(28, 31, 33));
    g.fillRoundRect(x - bodyW / 3, top + bodyH / 5, bodyW * 2 / 3, bodyH / 5, 14, 14);
    g.setColor(RGBA(168, 126, 94));
    g.fillOval(x - bodyW / 5, top + bodyH / 4, bodyW * 2 / 5, bodyH / 7);
    // Carbine held across the chest.
    g.setStroke(std::max(4, bodyW / 10), Cap::Round);
    g.setColor(RGBA(18, 20, 23));
    g.drawLine(x - bodyW / 2, top + bodyH / 2, x + bodyW / 2 + bodyW / 3, top + bodyH / 2 - bodyH / 12);
    g.setStroke(1);
}

// The door itself is raycast with the walls; only the interaction prompt
// is screen-space so it cannot slide off the door surface.
void Game::drawDoorHints(Canvas& g) const {
    const Vec2 e = eye();
    for (const Door& door : doors) {
        double distance = std::hypot(door.centerX() - e.x, door.centerY() - e.y);
        if (distance < 30 || distance >= KICK_RANGE || door.opening || !door.closed()) {
            continue;
        }
        int screenX;
        double depth;
        if (!worldToScreen(door.centerX(), door.centerY(), screenX, depth)) {
            continue;
        }
        // "F KICK" hint when close + closed + roughly centered.
        if (std::abs(screenX - WIDTH / 2) < 190 && !occluded(screenX, depth)) {
            int wallHRef = static_cast<int>(HEIGHT * WALL_SCALE / std::max(1.0, depth));
            int hintY = static_cast<int>(cameraHorizon()) + wallHRef / 2 + 8;
            g.setFont(15, true);
            const std::string hint = "F  KICK";
            int hw = g.stringWidth(hint);
            g.setColor(RGBA(0, 0, 0, 130));
            g.fillRoundRect(screenX - hw / 2 - 10, hintY, hw + 20, 26, 13, 13);
            g.setColor(pal::White);
            g.drawString(hint, screenX - hw / 2, hintY + 19);
        }
    }
}

void Game::drawGrenades(Canvas& g) const {
    for (const Grenade& gr : grenades) {
        int sx;
        double depth;
        if (!worldToScreen(gr.x, gr.y, sx, depth) || occluded(sx, depth)) {
            continue;
        }
        int y = projectHeight(std::max(1.0, depth), gr.h).y;
        int r = std::max(3, std::min(16, static_cast<int>(1400.0 / std::max(40.0, depth))));
        g.setColor(RGBA(0, 0, 0, 80));
        g.fillOval(sx - r, projectHeight(std::max(1.0, depth), 0).y - r / 3, r * 2, std::max(2, r / 2));
        g.setColor(RGBA(58, 66, 44));
        g.fillOval(sx - r, y - r, r * 2, r * 2);
        g.setColor(RGBA(110, 120, 90));
        g.fillOval(sx - r / 2, y - r * 2 / 3, std::max(2, r * 2 / 3), std::max(2, r / 2));
        // Fuse light blinks faster as it runs out.
        double rate = gr.fuse < 0.8 ? 14 : 6;
        if (std::sin(timeNow * rate) > 0) {
            g.setColor(RGBA(255, 60, 40, 220));
            g.fillOval(sx - 2, y - r - 3, 4, 4);
        }
    }
}
