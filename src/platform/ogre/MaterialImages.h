#pragma once

// W04: the legacy renderer's processing of a painted photo material (World3D.cpp loadPhotoMaterial), so the Metal
// build shows the same grey detail under the game's colour. Plain C++ for the headless suite.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace matimages {

// FPSM stores OpenGL normal XY and linear roughness. The converter flipped
// V for top-down textures, so +V now points opposite the source bitangent.
inline void unpackSurface(std::vector<uint8_t>& normal, std::vector<uint8_t>& rough) {
    rough.resize(normal.size());
    for (size_t i = 0; i + 3 < normal.size(); i += 4) {
        std::fill_n(&rough[i], 3, normal[i + 2]);
        rough[i + 3] = 255;
        normal[i + 1] = 255 - normal[i + 1];
        normal[i + 2] = normal[i + 3] = 255;   // PBS reconstructs Z from XY
    }
}

// RGBA8 in, RGBA8 out (same size). Luminance around its mean, contrast scaled by min(0.82 / mean, 1.5), centred
// on 0.82: the game's vertex colour then sets the hue and brightness. Alpha becomes 255.
inline std::vector<uint8_t> paintedAlbedo(const uint8_t* rgba, size_t pixels) {
    double mean = 0;
    for (size_t i = 0; i < pixels; ++i)
        mean += (rgba[i * 4] * 0.2126 + rgba[i * 4 + 1] * 0.7152 + rgba[i * 4 + 2] * 0.0722) / 255.0;
    mean = std::max(0.05, mean / static_cast<double>(std::max<size_t>(pixels, 1)));
    const float k = static_cast<float>(std::min(0.82 / mean, 1.5));
    std::vector<uint8_t> out(pixels * 4);
    for (size_t i = 0; i < pixels; ++i) {
        const float r = rgba[i * 4] / 255.0f, g = rgba[i * 4 + 1] / 255.0f, b = rgba[i * 4 + 2] / 255.0f;
        const float l = 0.82f + (r * 0.2126f + g * 0.7152f + b * 0.0722f - static_cast<float>(mean)) * k;
        const uint8_t v = static_cast<uint8_t>(std::clamp(l, 0.0f, 1.0f) * 255);
        out[i * 4] = out[i * 4 + 1] = out[i * 4 + 2] = v;
        out[i * 4 + 3] = 255;
    }
    return out;
}

} // namespace matimages
