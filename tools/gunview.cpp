// Offline model viewer: renders each weapon with the game's 3D code into
// PNG files (software rasteriser, no window needed).
//
//   make gunview && build/gunview out_dir [--fit optic,muzzle,grip,mag,laser,rail,light,magnifier,mount] [weapon_id ...]
//   (GV_MAGIN=1 shows a fitted magnifier flipped in)
//   (--bare drops the hands; --fit takes attachment ids from core/Attachments.h, 0 = stock; --can fits the
//   suppressor in every view)
//
// The views, poses and decorations are gfx/GunViews.h, shared with the OGRE port (`fpsgame-ogre --gunview`, V08).

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "gfx/GunViews.h"
#include "gfx/Raster3D.h"
#include "raylib.h"

int main(int argc, char** argv) {
    SetTraceLogLevel(LOG_WARNING);
    const gunviews::Args args = gunviews::parse(argc, argv, 1);
    const m3::Camera cam = gunviews::camera();
    m3::Light light;
    light.perPixel = true;
    for (int id : args.ids) {
        for (int view = 0; view < gunviews::viewCount(args); view++) {
            const gunviews::Shot s = gunviews::shot(args, id, view);
            std::vector<unsigned char> px(static_cast<size_t>(gunviews::kWidth) * gunviews::kHeight * 4);
            for (int y = 0; y < gunviews::kHeight; y++)
                for (int x = 0; x < gunviews::kWidth; x++) gunviews::put(px, x, y, gunviews::background(y));
            m3::RasterClip clip;
            clip.alwaysSupersample = true;
            m3::RasterOut ro;
            if (m3::rasterize(s.gun.model, s.xf, cam, light, gunviews::kWidth, gunviews::kHeight, nullptr, 1.0, ro, clip)) {
                for (int y = 0; y < ro.h; y++) {
                    for (int x = 0; x < ro.w; x++) {
                        const uint32_t c = ro.rgba[static_cast<size_t>(y) * ro.w + x];
                        const int al = static_cast<int>(c >> 24);
                        if (al == 0) continue;
                        unsigned char* d = &px[(static_cast<size_t>(ro.y0 + y) * gunviews::kWidth + ro.x0 + x) * 4];
                        d[0] = static_cast<unsigned char>(((c & 255) * al + d[0] * (255 - al)) / 255);
                        d[1] = static_cast<unsigned char>((((c >> 8) & 255) * al + d[1] * (255 - al)) / 255);
                        d[2] = static_cast<unsigned char>((((c >> 16) & 255) * al + d[2] * (255 - al)) / 255);
                    }
                }
            }
            const m3::V3 mp = gunviews::decorate(px, s);
            const std::string name = gunviews::fileName(args, id, view);
            Image im{};
            im.data = px.data();
            im.width = gunviews::kWidth;
            im.height = gunviews::kHeight;
            im.mipmaps = 1;
            im.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
            ExportImage(im, name.c_str());
            std::printf("%s  polys %zu  muzzle screen %.0f,%.0f\n", name.c_str(), s.gun.model.polys.size(), mp.x, mp.y);
        }
    }
    return 0;
}
