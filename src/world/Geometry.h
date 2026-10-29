#pragma once

// Integer axis-aligned rectangle with java.awt.Rectangle semantics.
struct IRect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    bool intersects(const IRect& r) const {
        if (width <= 0 || height <= 0 || r.width <= 0 || r.height <= 0) {
            return false;
        }
        return r.x + r.width > x && r.y + r.height > y
                && x + width > r.x && y + height > r.y;
    }

    bool contains(double px, double py) const {
        return px >= x && py >= y && px < x + width && py < y + height;
    }
};
