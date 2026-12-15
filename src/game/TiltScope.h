#pragma once

#include "game/Game.h"
#include "gfx/Canvas.h"

// Draws 2D sprite work anchored at a point of the slid picture (where sprites are worked out) in the tilted picture:
// moved to where that point is and scaled by its depth (Game::tiltPoint). ok is false when the point is out of the
// tilted view: skip drawing. The canvas transform is put back when the scope ends.
struct TiltScope {
    TiltScope(Canvas& canvas, const Game& game, double ax, double ay) : g(canvas), saved(canvas.getTransform()) {
        if (!game.tilted()) {
            return;
        }
        double ox, oy, s;
        ok = game.tiltPoint(ax, ay, ox, oy, &s);
        g.translate(ox, oy);
        g.scale(s, s);
        g.translate(-ax, -ay);
    }
    // Ground artwork is authored as a flattened ellipse. Map its depth axis
    // along the floor toward the camera, separately from its lateral axis.
    // The two columns are the derivatives of the perspective divide at the
    // anchor. flatness is the original height / width of a circular footprint.
    void ground(const Game& game, double ax, double ay, double flatness) {
        if (!ok || !game.tilted()) return;
        double ox, oy, scale;
        if (!game.tiltPoint(ax, ay, ox, oy, &scale)) return;
        const double f = game.focal();
        const double right = (ax - cfg::WIDTH * 0.5) / f;
        const double down = (ay - game.cameraHorizon()) / f;
        const double k = scale * scale / flatness;
        const double shear = right * std::cos(game.player.pitch) * k;
        const double vertical = down * k;
        g.setTransform(saved * Affine{scale, 0, shear, vertical,
                                      ox - ax * scale - ay * shear, oy - ay * vertical});
    }
    ~TiltScope() { g.setTransform(saved); }
    TiltScope(const TiltScope&) = delete;
    TiltScope& operator=(const TiltScope&) = delete;
    Canvas& g;
    Affine saved;
    bool ok = true;
};
