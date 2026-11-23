#include "StbImages.h"

#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define STBI_WRITE_NO_STDIO
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <climits>
#include <cstdio>
#include <cstdlib>
#include <unistd.h>

namespace platform {
std::optional<Image> StbImages::decode(const std::string& path) {
    int width, height, channels;
    std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> data(
        stbi_load(path.c_str(), &width, &height, &channels, 4), stbi_image_free);
    if (!data) return std::nullopt;
    return Image{width, height, {data.get(), data.get() + size_t(width) * height * 4}};
}

bool StbImages::writePng(const std::string& path, const Image& image) {
    // stb uses signed int sizes for scanlines and the filtered image.
    if (image.width <= 0 || image.height <= 0 || image.width > (INT_MAX - 1) / 4 ||
        image.height > INT_MAX / (image.width * 4 + 1) ||
        image.pixels.size() != size_t(image.width) * image.height * 4) return false;
    std::string temporary = path + ".XXXXXX";
    const int fd = mkstemp(temporary.data());
    if (fd < 0) return false;
    FILE* file = fdopen(fd, "wb");
    if (!file) {
        close(fd);
        std::remove(temporary.c_str());
        return false;
    }
    auto write = [](void* context, void* data, int bytes) {
        std::fwrite(data, 1, bytes, static_cast<FILE*>(context));
    };
    const int encoded = stbi_write_png_to_func(write, file, image.width, image.height, 4,
                                                image.pixels.data(), image.width * 4);
    const bool wrote = encoded && !std::ferror(file);
    if (std::fclose(file) == 0 && wrote && std::rename(temporary.c_str(), path.c_str()) == 0)
        return true;
    std::remove(temporary.c_str());
    return false;
}
} // namespace platform
