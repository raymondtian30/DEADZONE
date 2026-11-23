// Offline animation sheet: renders the soldier model through a walk cycle, a run cycle, running unarmed and
// a few seconds of standing still, with the game's own software rasteriser (no window needed).
//
//   make soldierview && build/soldierview out.png [yaw]
//
// The poses, look and layout are game/SoldierSheet.h, shared with the OGRE port (`fpsgame-ogre --soldierview`, V08).

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "game/SoldierSheet.h"
#include "gfx/Raster3D.h"
#include "raylib.h"

int main(int argc, char** argv) {
    using namespace soldiersheet;
    SetTraceLogLevel(LOG_WARNING);
    const std::string path = argc > 1 ? argv[1] : "soldiers.png";
    const double yaw = argc > 2 ? std::atof(argv[2]) : 1.5708;   // default: side on, walking to the right
    const int W = kWidth, H = kHeight;
    std::vector<uint32_t> img(static_cast<size_t>(W) * H);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) img[static_cast<size_t>(y) * W + x] = background(y);
    for (int r = 0; r < kRows; r++) {
        for (int c = 0; c < kCols; c++) {
            m3::Xform xf;
            xf.r = m3::Mat3::rotY(yaw);
            xf.t = {0, 0, kDistance};
            m3::Camera cam;
            cam.f = kFocal;
            cam.cx = c * kCellW + kCellW / 2.0;
            cam.cy = r * kCellH + kGround;
            cam.nearZ = 0.1;
            m3::Light light;
            light.dir = {-0.45, 0.75, -0.5};
            light.ambient = 0.5;
            m3::RasterOut out;
            if (!m3::rasterize(buildSoldierModel(pose(r, c), look(), 2), xf, cam, light, W, H, nullptr, 1.0, out)) continue;
            for (int y = 0; y < out.h; y++) {
                for (int x = 0; x < out.w; x++) {
                    const uint32_t s = out.rgba[static_cast<size_t>(y) * out.w + x];
                    const uint32_t a = s >> 24;
                    const int X = out.x0 + x, Y = out.y0 + y;
                    if (a == 0 || X < 0 || Y < 0 || X >= W || Y >= H) continue;
                    uint32_t& d = img[static_cast<size_t>(Y) * W + X];
                    uint32_t res = 0xFF000000u;
                    for (int k = 0; k < 24; k += 8) {
                        const uint32_t sc = (s >> k) & 255, dc = (d >> k) & 255;
                        res |= ((sc * a + dc * (255 - a)) / 255) << k;
                    }
                    d = res;
                }
            }
        }
    }
    groundLines(img);
    Image im{};
    im.data = img.data();
    im.width = W;
    im.height = H;
    im.mipmaps = 1;
    im.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    ExportImage(im, path.c_str());
    std::printf("%s\n", path.c_str());
    return 0;
}
