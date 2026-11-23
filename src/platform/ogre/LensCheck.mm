#include "WeatherCheck.h"
#include "LensReference.h"
#include "MetalCanvas.h"
#include "MetalScreenshots.h"
#include "StbImages.h"
#include "core/Config.h"

#include "OgreRenderSystem.h"
#include "OgreRoot.h"
#include "OgreTextureGpuManager.h"
#include "OgreWindow.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

// F05: the Metal lens pass's fixture (kept apart from WeatherCheck.mm, which the GL3Plus harness builds too).
namespace platform {
// F05a: the lens pass against LensReference.h, and its glare, dirt and grain switched on and off. `lens` is what the
// canvas pass's lens reads each frame.
void checkLens(Ogre::Root& root, Ogre::Window& window, MetalCanvasPass& canvas, lens::Params& lens,
               const std::string& directory) {
    std::filesystem::create_directories(directory);
    // Let the board's textures finish streaming in first.
    for (int i = 0; i < 3; ++i) {
        root.renderOneFrame();
        root.getRenderSystem()->getTextureGpuManager()->waitForStreamingCompletion();
    }
    auto shot = [&](const char* name) {
        root.renderOneFrame();
        canvas.rethrowPending();
        auto image = MetalScreenshots(root, window).readComposedFrame();
        canvas.rethrowPending();
        if (!image) throw std::runtime_error("Lens capture failed");
        StbImages().writePng(directory + "/" + name + ".png", *image);
        return *image;
    };
    const float aspect = float(cfg::WIDTH) / cfg::HEIGHT;
    lens::Params none;
    none.vigMax = 0;
    lens = none;
    const Image identity = shot("identity");
    const lens::Params full = lens::params(lens::LENS_FULL, 0, false, 1.0);
    lens::Params optics = full;   // geometry and vignette only
    optics.glare = optics.dirt = optics.grain = 0;
    lens = optics;
    const Image warped = shot("optics");
    double sum = 0, worst = 0;
    size_t n = 0, over = 0;
    for (int y = 1; y < warped.height; y += 3)
        for (int x = 1; x < warped.width; x += 3) {
            float want[3];
            lensref::pixel(identity, optics, aspect, x, y, want);
            const size_t at = (size_t(y) * warped.width + x) * 4;
            double e = 0;
            for (int c = 0; c < 3; ++c) e = std::max(e, std::abs(double(warped.pixels[at + c]) - 255.0 * want[c]));
            sum += e, worst = std::max(worst, e), over += e > 4, ++n;
        }
    const double mean = sum / n;
    std::cout << "F05a lens optics: " << n << " pixels against the C++ reference, mean " << mean << " levels, worst "
              << worst << ", " << over << " over 4\n";
    // Each optical extra on its own over `optics`: where it changes the picture.
    // The white square: the centre of the frame's pure white pixels.
    double lightX = 0, lightY = 0, whites = 0;
    for (int y = 0; y < warped.height; ++y)
        for (int x = 0; x < warped.width; ++x) {
            const size_t at = (size_t(y) * warped.width + x) * 4;
            if (warped.pixels[at] >= 250 && warped.pixels[at + 1] >= 250 && warped.pixels[at + 2] >= 250)
                lightX += x, lightY += y, ++whites;
        }
    if (whites < 20) throw std::runtime_error("Lens check: the bright square is not in view");
    lightX /= whites, lightY /= whites;
    // Mean change of a over b (signed: glare and dirt add light) within 3 % of the width round the square, or
    // elsewhere; `dark`: only where b is dark.
    auto region = [&](const Image& a, const Image& b, bool nearLight, bool dark) {
        double total = 0;
        size_t count = 0;
        for (int y = 0; y < a.height; y += 2)
            for (int x = 0; x < a.width; x += 2) {
                const size_t at = (size_t(y) * a.width + x) * 4;
                const double dx = x - lightX, dy = y - lightY;
                const bool near = dx * dx + dy * dy < (a.width * 0.03) * (a.width * 0.03);
                const int l = (b.pixels[at] + b.pixels[at + 1] + b.pixels[at + 2]) / 3;
                if (near != nearLight || (dark && l > 50)) continue;
                for (int c = 0; c < 3; ++c)
                    total += dark ? std::abs(int(a.pixels[at + c]) - int(b.pixels[at + c]))
                                  : int(a.pixels[at + c]) - int(b.pixels[at + c]);
                count += 3;
            }
        return count ? total / count : 0.0;
    };
    lens::Params glare = optics;
    glare.glare = full.glare;
    lens = glare;
    const Image glared = shot("glare");
    const double glareNear = region(glared, warped, true, false), glareFar = region(glared, warped, false, false);
    // The glare against the C++ reference: glared = optics + the glare legacy adds (the vignette scales both).
    double glareErr = 0, glareWorst = 0;
    size_t glareN = 0;
    {
        const auto chain = lensref::brightChain(identity, cfg::WIDTH, cfg::HEIGHT);
        for (int y = 2; y < glared.height; y += 8)
            for (int x = 2; x < glared.width; x += 8) {
                float base[3], add[3];
                lensref::pixel(identity, glare, aspect, x, y, base);
                lens::Params flat = glare;
                flat.vigMax = 0;
                float unvig[3];
                lensref::pixel(identity, flat, aspect, x, y, unvig);
                lensref::glare(chain, glare, aspect, glared.width, glared.height, x, y, add);
                const size_t at = (size_t(y) * glared.width + x) * 4;
                double e = 0;
                for (int c = 0; c < 3; ++c) {
                    // vignette factor k = base / unvig (the same k scales the glare: it is applied after)
                    const float k = unvig[c] > 1e-4f ? base[c] / unvig[c] : 1.0f;
                    const float want = std::min(1.0f, (unvig[c] + add[c]) * k);
                    e = std::max(e, std::abs(double(glared.pixels[at + c]) - 255.0 * want));
                }
                glareErr += e, glareWorst = std::max(glareWorst, e), ++glareN;
            }
    }
    std::cout << "F05a glare against the C++ reference: " << glareN << " pixels, mean " << glareErr / glareN
              << " levels, worst " << glareWorst << '\n';
    lens::Params dirt = glare;
    dirt.dirt = full.dirt;
    lens = dirt;
    const Image dirty = shot("dirt");
    const double dirtNear = region(dirty, glared, true, false), dirtFar = region(dirty, glared, false, false);
    lens::Params grain = optics;
    grain.grain = full.grain;
    lens = grain;
    const Image grainy = shot("grain");
    const double grainDark = region(grainy, warped, false, true);
    // F05b: the hurt look. Desaturation, dimming and tunnel against the reference; blur and drops switched on.
    lens::Params hurt = optics;
    hurt.desat = 0.6f, hurt.dim = 0.15f, hurt.tunnel = 0.7f;
    lens = hurt;
    const Image hurtImg = shot("hurt");
    double hurtSum = 0, hurtWorst = 0;
    size_t hurtN = 0;
    for (int y = 1; y < hurtImg.height; y += 5)
        for (int x = 1; x < hurtImg.width; x += 5) {
            float want[3];
            lensref::pixel(identity, hurt, aspect, x, y, want);
            const size_t at = (size_t(y) * hurtImg.width + x) * 4;
            double e = 0;
            for (int c = 0; c < 3; ++c) e = std::max(e, std::abs(double(hurtImg.pixels[at + c]) - 255.0 * want[c]));
            hurtSum += e, hurtWorst = std::max(hurtWorst, e), ++hurtN;
        }
    // Blur: the picture's fine detail (the summed difference between neighbours) drops, more toward the edges.
    lens::Params blur = optics;
    blur.blur = 0.8f;
    lens = blur;
    const Image blurred = shot("blur");
    auto detail = [](const Image& a, bool edge) {
        double sum = 0;
        size_t n = 0;
        for (int y = 2; y < a.height - 2; y += 3)
            for (int x = 2; x < a.width - 2; x += 3) {
                const double rx = (x - a.width / 2.0) / (a.width / 2.0), ry = (y - a.height / 2.0) / (a.height / 2.0);
                if ((rx * rx + ry * ry > 0.5) != edge) continue;
                const size_t at = (size_t(y) * a.width + x) * 4;
                sum += std::abs(int(a.pixels[at + 1]) - int(a.pixels[at + 5])) + std::abs(int(a.pixels[at + 1]) - int(a.pixels[at + a.width * 4 + 1]));
                ++n;
            }
        return sum / std::max<size_t>(1, n);
    };
    const double sharpEdge = detail(warped, true), blurEdge = detail(blurred, true);
    const double sharpMid = detail(warped, false), blurMid = detail(blurred, false);
    // Drops: one blood drop, one grime drop and one sweat drop; the picture changes round them and nowhere else.
    lens::Params drops = optics;
    const float dropSpots[3][2] = {{-0.8f, 0.3f}, {0.2f, -0.4f}, {0.9f, 0.5f}};
    for (int i = 0; i < 3; ++i) {
        float* a = &drops.dropA[i * 4];
        float* b = &drops.dropB[i * 4];
        a[0] = dropSpots[i][0], a[1] = dropSpots[i][1], a[2] = 0.08f, a[3] = 1.0f;
        b[0] = i == 0 ? 0.25f : 0.0f, b[1] = float(i == 0 ? 0 : i == 1 ? 2 : 1);
    }
    drops.drops = 3;
    lens = drops;
    const Image dropped = shot("drops");
    size_t inside = 0, insideN = 0, outside = 0;
    for (int y = 0; y < dropped.height; y += 2)
        for (int x = 0; x < dropped.width; x += 2) {
            const float qx = ((x + 0.5f) / dropped.width * 2 - 1) * aspect, qy = 1 - (y + 0.5f) / dropped.height * 2;
            bool near = false;
            for (int i = 0; i < 3; ++i) {
                const float dx = qx - dropSpots[i][0], dy = qy - dropSpots[i][1];
                near = near || (dx * dx + dy * dy < 0.12f * 0.12f) || (i == 0 && std::abs(dx) < 0.1f && dy > 0 && dy < 0.35f);
            }
            const size_t at = (size_t(y) * dropped.width + x) * 4;
            int d = 0;
            for (int c = 0; c < 3; ++c) d = std::max(d, std::abs(int(dropped.pixels[at + c]) - int(warped.pixels[at + c])));
            if (near) inside += d > 4, ++insideN;
            else outside += d > 4;
        }
    std::cout << "F05b hurt: desaturation, dimming and tunnel against the reference, mean " << hurtSum / hurtN
              << " levels, worst " << hurtWorst << "; blur: detail at the edges " << sharpEdge << " -> " << blurEdge
              << ", in the middle " << sharpMid << " -> " << blurMid << "; drops: " << inside << " of " << insideN
              << " pixels changed round them, " << outside << " elsewhere\n";
    const bool hurtOk = hurtSum / hurtN < 1.5 && blurEdge < 0.6 * sharpEdge && blurMid < sharpMid &&
                        blurEdge / sharpEdge < blurMid / sharpMid && inside > insideN / 4 && outside == 0;
    // F05c: night vision. The tube's picture; its glow persisting (and fading) once the gain is cut; lightning
    // through the tube; then the lens off again (the final identity check) with no trace left.
    auto meanGreen = [](const Image& a) {
        double sum = 0;
        for (size_t i = 1; i < a.pixels.size(); i += 4) sum += a.pixels[i];
        return sum / (a.pixels.size() / 4);
    };
    lens::Params tube;
    tube.vigMax = 0;
    tube.nvg = true;
    tube.nvgGain = 1.0f;
    tube.nvgTint[0] = 0.35f, tube.nvgTint[1] = 1.0f, tube.nvgTint[2] = 0.45f;
    lens = tube;
    shot("nvg-warm");
    const Image nvgImg = shot("nvg");
    const double lit = meanGreen(nvgImg);
    double fading[3];
    lens::Params cut = tube;
    cut.nvgGain = 0.0f;
    lens = cut;
    for (int i = 0; i < 3; ++i) fading[i] = meanGreen(shot(("nvg-cut-" + std::to_string(i)).c_str()));
    // The steady picture with the gain cut, for what persistence adds on top.
    for (int i = 0; i < 8; ++i) root.renderOneFrame();
    const double floor = meanGreen(shot("nvg-cut-settled"));
    lens::Params flash = tube;
    flash.flash = 0.5f;
    lens = tube;
    shot("nvg-again");
    const double before = meanGreen(shot("nvg-again-2"));
    lens = flash;
    const double flashed = meanGreen(shot("nvg-lightning"));
    std::cout << "F05c night vision: mean green " << lit << " in the tube; gain cut: " << fading[0] << ", " << fading[1]
              << ", " << fading[2] << " (settled " << floor << "); lightning " << before << " -> " << flashed << '\n';
    // (Each shot is two frames; the glow keeps max(v, 0.55 x last frame's), so it is gone within a few frames.)
    const bool nvgOk = lit > 40 && fading[0] - floor > 0.3 && fading[2] - floor < 0.5 * (fading[0] - floor) &&
                       flashed > before + 5;
    // F07c: lightning over the finished picture, mixed in display values as legacy's canvas fill.
    lens::Params overLens = none;
    overLens.flashOver = 0.5f;
    lens = overLens;
    const Image flashImg = shot("lightning-over");
    double flashErr = 0;
    size_t flashN = 0;
    const int flashC[3] = {235, 240, 255};
    for (size_t i = 0; i < flashImg.pixels.size(); i += 4 * 7) {
        for (int c = 0; c < 3; ++c)
            flashErr = std::max(flashErr, std::abs(flashImg.pixels[i + c] - (identity.pixels[i + c] * 0.5 + flashC[c] * 0.5)));
        ++flashN;
    }
    std::cout << "F07c lightning over the picture: " << flashN << " pixels, worst " << flashErr
              << " levels from legacy's display-value blend\n";
    lens = none;
    const Image again = shot("identity-again");
    size_t stale = 0;
    for (size_t i = 0; i < again.pixels.size(); ++i) stale += again.pixels[i] != identity.pixels[i];
    std::cout << "F05a glare: mean rise " << glareNear << " levels near the bright square, " << glareFar
              << " elsewhere; dirt: " << dirtNear << " near, " << dirtFar << " elsewhere; grain in the dark: "
              << grainDark << "; switched off again: " << stale << " bytes differ from the first frame\n";
    const bool ok = flashErr <= 1.0 && nvgOk && hurtOk && mean < 1.5 && over < n / 200 && glareErr / glareN < 1.5 && glareNear > 2 * glareFar && glareNear > 3 && dirtNear > dirtFar &&
                    grainDark > 0.3 && stale == 0;
    if (!ok) throw std::runtime_error("F05a lens check failed");
    std::cout << "F05a lens check passed\n";
}
} // namespace platform
