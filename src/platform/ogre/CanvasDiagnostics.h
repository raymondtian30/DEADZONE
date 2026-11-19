#pragma once
#include "gfx/Canvas.h"

namespace diagnostic {
inline void shapes(Canvas& c) {
    c.translate(160, 30);
    c.rotate(1.5707963267948966);
    c.scale(2, 2);
    c.setClip(50, 40, 100, 112);
    c.setColor({255, 128, 0});
    c.fillRect(0, 0, 12, 16);
    c.fillOval(16, 0, 12, 16);
    c.fillRoundRect(32, 0, 14, 16, 6, 6);
    double xs[] = {48, 66, 56}, ys[] = {0, 7, 16};
    c.fillPolygon(xs, ys, 3);
    c.setColor({0, 255, 255});
    c.setStroke(2, Cap::Round);
    c.drawLine(0, 23, 13, 23);
    c.drawRect(17, 20, 10, 9);
    c.drawOval(32, 20, 13, 9);
    c.drawRoundRect(49, 20, 16, 9, 6, 6);
    c.fillVerticalGradient(0, 34, 20, 8, {255,0,0}, {0,0,255});
    const uint32_t pixels[] = {0xff0000ff, 0xff00ff00, 0xffff0000, 0x00ffffff};
    c.translate(22, 34);
    c.scale(4, 4);
    c.drawPixels(pixels, 2, 2, false);
    c.drawPixelsRegion(pixels, 5, 0, 2, 2, 10, 4, true);
}
}
