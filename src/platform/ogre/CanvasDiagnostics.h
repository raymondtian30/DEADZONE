#pragma once
#include "ColourRamp.h"
#include "gfx/Canvas.h"

namespace diagnostic {
// F04: the colour pipeline's reference ramp drawn with the Canvas (the HUD path; ColourRamp.h).
inline void ramp(Canvas& c) {
    for (int i = 0; i < colourramp::kSteps; ++i) {
        int x, y, w, h;
        colourramp::rect(i, x, y, w, h);
        const int v = colourramp::value(i);
        c.setColor({v, v, v, 255});
        c.fillRect(x, y, w, h);
    }
}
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

inline void text(Canvas& c) {
    c.setColor({0,0,0});
    c.fillRect(0, 0, 350, 165);
    c.setColor({255,255,255});
    c.setFont(14, false);
    c.drawString("CHOOSE A MAP", 60, 126);
    c.setFont(12, true);
    const std::string weather = "DAY  /  CLEAR";
    c.drawString(weather, 180 - c.stringWidth(weather)/2, 56);
    c.setFont(11, false);
    const std::string effect = "ENEMY SIGHT 100%   HEARING 100%";
    c.drawString(effect, 180 - c.stringWidth(effect)/2, 72);
    c.setFont(15, true);
    c.drawString("x2.0", 240, 100);
    c.setFont(13, false);
    c.drawString("RNG 45 m", 120 - c.stringWidth("RNG 45 m"), 100);
}
}
