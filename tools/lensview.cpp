// Offline lens preview (no window): build/lensview out.png [options]
//
// Draws a game frame with the CPU raycaster (or reads --in picture.png) and runs it through a CPU copy of the
// lens shader in src/gfx/LensPass.cpp (the same steps and constants; keep the two in step), with the injury look
// and drops from core/Injury.h. For tuning how the lens and being hurt look when no display is available.
// The CPU world has no sprites, gun or HUD, and its walls are the raycaster's, not the GPU renderer's.
//
//   --in FILE            use this picture instead of rendering one (a screenshot with the lens OFF)
//   --layout N --seed N --time T --weather W --outside --center --yaw RAD --pitch RAD --frames N
//   --lens M             0 off, 1 subtle, 2 full (default 2)
//   --health H           0..100 (default 100)
//   --hit DEG            a hit from this bearing relative to the view (0 ahead, 90 right); repeatable
//   --dmg D              damage of each --hit (default 25)
//   --pulse P            hurt pulse 0..1 (default: 0, or 1 right after --hit with --age 0)
//   --age S              seconds the drops have had to run and dry (default 0.6)
//   --sweat N            N beads of sweat
//   --ads A              aim 0..1
//   --scale S            output scale (default 1: 1200x800)
//   --nvg N              night vision: 1 green phosphor, 2 white phosphor (no persistence in a still)
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "audio/Audio.h"
#include "core/Config.h"
#include "core/Cosmetics.h"
#include "core/Injury.h"
#include "core/Lens.h"
#include "game/Game.h"
#include "raylib.h"

