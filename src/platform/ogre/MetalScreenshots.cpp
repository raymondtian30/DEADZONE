#include "MetalScreenshots.h"

#include "OgreImage2.h"
#include "OgreRoot.h"
#include "OgreTextureGpu.h"
#include "OgreTextureBox.h"
#include "OgreWindow.h"

#include <atomic>
#include <cstring>

namespace platform {
namespace {
std::atomic<size_t> downloadCount{0};
}

size_t MetalScreenshots::downloads() { return downloadCount.load(); }

std::optional<Image> MetalScreenshots::readComposedFrame() {
    captured_.reset();
    window_.setWantsToDownload(true);
    root_.addFrameListener(this);
    struct Restore {
        Ogre::Root& root;
        Ogre::Window& window;
        Ogre::FrameListener* listener;
        ~Restore() {
            root.removeFrameListener(listener);
            window.setWantsToDownload(false);
        }
    } restore{root_, window_, this};
    if (!root_.renderOneFrame()) return std::nullopt;
    return std::move(captured_);
}

bool MetalScreenshots::frameRenderingQueued(const Ogre::FrameEvent&) {
    if (!window_.canDownloadData()) return true;
    Ogre::Image2 cpu;
    try {
        cpu.convertFromTexture(window_.getTexture(), 0, 0);
    } catch (const Ogre::Exception&) {
        return true; // Finish presenting. The missing capture reports the failed download.
    }
    const auto format = cpu.getPixelFormat();
    const bool bgra = format == Ogre::PFG_BGRA8_UNORM || format == Ogre::PFG_BGRA8_UNORM_SRGB;
    if (!bgra && format != Ogre::PFG_RGBA8_UNORM && format != Ogre::PFG_RGBA8_UNORM_SRGB) return true;
    const auto box = cpu.getData(0);
    Image image{int(box.width), int(box.height), {}};
    const size_t stride = size_t(box.width) * 4;
    image.pixels.resize(stride * box.height);
    for (unsigned y = 0; y < box.height; ++y) {
        auto* row = image.pixels.data() + y * stride;
        std::memcpy(row, box.at(0, y, 0), stride);
        if (bgra)
            for (size_t x = 0; x < stride; x += 4) std::swap(row[x], row[x + 2]);
    }
    captured_ = std::move(image);
    ++downloadCount;
    return true;
}
} // namespace platform
