#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "core/InputState.h"
#include "core/Settings.h"

namespace platform {

struct WindowSize {
    int logicalWidth, logicalHeight;
    int drawableWidth, drawableHeight;
};

struct InputFrame {
    InputState held;
    // Physical controls in the saved key-code namespace, independent of gameplay bindings.
    std::set<int> down, releasedCodes;
    std::vector<int> pressedCodes;
    float pointerDx{}, pointerDy{}, dt{};

    std::array<bool, settings::ACTION_COUNT> pressed{}, released{};
    float pointerX{}, pointerY{}, lookX{}, lookY{}, wheel{};
    bool focused{}, closeRequested{}, escapePressed{};
};

class WindowInput {
public:
    virtual ~WindowInput() = default;
    virtual WindowSize size() const = 0;
    virtual InputFrame poll(const settings::Settings& bindings) = 0;
    virtual bool setMouseCapture(bool capture) = 0;
};

// Tightly packed RGBA8, top row first. The caller owns the pixels.
struct Image {
    int width{}, height{};
    std::vector<std::uint8_t> pixels;
};

class Images {
public:
    virtual ~Images() = default;
    virtual std::optional<Image> decode(const std::string& path) = 0;
    virtual bool writePng(const std::string& path, const Image& image) = 0;
};

struct Glyph {
    Image mask; // coverage in alpha, rasterized at drawable resolution
    float left{}, top{}, advance{}; // logical units relative to the pen and baseline, y down
};

class Font {
public:
    virtual ~Font() = default;
    virtual Glyph glyph(char32_t codepoint) const = 0;
    virtual float measure(const std::string& utf8) const = 0;
};

class Fonts {
public:
    virtual ~Fonts() = default;
    virtual std::unique_ptr<Font> load(bool bold, int logicalSize, float dpiScale) = 0;
};

class Screenshots {
public:
    virtual ~Screenshots() = default;
    // After final composition and before presentation. Wait for the GPU copy.
    virtual std::optional<Image> readComposedFrame() = 0;
};

} // namespace platform