namespace {

struct V3 {
    float r = 0, g = 0, b = 0;
    V3() = default;
    V3(float a, float c, float d) : r(a), g(c), b(d) {}
    V3 operator+(const V3& o) const { return {r + o.r, g + o.g, b + o.b}; }
    V3 operator-(const V3& o) const { return {r - o.r, g - o.g, b - o.b}; }
    V3 operator*(float k) const { return {r * k, g * k, b * k}; }
    V3 operator*(const V3& o) const { return {r * o.r, g * o.g, b * o.b}; }
};
V3 mix(const V3& a, const V3& b, float t) { return a * (1 - t) + b * t; }
float clamp01(float x) { return std::max(0.f, std::min(1.f, x)); }
float smoothstep(float e0, float e1, float x) {
    const float t = clamp01((x - e0) / (e1 - e0));
    return t * t * (3 - 2 * t);
}

struct Tex {
    int w = 0, h = 0;
    std::vector<V3> px;
    V3 at(int x, int y) const {
        x = std::max(0, std::min(w - 1, x));
        y = std::max(0, std::min(h - 1, y));
        return px[static_cast<size_t>(y) * w + x];
    }
    V3 bilinear(float u, float v) const {   // clamp-to-edge, texel centres at (i + 0.5) / w
        const float x = u * w - 0.5f, y = v * h - 0.5f;
        const int x0 = static_cast<int>(std::floor(x)), y0 = static_cast<int>(std::floor(y));
        const float fx = x - x0, fy = y - y0;
        return mix(mix(at(x0, y0), at(x0 + 1, y0), fx), mix(at(x0, y0 + 1), at(x0 + 1, y0 + 1), fx), fy);
    }
};

struct Mips {
    std::vector<Tex> lv;
    void build(const Tex& base) {
        lv.assign(1, base);
        while (lv.back().w > 1 || lv.back().h > 1) {
            const Tex& a = lv.back();
            Tex b;
            b.w = std::max(1, a.w / 2);
            b.h = std::max(1, a.h / 2);
            b.px.resize(static_cast<size_t>(b.w) * b.h);
            for (int y = 0; y < b.h; y++) {
                for (int x = 0; x < b.w; x++) {
                    b.px[static_cast<size_t>(y) * b.w + x] =
                            (a.at(2 * x, 2 * y) + a.at(2 * x + 1, 2 * y) + a.at(2 * x, 2 * y + 1) + a.at(2 * x + 1, 2 * y + 1)) * 0.25f;
                }
            }
            lv.push_back(std::move(b));
        }
    }
    V3 lod(float u, float v, float l) const {   // trilinear, like textureLod
        l = std::max(0.f, std::min(static_cast<float>(lv.size() - 1), l));
        const int l0 = static_cast<int>(std::floor(l));
        const int l1 = std::min(static_cast<int>(lv.size() - 1), l0 + 1);
        return mix(lv[l0].bilinear(u, v), lv[l1].bilinear(u, v), l - l0);
    }
};

// ---- the shader, ported (y runs down here; the GLSL has y up: drop positions and the highlight are flipped) ----
struct Ctx {
    float aspect, distort, aberr, glare, dirtAmt, vig[3], desat, blur, tunnel, dim, lodBias, grain;
    int drops;
    const float* dropA;   // y down here
    const float* dropB;
    const Mips* scene;
    const Mips* bright;
    const Tex* dirt;
    float nvg = 0, nvgGain = 0, nvgTint[3] = {0, 0, 0};
};

void warp(const Ctx& c, float u, float v, float k, float& ou, float& ov) {
    float px = u * 2 - 1, py = v * 2 - 1;
    const float qx = px * c.aspect, qy = py;
    const float s = (1 + k * (qx * qx + qy * qy)) / (1 + k * c.aspect * c.aspect);
    ou = px * s * 0.5f + 0.5f;
    ov = py * s * 0.5f + 0.5f;
}

V3 shade(const Ctx& c, float u0, float v0) {
    float u = u0, v = v0;
    const float qpx = (u * 2 - 1) * c.aspect, qpy = v * 2 - 1;
    float rx = 0, ry = 0, blood = 0, grime = 0, rim = 0, spec = 0;
    for (int i = 0; i < c.drops; i++) {
        const float* a = &c.dropA[i * 4];
        const float* b = &c.dropB[i * 4];
        // y runs down here: the streak goes from the bead up the screen (toward -y).
        if (std::fabs(qpx - a[0]) > a[2] * 1.3f || qpy > a[1] + a[2] * 1.3f || qpy < a[1] - b[0] - a[2] * 1.3f) continue;
        const float fi = static_cast<float>(i);
        // In shader space (y up) as the GLSL does it.
        const float sx = qpx - a[0], sy = -(qpy - a[1]);
        const float ax = a[0], ay = -a[1];
        const float al = std::hypot(ax, ay);
        const float radx = al > 0.001f ? ax / al : 0.f, rady = al > 0.001f ? ay / al : 1.f;
        const bool sweat0 = b[1] > 0.5f && b[1] < 1.5f;
        const float frac = fi * 0.618f - std::floor(fi * 0.618f);
        const float stretch = sweat0 ? 1.f : 1 + 0.5f * frac;
        const float dx = (sx * radx + sy * rady) / stretch, dy = sx * -rady + sy * radx;
        const float ang = std::atan2(dy, dx);
        const float wob = 1 + 0.05f * std::sin(3 * ang + fi * 1.7f) + 0.035f * std::sin(7 * ang + fi * 2.9f) +
                          0.02f * std::sin(13 * ang + fi * 0.6f);
        float d = std::hypot(dx, dy) / (a[2] * wob);
        float h = d < 1 ? std::sqrt(1 - d * d) : 0.f;
        float edge = 1 - smoothstep(0.85f, 1.f, d);
        if (b[0] > 0.0005f && qpy < a[1] && qpy > a[1] - b[0]) {
            const float ty = (a[1] - qpy) / b[0];
            const float dt = std::fabs(qpx - a[0]) / (a[2] * (0.42f + (0.15f - 0.42f) * ty));
            const float th = dt < 1 ? (1 - dt * dt) * 0.5f * (1 - 0.6f * ty) : 0.f;
            if (th > h) {
                h = th;
                edge = 1 - smoothstep(0.7f, 1.f, dt);
                d = dt;
            }
        }
        if (h <= 0) continue;
        const float w = a[3] * edge;
        const bool sweat = b[1] > 0.5f && b[1] < 1.5f;
        rx += (a[0] - qpx) * (sweat ? 1.4f : 0.25f) * h * w;
        ry += (a[1] - qpy) * (sweat ? 1.4f : 0.25f) * h * w;
        const float thick = std::pow(h, 1.6f) * w;
        if (b[1] < 0.5f) blood = std::max(blood, thick); else if (b[1] > 1.5f) grime = std::max(grime, thick);
        const float shine = sweat ? 1.f : 0.6f;
        rim = std::max(rim, w * smoothstep(0.6f, 0.97f, d) * shine);
        const float hx = a[0] - 0.30f * a[2], hy = a[1] - 0.34f * a[2];
        spec = std::max(spec, a[3] * shine * (1 - smoothstep(0.f, 0.35f, std::hypot(qpx - hx, qpy - hy) / a[2])));
    }
    u += rx / c.aspect * 0.5f;
    v += ry * 0.5f;

    float gu, gv;
    warp(c, u, v, c.distort, gu, gv);
    const float qx = (u * 2 - 1) * c.aspect, qy = v * 2 - 1;
    const float fr = c.aberr * (qx * qx + qy * qy);
    const float ru = 0.5f + (gu - 0.5f) * (1 + fr), rv = 0.5f + (gv - 0.5f) * (1 + fr);
    const float bu = 0.5f + (gu - 0.5f) * (1 - fr), bv = 0.5f + (gv - 0.5f) * (1 - fr);
    V3 col(c.scene->lod(clamp01(ru), clamp01(rv), 0).r, c.scene->lod(clamp01(gu), clamp01(gv), 0).g,
           c.scene->lod(clamp01(bu), clamp01(bv), 0).b);

    const float rEdge = c.nvg > 0.5f ? std::hypot((u0 * 2 - 1) * c.aspect, v0 * 2 - 1) / 0.97f : std::hypot(u0 * 2 - 1, v0 * 2 - 1);
    const float soft = c.blur * (0.3f + 0.7f * smoothstep(0.15f, 1.f, rEdge));
    if (soft > 0.01f) {
        const float l = c.lodBias + soft * 2.2f;
        const float ox = (0.004f + 0.012f * soft) / c.aspect, oy = 0.004f + 0.012f * soft;
        auto s = [&](float du, float dv) { return c.scene->lod(clamp01(gu + du), clamp01(gv + dv), l); };
        V3 b = s(0, 0) * 0.28f + s(ox, oy * 0.3f) * 0.18f + s(-ox, -oy * 0.3f) * 0.18f + s(-ox * 0.3f, oy) * 0.18f +
               s(ox * 0.3f, -oy) * 0.18f;
        col = mix(col, b, std::min(1.f, soft * 1.3f));
    }

    V3 avg;
    const V3 d = c.dirt->bilinear(u, v);
    if ((c.glare > 0 || c.dirtAmt > 0) && c.nvg < 0.5f) {
        const V3 g1 = c.bright->lod(gu, gv, 1), g2 = c.bright->lod(gu, gv, 3), g3 = c.bright->lod(gu, gv, 5),
                 g4 = c.bright->lod(gu, gv, 6.5f);
        col = col + (g1 * 0.18f + g2 * 0.30f + g3 * 0.32f + g4 * 0.18f) * (0.5f * c.glare);
        col = col + c.bright->lod(1 - gu, 1 - gv, 4.5f) * V3(0.45f, 0.65f, 1.0f) * (0.10f * c.glare);
        avg = c.bright->lod(0.5f, 0.5f, 12);
        col = col + avg * (0.05f * c.glare);
        const float dust = d.r + d.b * 0.5f;
        const V3 local = c.bright->lod(gu, gv, 3.5f), wide = c.bright->lod(gu, gv, 7);
        const V3 lw = local - wide;
        V3 pointy(std::max(0.f, lw.r), std::max(0.f, lw.g), std::max(0.f, lw.b));
        pointy = pointy * pointy * 3.0f;
        col = col + ((pointy * 1.6f + wide * 0.12f) * dust + pointy * (d.g * 1.4f)) * c.dirtAmt;
        col = col * (1 - 0.035f * c.dirtAmt * d.r);
    } else {
        avg = V3(0.25f, 0.25f, 0.25f);
    }

    col = col * V3(std::exp(-blood * 0.7f), std::exp(-blood * 5.0f), std::exp(-blood * 5.6f)) +
          V3(0.11f, 0.008f, 0.006f) * smoothstep(0.f, 0.3f, blood);
    col = mix(col, col * V3(0.30f, 0.26f, 0.22f) + V3(0.02f, 0.018f, 0.015f), std::min(0.9f, grime * 1.6f));
    col = col * (1 - rim * 0.35f);
    col = col + (V3(0.12f, 0.12f, 0.12f) + avg * 0.8f) * V3(1.0f, 0.97f, 0.94f) * spec;

    if (c.nvg > 0.5f) {
        auto L3 = [](const V3& x) { return x.r * 0.2126f + x.g * 0.7152f + x.b * 0.0722f; };
        float L = L3(col);
        const float haloL = L3(c.scene->lod(clamp01(gu), clamp01(gv), c.lodBias + 3.5f)) * 0.55f +
                            L3(c.scene->lod(clamp01(gu), clamp01(gv), c.lodBias + 5.5f)) * 0.45f;
        const float avgL = L3(c.scene->lod(0.5f, 0.5f, 14));
        const float tpx = (u0 * 2 - 1) * c.aspect, tpy = -(v0 * 2 - 1);
        const float tr = std::hypot(tpx, tpy) / 0.97f;
        const float dropT = (std::exp(-blood * 0.7f) * 0.2126f + std::exp(-blood * 5.0f) * 0.7152f + std::exp(-blood * 5.6f) * 0.0722f)
                            * (1 - 0.73f * std::min(0.9f, grime * 1.6f)) * (1 - rim * 0.35f);
        const float Lsoft = L3(c.scene->lod(clamp01(gu), clamp01(gv), c.lodBias + 2)) * dropT;
        L = L + (Lsoft - L) * smoothstep(0.62f, 0.98f, tr);
        const float gain = c.nvgGain * 5 / (1 + avgL * c.nvgGain * 5 * 1.2f);
        const float e = L * gain + smoothstep(0.35f, 0.85f, haloL) * 0.9f + 0.03f;
        float v = 1 - std::exp(-e * 1.5f);
        auto hash = [](float x, float y) {
            const float s = std::sin(x * 12.9898f + y * 78.233f) * 43758.5453f;
            return s - std::floor(s);
        };
        const float px = std::floor(u0 * 1200), py = std::floor(v0 * 800), tq = 7;
        v += (hash(px + tq * 13, py + tq * 29) - 0.5f) * 0.28f * (1 - smoothstep(0, 0.75f, v));
        v += (hash(px * 0.73f + tq * 7, py * 0.73f + tq * 3) >= 0.9975f ? 1.f : 0.f) * 0.45f * (1 - v);
        const float hpx = u0 * 1200 / 2.6f, hpy = v0 * 800 / 2.6f;
        auto fmodp = [](float a, float m) { return a - m * std::floor(a / m); };
        const float hrx = 1, hry = 1.7320508f;
        const float hax = fmodp(hpx, hrx) - 0.5f, hay = fmodp(hpy, hry) - hry * 0.5f;
        const float hbx = fmodp(hpx - 0.5f, hrx) - 0.5f, hby = fmodp(hpy - hry * 0.5f, hry) - hry * 0.5f;
        const float hx = (hax * hax + hay * hay < hbx * hbx + hby * hby) ? std::hypot(hax, hay) : std::hypot(hbx, hby);
        v *= 1 - 0.06f * smoothstep(0.32f, 0.52f, hx);
        v *= smoothstep(0.004f, 0.012f, std::hypot(tpx - 0.31f, tpy + 0.22f));
        v *= smoothstep(0.002f, 0.008f, std::hypot(tpx + 0.44f, tpy - 0.37f));
        v *= smoothstep(0.003f, 0.009f, std::hypot(tpx - 0.12f, tpy - 0.58f));
        v *= 1 - 0.4f * smoothstep(0.45f, 1.f, tr);
        v *= 1 - smoothstep(0.965f, 1.f, tr);
        col = V3(c.nvgTint[0], c.nvgTint[1], c.nvgTint[2]) * v +
              V3(1 - c.nvgTint[0], 1 - c.nvgTint[1], 1 - c.nvgTint[2]) * (v * v * v * 0.55f);
    }

    const float lum = col.r * 0.2126f + col.g * 0.7152f + col.b * 0.0722f;
    col = mix(col, V3(lum, lum * 0.98f, lum * 0.96f), c.desat);
    col = col * (1 - c.dim);
    col = col * (1 - c.tunnel * smoothstep(0.25f, 1.15f, rEdge));

    if (c.grain > 0) {
        const float lumG = col.r * 0.2126f + col.g * 0.7152f + col.b * 0.0722f;
        const float px = std::floor(u0 * 1200), py = std::floor(v0 * 800);
        const float tq = 5;
        float n = std::sin((px + tq * 17) * 12.9898f + (py + tq * 31) * 78.233f) * 43758.5453f;
        n = n - std::floor(n) - 0.5f;
        col = col + V3(n, n, n) * (0.05f * c.grain * (1 - smoothstep(0.04f, 0.45f, lumG)));
    }
    const float r = std::hypot(u * 2 - 1, v * 2 - 1);
    col = col * (1 - smoothstep(c.vig[0], c.vig[1], r) * c.vig[2]);
    const float eu = std::min(gu, 1 - gu), ev = std::min(gv, 1 - gv);
    col = col * clamp01(std::min(eu, ev) * 30 + 1);
    return col;
}

Tex brightPass(const Tex& s, int w, int h) {   // kBrightFs, at half size
    Tex b;
    b.w = w;
    b.h = h;
    b.px.resize(static_cast<size_t>(w) * h);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const V3 c = s.bilinear((x + 0.5f) / w, (y + 0.5f) / h);
            const float l = c.r * 0.2126f + c.g * 0.7152f + c.b * 0.0722f;
            const float k = smoothstep(0.80f, 1.0f, std::max(l, std::max(c.r, std::max(c.g, c.b)) * 0.92f));
            b.px[static_cast<size_t>(y) * w + x] = c * k;
        }
    }
    return b;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: lensview out.png [options] (see the top of tools/lensview.cpp)\n");
        return 1;
    }
    SetTraceLogLevel(LOG_WARNING);
    const char* out = argv[1];
    std::string in;
    GameOptions o;
    o.classicRenderer = true;
    o.layout = 3;
    o.seed = 7;
    o.enemies = false;
    o.traffic = false;
    o.reinforcements = false;
    int lensMode = 2, frames = 30, sweat = 0, nvg = 0;
    double health = 100, dmg = 25, pulse = -1, age = 0.6, ads = 0, yaw = 1e9, pitch = 1e9, scale = 1;
    bool outside = false, center = false;
    std::vector<double> hits;
    for (int i = 2; i < argc; i++) {
        auto next = [&] { return i + 1 < argc ? argv[++i] : "0"; };
        const std::string a = argv[i];
        if (a == "--in") in = next();
        else if (a == "--layout") o.layout = std::atoi(next());
        else if (a == "--seed") o.seed = std::strtoull(next(), nullptr, 10);
        else if (a == "--time") o.env.time = std::atoi(next());
        else if (a == "--weather") o.env.weather = std::atoi(next());
        else if (a == "--outside") outside = true;
        else if (a == "--center") center = true;
        else if (a == "--yaw") yaw = std::atof(next());
        else if (a == "--pitch") pitch = std::atof(next());
        else if (a == "--frames") frames = std::atoi(next());
        else if (a == "--lens") lensMode = std::atoi(next());
        else if (a == "--health") health = std::atof(next());
        else if (a == "--hit") hits.push_back(std::atof(next()) * 3.14159265358979 / 180.0);
        else if (a == "--dmg") dmg = std::atof(next());
        else if (a == "--pulse") pulse = std::atof(next());
        else if (a == "--age") age = std::atof(next());
        else if (a == "--sweat") sweat = std::atoi(next());
        else if (a == "--ads") ads = std::atof(next());
        else if (a == "--scale") scale = std::atof(next());
        else if (a == "--nvg") nvg = std::atoi(next());
        else {
            std::fprintf(stderr, "unknown option %s\n", a.c_str());
            return 1;
        }
    }

    Tex base;
    if (!in.empty()) {
        Image img = LoadImage(in.c_str());
        if (img.data == nullptr) {
            std::fprintf(stderr, "cannot read %s\n", in.c_str());
            return 1;
        }
        ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        ImageResize(&img, static_cast<int>(cfg::WIDTH * scale), static_cast<int>(cfg::HEIGHT * scale));
        base.w = img.width;
        base.h = img.height;
        base.px.resize(static_cast<size_t>(base.w) * base.h);
        const unsigned char* p = static_cast<const unsigned char*>(img.data);
        for (size_t k = 0; k < base.px.size(); k++) {
            base.px[k] = V3(p[k * 4] / 255.f, p[k * 4 + 1] / 255.f, p[k * 4 + 2] / 255.f);
        }
        UnloadImage(img);
    } else {
        Audio audio;   // never initialised: silent
        Game game(audio, "assets", o);
        game.loadVisualAssets();
        game.newLevel(o.layout);
        if (outside) game.standOutsideStoreyBuilding();
        if (center) game.moveToCenter();
        InputState none;
        game.setInput(none);
        for (int f = 0; f < frames; f++) game.updateGame(1.0 / 60);
        if (yaw < 1e8 || pitch < 1e8) game.setViewForTools(yaw < 1e8 ? yaw : 1e9, pitch < 1e8 ? pitch : 1e9);
        std::vector<uint32_t> rgba;
        game.renderWorldCpu(rgba);
        base.w = cfg::WIDTH;
        base.h = cfg::HEIGHT;
        base.px.resize(rgba.size());
        for (size_t k = 0; k < rgba.size(); k++) {
            const uint32_t c = rgba[k];
            base.px[k] = V3((c & 255) / 255.f, ((c >> 8) & 255) / 255.f, ((c >> 16) & 255) / 255.f);
        }
    }

    // Lens and injury parameters, as Game::lensParams builds them.
    lens::Params p = lens::params(lensMode, ads, false, 0);
    if (!p.on) p.vigMax = 0;
    injury::LensDrops drops;
    for (double h : hits) drops.splash(h, dmg / 30.0);
    for (int s = 0; s < sweat; s++) drops.sweatBead();
    for (double t = 0; t < age; t += 1.0 / 60) drops.update(1.0 / 60);
    if (pulse < 0) pulse = hits.empty() ? 0 : std::max(0.0, 1 - age * 1.8);
    const injury::Look look = injury::look(health, pulse, 0);
    p.desat = look.desat;
    p.blur = look.blur;
    p.tunnel = look.tunnel;
    p.dim = look.dim;
    std::vector<float> dropA, dropB;
    const float aspect = static_cast<float>(cfg::WIDTH) / cfg::HEIGHT;
    for (const injury::Drop& d : drops.drops()) {
        float ox = d.x * aspect, oy = d.y;
        if (nvg > 0) lens::intoTube(d.x, d.y, aspect, ox, oy);
        dropA.insert(dropA.end(), {ox, oy, d.r, d.alpha()});
        dropB.insert(dropB.end(), {d.trail, static_cast<float>(d.kind), 0, 0});
    }

    Mips scene, bright;
    scene.build(base);
    bright.build(brightPass(base, cfg::WIDTH / 2, cfg::HEIGHT / 2));
    Tex dirt;
    {
        const std::vector<uint8_t> m = lens::dirtMap(640, 427, 0x5EEDu);
        dirt.w = 640;
        dirt.h = 427;
        dirt.px.resize(640 * 427);
        for (size_t k = 0; k < dirt.px.size(); k++) dirt.px[k] = V3(m[k * 4] / 255.f, m[k * 4 + 1] / 255.f, m[k * 4 + 2] / 255.f);
    }
    Ctx c{aspect, p.distortion, p.aberration, p.glare, p.dirt, {p.vigR0, p.vigR1, p.vigMax}, p.desat, p.blur, p.tunnel,
          p.dim, std::log2(static_cast<float>(base.w) / cfg::WIDTH), p.grain, static_cast<int>(drops.drops().size()),
          dropA.data(), dropB.data(), &scene, &bright, &dirt};
    if (nvg > 0 && nvg < cosmetics::kNvgCount) {
        const cosmetics::NvgDef& nd = cosmetics::nvg(nvg);
        c.nvg = 1;
        c.nvgGain = static_cast<float>(nd.gain);
        c.nvgTint[0] = nd.tint.r / 255.f;
        c.nvgTint[1] = nd.tint.g / 255.f;
        c.nvgTint[2] = nd.tint.b / 255.f;
        c.vig[2] = 0;
        c.glare = 0;
        c.desat = 0;
        c.grain = 0;
    }
    if (!p.needed() && nvg == 0) c = Ctx{aspect, 0, 0, 0, 0, {0, 0, 0}, 0, 0, 0, 0, 0, 0, 0, nullptr, nullptr, &scene, &bright, &dirt};

    const int W = base.w, H = base.h;
    Image outImg = GenImageColor(W, H, BLACK);
    unsigned char* op = static_cast<unsigned char*>(outImg.data);
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            const V3 v = shade(c, (x + 0.5f) / W, (y + 0.5f) / H);
            unsigned char* q = &op[(static_cast<size_t>(y) * W + x) * 4];
            q[0] = static_cast<unsigned char>(clamp01(v.r) * 255 + 0.5f);
            q[1] = static_cast<unsigned char>(clamp01(v.g) * 255 + 0.5f);
            q[2] = static_cast<unsigned char>(clamp01(v.b) * 255 + 0.5f);
            q[3] = 255;
        }
    }
    const bool ok = ExportImage(outImg, out);
    UnloadImage(outImg);
    std::printf("%s %s (lens %d, health %.0f, %zu drops)\n", ok ? "wrote" : "FAILED", out, lensMode, health,
                drops.drops().size());
    return ok ? 0 : 1;
}
