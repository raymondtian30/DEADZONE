#include "StbFonts.h"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "imstb_truetype.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>

namespace platform {
char32_t nextCanvasCharacter(const std::string& text, size_t& offset) {
    unsigned char c = text[offset++];
    if (c < 128) return c;
    int tail = c >= 0xf0 && c <= 0xf4 ? 3 : c >= 0xe0 && c <= 0xef ? 2 : c >= 0xc2 && c <= 0xdf ? 1 : 0;
    while (tail-- && offset < text.size() && (text[offset] & 0xc0) == 0x80) ++offset;
    return '?';
}

namespace {
class Face final : public Font {
public:
    bool open(const std::string& path, int size, int pixels) {
        std::ifstream file(path, std::ios::binary);
        bytes_.assign(std::istreambuf_iterator<char>(file), {});
        if (bytes_.size() < 12 || !stbtt_InitFont(&font_, bytes_.data(), 0)) return false;
        scale_ = stbtt_ScaleForPixelHeight(&font_, pixels);
        logical_ = float(size) / pixels;
        int x0, y0, x1;
        stbtt_GetCodepointBitmapBox(&font_, 'H', scale_, scale_, &x0, &y0, &x1, &baseline_);
        return true;
    }

    Glyph glyph(char32_t code) const override {
        code = printable(code);
        int x0, y0, x1, y1;
        stbtt_GetCodepointBitmapBox(&font_, code, scale_, scale_, &x0, &y0, &x1, &y1);
        int w = x1 - x0, h = y1 - y0;
        Glyph result{{w, h, {}}, x0 * logical_, (y0 - baseline_) * logical_, advance(code)};
        if (!w || !h) return result;
        std::vector<unsigned char> coverage(size_t(w) * h);
        stbtt_MakeCodepointBitmap(&font_, coverage.data(), w, h, w, scale_, scale_, code);
        result.mask.pixels.resize(coverage.size() * 4, 255);
        for (size_t i = 0; i < coverage.size(); ++i) result.mask.pixels[i * 4 + 3] = coverage[i];
        return result;
    }

    float measure(const std::string& text) const override {
        float line = 0, longest = 0;
        for (size_t i = 0; i < text.size();) {
            auto c = nextCanvasCharacter(text, i);
            if (c == '\n') line = 0;
            else line += advance(printable(c));
            longest = std::max(longest, line);
        }
        return longest;
    }
private:
    static int printable(char32_t c) { return c >= 32 && c <= 126 ? int(c) : '?'; }
    float advance(int c) const {
        int units, bearing;
        stbtt_GetCodepointHMetrics(&font_, c, &units, &bearing);
        return int(units * scale_) * logical_;
    }
    std::vector<unsigned char> bytes_;
    stbtt_fontinfo font_{};
    float scale_{}, logical_{};
    int baseline_{};
};
}

std::unique_ptr<Font> StbFonts::load(bool bold, int size, float dpi) {
    if (size <= 0 || !std::isfinite(dpi) || dpi <= 0) return nullptr;
    int pixels = int(std::lround(size * std::max(1.f, dpi)));
    for (const std::string& path : {assets_ + (bold ? "/fonts/bold.ttf" : "/fonts/regular.ttf"),
                                    std::string("/System/Library/Fonts/Supplemental/Arial") + (bold ? " Bold.ttf" : ".ttf"),
                                    std::string("/Library/Fonts/Arial") + (bold ? " Bold.ttf" : ".ttf")}) {
        auto face = std::make_unique<Face>();
        if (face->open(path, size, pixels)) return face;
    }
    return nullptr;
}
}
