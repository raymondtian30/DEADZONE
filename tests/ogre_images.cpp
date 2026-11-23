#include "platform/ogre/StbImages.h"

#include <iostream>

// Run from the checkout with a temporary output path.
int main(int argc, char** argv) {
    if (argc != 2) return 2;
    platform::StbImages codec;
    const platform::Image corners{2, 2, {
        255, 0, 0, 255,   0, 255, 0, 128,
        0, 0, 255, 0,     19, 73, 121, 1
    }};
    if (codec.writePng(argv[1], {2, 2, {1}}) ||
        !codec.writePng(argv[1], corners)) return 1;
    auto decoded = codec.decode(argv[1]);
    if (!decoded || decoded->width != 2 || decoded->height != 2 ||
        decoded->pixels != corners.pixels) return 1;
    if (codec.decode("README.md") || !codec.decode("assets/textures/brick_color.png") ||
        !codec.decode("assets/models/world/wooden_crate_02_0_n.jpg"))
        return 1;
    std::cout << "RGBA corners, alpha, row order, asset decode and failure paths passed\n";
}
