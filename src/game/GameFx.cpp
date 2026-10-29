#include <cmath>

#include "audio/Audio.h"
#include "core/Parallel.h"
#include "game/Game.h"
#include "gfx/Canvas.h"

using namespace cfg;

// ============================================================
// SOUND
// ============================================================

void Game::gunSound() {
    if (audio.hasGunshot()) {
        audio.playGunshot();
        return;
    }
    // Synthesized fallback when the sample is missing.
    audio.playTone(52 + rand.nextDouble() * 12, 155, 1.0);
    audio.playTone(1800 + rand.nextDouble() * 500, 30, 0.58, 8);
    audio.playTone(320 + rand.nextDouble() * 80, 95, 0.22, 8);
}

void Game::secondarySound() {
    audio.playTone(125 + rand.nextDouble() * 18, 85, 0.72);
    audio.playTone(2200 + rand.nextDouble() * 400, 24, 0.35, 5);
}

void Game::hitSound() {
    audio.playTone(430, 45, 0.22);
}

void Game::enemyShotSound() {
    audio.playTone(105 + rand.nextDouble() * 20, 95, 0.25);
}

void Game::clickSound() {
    audio.playTone(1200, 25, 0.18);
}

void Game::kickSound() {
    audio.playTone(70 + rand.nextDouble() * 15, 160, 0.9);
    audio.playTone(300 + rand.nextDouble() * 60, 90, 0.35, 30);
}

void Game::reloadSound() {
    if (audio.hasReload()) {
        audio.playReload();
        return;
    }
    audio.playTone(620, 55, 0.22);
    audio.playTone(920, 75, 0.25, 180);
    audio.playTone(420, 110, 0.3, 400);
}

// ============================================================
// POST / ASSETS
// ============================================================

// Soft darkened corners: focuses the eye on the centre and hides the hard
// edge of the world. Drawn on the GPU as an elliptical mesh whose alpha
// follows the same smoothstep falloff the Java build applied per pixel.
void Game::applyVignette(Canvas& g) const {
    constexpr int rings = 24;
    constexpr int segments = 128;
    constexpr double r0 = 0.62;
    constexpr double r1 = 1.38;
    constexpr double rMax = 1.45;  // past the screen corners (sqrt 2)

    auto alphaAt = [](double r) {
        double t = (r - r0) / (r1 - r0);
        t = t < 0 ? 0 : (t > 1 ? 1 : t);
        t = t * t * (3 - 2 * t);
        return RGBA(0, 0, 0, static_cast<int>(t * 120));
    };

    const double cx = WIDTH / 2.0;
    const double cy = HEIGHT / 2.0;
    g.beginTriangles();
    for (int i = 0; i < rings; i++) {
        double ra = r0 + (rMax - r0) * i / rings;
        double rb = r0 + (rMax - r0) * (i + 1) / rings;
        RGBA ca = alphaAt(ra);
        RGBA cb = alphaAt(rb);
        for (int s = 0; s < segments; s++) {
            double t0 = kPi * 2 * s / segments;
            double t1 = kPi * 2 * (s + 1) / segments;
            double ax0 = cx + std::cos(t0) * ra * cx, ay0 = cy + std::sin(t0) * ra * cy;
            double ax1 = cx + std::cos(t1) * ra * cx, ay1 = cy + std::sin(t1) * ra * cy;
            double bx0 = cx + std::cos(t0) * rb * cx, by0 = cy + std::sin(t0) * rb * cy;
            double bx1 = cx + std::cos(t1) * rb * cx, by1 = cy + std::sin(t1) * rb * cy;
            g.vertex(ax0, ay0, ca);
            g.vertex(bx0, by0, cb);
            g.vertex(bx1, by1, cb);
            g.vertex(ax0, ay0, ca);
            g.vertex(bx1, by1, cb);
            g.vertex(ax1, ay1, ca);
        }
    }
    g.endTriangles();
}

void Game::loadVisualAssets() {
    // The procedural material remains a reliable no-asset fallback.
    if (!loadPixelImage(assetsDir + "/concrete-wall-photoreal.png", wallTexture)) {
        wallTexture = PixelImage{};
    }
    if (!loadPixelImage(assetsDir + "/concrete-floor-photoreal.png", floorTexture)) {
        floorTexture = PixelImage{};
    }
}

