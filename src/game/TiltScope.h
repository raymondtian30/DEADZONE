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
    ~TiltScope() { g.setTransform(saved); }
    TiltScope(const TiltScope&) = delete;
    TiltScope& operator=(const TiltScope&) = delete;
    Canvas& g;
    Affine saved;
    bool ok = true;
};
