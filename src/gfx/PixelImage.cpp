#include "gfx/PixelImage.h"

#include "raylib.h"

bool loadPixelImage(const std::string& path, PixelImage& out) {
    out = PixelImage{};
    if (!FileExists(path.c_str())) {
        return false;
    }
    Image img = LoadImage(path.c_str());
    if (img.data == nullptr || img.width <= 0 || img.height <= 0) {
        UnloadImage(img);
        return false;
    }
    ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);

    const auto* src = static_cast<const unsigned char*>(img.data);
    out.width = img.width;
    out.height = img.height;
    out.px.resize(static_cast<size_t>(img.width) * img.height);
    for (size_t i = 0; i < out.px.size(); i++) {
        out.px[i] = (static_cast<uint32_t>(src[i * 4]) << 16)
                | (static_cast<uint32_t>(src[i * 4 + 1]) << 8)
                | src[i * 4 + 2];
    }
    UnloadImage(img);
    return true;
}
