#include "platform/ogre/StbFonts.h"
#include "core/FontFiles.h"
#include "raylib.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <string>

int main() {
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(64, 64, "Canvas metric comparison");
    platform::StbFonts fonts("assets");
    for (bool bold : {false, true}) for (float dpi : {1.f, 1.5f, 2.f}) {
        int size = 19, pixels = std::lround(size * dpi);
        auto face = fonts.load(bold, size, dpi);
        assert(face);
        // The same file the legacy Canvas would load (the bundled typeface, #82).
        std::string path;
        for (const std::string& p : fontfiles::candidates("assets", bold)) {
            if (FileExists(p.c_str())) { path = p; break; }
        }
        Font legacy = LoadFontEx(path.c_str(), pixels, nullptr, 0);
        assert(legacy.texture.id != GetFontDefault().texture.id);
        for (auto text : {"", "H", "DEADZONE", "HP 100", "Settings\nPlay", "caf\xc3\xa9"}) {
            float w = MeasureTextEx(legacy, text, size, 0).x;
            assert(std::abs(face->measure(text) - w) < .001f);
        }
        int hi = GetGlyphIndex(legacy, 'H');
        float baseline = legacy.glyphs[hi].offsetY + legacy.recs[hi].height;
        for (auto c : {'H', 'p', 'g'}) {
            auto glyph = face->glyph(c);
            int gi = GetGlyphIndex(legacy, c);
            assert(std::abs(glyph.top - (legacy.glyphs[gi].offsetY - baseline) * size / pixels) < .001f);
            assert(glyph.mask.height == legacy.recs[gi].height && glyph.mask.width == legacy.recs[gi].width);
        }
        UnloadFont(legacy);
    }
    CloseWindow();
    std::cout << "Canvas regular/bold metrics passed at 1x, 1.5x and 2x\n";
}
