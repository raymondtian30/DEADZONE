package com.fpsgame.world;
import java.awt.Rectangle;

public class Door {
    public double x, y, w, h;
    public double slideX, slideY;
    public double open01 = 0;
    public boolean opening = false;

    public Door(double x, double y, double w, double h,
         double slideX, double slideY) {
        this.x = x;
        this.y = y;
        this.w = w;
        this.h = h;
        this.slideX = slideX;
        this.slideY = slideY;
    }

    public double centerX() { return x + w / 2.0; }
    public double centerY() { return y + h / 2.0; }

    public boolean closed() {
        return open01 < 0.85;
    }

    public Rectangle rect() {
        // Collision box stays full-size and only slides open. The old code
        // shrank w/h by up to 85% as open01 grew, so bullets and the player
        // could pass through a visually-closed door mid-animation (and a
        // half-open door blocked shots that looked clear). Sliding without
        // shrinking keeps physics and rendering in agreement.
        double open = Math.max(0, Math.min(1, open01));
        return new Rectangle(
                (int)(x + slideX * open),
                (int)(y + slideY * open),
                Math.max(4, (int)w),
                Math.max(4, (int)h)
        );
    }
}
