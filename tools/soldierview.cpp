// Offline animation sheet: renders the soldier model through a walk cycle, a run cycle, a civilian running and
// a few seconds of standing still, with the game's own software rasteriser (no window needed).
//
//   make soldierview && build/soldierview out.png [yaw]

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "game/Game.h"
#include "gfx/Raster3D.h"
#include "raylib.h"

int main(int argc, char** argv) {
    SetTraceLogLevel(LOG_WARNING);
    const std::string path = argc > 1 ? argv[1] : "soldiers.png";
    const double yaw = argc > 2 ? std::atof(argv[2]) : 1.5708;   // default: side on, walking to the right
    const int cols = 8, rows = 5, cw = 180, ch = 250;
    const int W = cols * cw, H = rows * ch;
    std::vector<uint32_t> img(static_cast<size_t>(W) * H);
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            const int g = 150 + ((y / ch) & 1) * 12;
            img[static_cast<size_t>(y) * W + x] = 0xFF000000u | static_cast<uint32_t>(g + 10) << 16 | static_cast<uint32_t>(g + 4) << 8 | static_cast<uint32_t>(g);
        }
    }

    SoldierLook soldier{RGBA(120, 112, 84), RGBA(84, 78, 58), RGBA(110, 104, 80), RGBA(96, 90, 66), RGBA(104, 98, 74),
                        RGBA(52, 50, 44), RGBA(198, 150, 112)};
    SoldierLook civ{RGBA(56, 96, 132), RGBA(40, 70, 98), RGBA(70, 66, 58), RGBA(56, 96, 132), RGBA(210, 210, 214),
                    RGBA(30, 30, 34), RGBA(198, 150, 112), 1};
    civ.civilian = true;

    for (int r = 0; r < rows; r++) {
        for (int c = 0; c < cols; c++) {
            SoldierPose p;
            SoldierLook lk = soldier;
            const double t = static_cast<double>(c) / cols;   // fraction of a gait cycle
            switch (r) {
                case 0:   // patrol walk, rifle at low ready
                    p.walk = t * 2 * 3.14159265;
                    p.speed01 = 82 / 120.0;
                    p.run = runBlend(82);
                    p.idle = 3.0;
                    break;
                case 1:   // running, rifle carried
                    p.walk = t * 2 * 3.14159265;
                    p.speed01 = 1;
                    p.run = runBlend(178);
                    p.idle = 3.0;
                    break;
                case 2:   // running with the rifle shouldered
                    p.walk = t * 2 * 3.14159265;
                    p.speed01 = 1;
                    p.run = runBlend(178);
                    p.raise = 1;
                    p.idle = 3.0;
                    break;
                case 3:   // a civilian running
                    p.walk = t * 2 * 3.14159265;
                    p.speed01 = 1;
                    p.run = runBlend(178);
                    p.armed = false;
                    lk = civ;
                    break;
                default:   // standing still for 24 seconds: breathing, sway, weight shifting from leg to leg
                    p.idle = c * 3.0;
                    p.raise = c >= 4 ? 1 : 0;
                    break;
            }
            m3::Xform xf;
            xf.r = m3::Mat3::rotY(yaw);
            xf.t = {0, 0, 3.0};
            m3::Camera cam;
            cam.f = 200 * 3.0;
            cam.cx = c * cw + cw / 2.0;
            cam.cy = r * ch + ch - 22;
            cam.nearZ = 0.1;
            m3::Light light;
            light.dir = {-0.45, 0.75, -0.5};
            light.ambient = 0.5;
            m3::RasterOut out;
            if (!m3::rasterize(buildSoldierModel(p, lk, true), xf, cam, light, W, H, nullptr, 1.0, out)) {
                continue;
            }
            for (int y = 0; y < out.h; y++) {
                for (int x = 0; x < out.w; x++) {
                    const uint32_t s = out.rgba[static_cast<size_t>(y) * out.w + x];
                    const uint32_t a = s >> 24;
                    const int X = out.x0 + x, Y = out.y0 + y;
                    if (a == 0 || X < 0 || Y < 0 || X >= W || Y >= H) {
                        continue;
                    }
                    uint32_t& d = img[static_cast<size_t>(Y) * W + X];
                    uint32_t res = 0xFF000000u;
                    for (int k = 0; k < 24; k += 8) {
                        const uint32_t sc = (s >> k) & 255, dc = (d >> k) & 255;
                        res |= ((sc * a + dc * (255 - a)) / 255) << k;
                    }
                    d = res;
                }
            }
            // The ground line, so lifted feet and sinking hips show.
            for (int x = c * cw + 10; x < (c + 1) * cw - 10; x++) {
                img[static_cast<size_t>(r * ch + ch - 22) * W + x] = 0xFF303030u;
            }
        }
    }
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
