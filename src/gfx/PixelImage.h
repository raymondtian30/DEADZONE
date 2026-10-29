#pragma once

#include <cstdint>
#include <string>
#include <vector>

// CPU-side image with 0x00RRGGBB pixels, for the software renderer.
struct PixelImage {
    int width = 0;
    int height = 0;
    std::vector<uint32_t> px;

    bool empty() const { return px.empty(); }
};

// Decodes a PNG/JPG/... file. Returns false (leaving out empty) on failure.
bool loadPixelImage(const std::string& path, PixelImage& out);