int Game::texturedWallRgb(int texU, int texV, double lit, double fog, bool highlight, bool shadow) const {
    uint32_t src = wallTexture.px[static_cast<size_t>(texV) * wallTexture.width + texU];
    double keep = 1.0 - fog * 0.58;
    int r = static_cast<int>(((src >> 16) & 255) * lit * keep + 12 * (1 - keep));
    int g = static_cast<int>(((src >> 8) & 255) * lit * keep + 17 * (1 - keep));
    int b = static_cast<int>((src & 255) * lit * keep + 22 * (1 - keep));
    if (highlight) {
        r += 18;
        g += 17;
        b += 12;
    }
    if (shadow) {
        r = r * 62 / 100;
        g = g * 62 / 100;
        b = b * 62 / 100;
    }
    return (clamp255(r) << 16) | (clamp255(g) << 8) | clamp255(b);
}

// Perspective-mapped concrete floor and panelled ceiling. Projection is
// calibrated to the same wall scale as the raycaster. At the bottom we see
// close concrete; toward the horizon it fades into smoke. Rows are
// independent, so they are shaded in parallel.
void Game::renderGroundAndCeiling(int horizon, double ex, double ey) {
    const double left = player.angle - viewFov() * 0.5;
    const double step = viewFov() / WIDTH;
    for (int x = 0; x < WIDTH; x++) {
        double a = left + (x + 0.5) * step;
        viewDirX[x] = std::cos(a);
        viewDirY[x] = std::sin(a);
    }

    const double projection = HEIGHT * WALL_SCALE * 0.48;
    const bool hasFloorTex = !floorTexture.empty();
    const int ftW = floorTexture.width;
    const int ftH = floorTexture.height;
    uint32_t* px = worldPx.data();

    parallelFor(0, HEIGHT, [&](int yBegin, int yEnd) {
        for (int y = yBegin; y < yEnd; y++) {
            int dy = y - horizon;
            bool floor = dy >= 0;
            double distance = projection / std::max(1.0, static_cast<double>(std::abs(dy)));
            distance = std::min(9000.0, distance);
            int fog = static_cast<int>(std::min(170.0, distance * 0.038));
            int row = y * WIDTH;
            for (int x = 0; x < WIDTH; x++) {
                int wx = static_cast<int>(ex + viewDirX[x] * distance);
                int wy = static_cast<int>(ey + viewDirY[x] * distance);
                int grain = static_cast<int>((materialNoise(wx >> 4, wy >> 4) >> 27) & 15) - 7;
                // 256-unit panels allow shifts/masks instead of div/mod.
                int tileX = wx >> 8;
                int tileY = wy >> 8;
                int localX = wx & 255;
                int localY = wy & 255;
                bool seam = localX < 3 || localY < 3;
                int r, g, b;
                if (floor) {
                    if (hasFloorTex) {
                        // World-anchored photo material: 1 texture pixel maps
                        // to half a world unit, eliminating scrolling noise.
                        int tu = floorMod(wx * 2, ftW);
                        int tv = floorMod(wy * 2, ftH);
                        uint32_t src = floorTexture.px[static_cast<size_t>(tv) * ftW + tu];
                        r = static_cast<int>((src >> 16) & 255) + grain / 3;
                        g = static_cast<int>((src >> 8) & 255) + grain / 3;
                        b = static_cast<int>(src & 255) + grain / 3;
                    } else {
                        int stain = static_cast<int>((materialNoise(tileX, tileY) >> 24) & 15) - 7;
                        r = 48 + grain + stain;
                        g = 52 + grain + stain;
                        b = 50 + grain;
                    }
                    if (seam) {
                        r -= 12;
                        g -= 12;
                        b -= 11;
                    }
                } else {
                    int panel = ((tileX + tileY) & 1) == 0 ? 2 : -2;
                    r = 30 + grain / 2 + panel;
                    g = 35 + grain / 2 + panel;
                    b = 42 + grain / 2 + panel;
                    if (seam) {
                        r -= 9;
                        g -= 9;
                        b -= 7;
                    }
                    // Recessed fluorescent fixtures, spaced far apart.
                    if (localX > 88 && localX < 152 && localY > 100 && localY < 122) {
                        r += 30;
                        g += 38;
                        b += 42;
                    }
                }
                // Fog heads toward a desaturated midnight blue.
                r = (r * (255 - fog) + 13 * fog) >> 8;
                g = (g * (255 - fog) + 17 * fog) >> 8;
                b = (b * (255 - fog) + 22 * fog) >> 8;
                px[row + x] = static_cast<uint32_t>((clamp255(r) << 16) | (clamp255(g) << 8) | clamp255(b));
            }
        }
    });
}
