#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "game/Game.h"
#include "gfx/Canvas.h"

// Full-screen touches drawn over the world: the flashbang white-out, the old vignette, the hurt overlays used when
// the lens shader is unavailable, and the lean roll of the picture. Drawing only; the state they show is kept by
// GameCombat, GameFx, GameInjury and GameWorld.

using namespace cfg;

void Game::drawFlashOverlay(Canvas& g) const {
    if (player.blindT <= 0) {
        return;
    }
    double f = player.blindT / std::max(0.01, player.blindTotal);
    double a = f > 0.55 ? 1.0 : (f / 0.55) * (f / 0.55);
    a *= blindMax * settings_.flashStrength;
    RGBA c = settings::flashColorRgb(settings_.flashColor);
    g.setColor(RGBA(c.r, c.g, c.b, static_cast<int>(255 * std::min(1.0, a))));
    g.fillRect(0, 0, WIDTH, HEIGHT);
}

// Soft darkened corners: focuses the eye on the centre and hides the hard
// edge of the world. Drawn on the GPU as an elliptical mesh whose alpha
// follows the same smoothstep falloff the Java build applied per pixel.
void Game::applyVignette(Canvas& g) const {
    constexpr int rings = 24;
    constexpr int segments = 128;
    // Down the sights the dark edge closes in and gets stronger.
    const double aim = thirdPerson ? 0.0 : ads01;
    const double r0 = 0.62 - 0.24 * aim;
    const double r1 = 1.38 - 0.25 * aim;
    const double maxAlpha = 120 + 70 * aim;
    constexpr double rMax = 1.45;  // past the screen corners (sqrt 2)

    auto alphaAt = [&](double r) {
        double t = (r - r0) / (r1 - r0);
        t = t < 0 ? 0 : (t > 1 ? 1 : t);
        t = t * t * (3 - 2 * t);
        return RGBA(0, 0, 0, static_cast<int>(t * maxAlpha));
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

// Without the lens shader (it failed to build): grey wash for the colour loss, darker edges for the tunnel and
// the moment after a hit, and the drops as dark round spots, so being hurt still shows.
void Game::drawInjuryFallback(Canvas& g, const lens::Params& p) const {
    if (p.desat > 0.01f) {
        g.setColor(RGBA(120, 120, 120, static_cast<int>(70 * p.desat)));
        g.fillRect(0, 0, WIDTH, HEIGHT);
    }
    const float edge = std::min(1.0f, p.tunnel + p.dim + p.blur * 0.3f);
    if (edge > 0.01f) {
        for (int i = 0; i < 6; i++) {
            const int inset = i * 28;
            g.setColor(RGBA(0, 0, 0, static_cast<int>(40 * edge)));
            g.setStroke(28);
            g.drawRect(inset + 14, inset + 14, WIDTH - 2 * inset - 28, HEIGHT - 2 * inset - 28);
        }
        g.setStroke(1);
    }
    for (const injury::Drop& d : lensDrops.drops()) {
        const double x = (d.x + 1) * 0.5 * WIDTH, y = (d.y + 1) * 0.5 * HEIGHT, r = d.r * HEIGHT * 0.5;
        const int a = static_cast<int>(200 * d.alpha());
        const RGBA c = d.kind == injury::BLOOD ? RGBA(110, 8, 6, a) : d.kind == injury::GRIME ? RGBA(60, 50, 40, a)
                                                                                         : RGBA(200, 210, 220, a / 3);
        g.setColor(c);
        g.fillOval(x - r, y - r, r * 2, r * 2);
        if (d.trail > 0.005f) {
            g.fillRect(x - r * 0.3, y - d.trail * HEIGHT * 0.5, r * 0.6, d.trail * HEIGHT * 0.5);
        }
    }
}

// Apply the lean roll about the screen centre (the crosshair stays put).
void Game::applyLeanRoll(Canvas& g) const {
    double r = leanRoll();
    if (r == 0) {
        return;
    }
    double z = leanZoom();
    g.translate(WIDTH / 2.0, HEIGHT / 2.0);
    g.rotate(r);
    g.scale(z, z);
    g.translate(-WIDTH / 2.0, -HEIGHT / 2.0);
}
