#pragma once
#include "platform/Platform.h"

namespace platform {
class StbFonts final : public Fonts {
public:
    explicit StbFonts(std::string assets) : assets_(std::move(assets)) {}
    std::unique_ptr<Font> load(bool bold, int logicalSize, float dpiScale) override;
private:
    std::string assets_;
};

// Legacy Canvas loads the printable ASCII atlas and substitutes '?' elsewhere.
char32_t nextCanvasCharacter(const std::string& text, size_t& offset);
}
