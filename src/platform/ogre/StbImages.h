#pragma once

#include "platform/Platform.h"

namespace platform {
class StbImages final : public Images {
public:
    std::optional<Image> decode(const std::string& path) override;
    bool writePng(const std::string& path, const Image& image) override;
};
} // namespace platform
