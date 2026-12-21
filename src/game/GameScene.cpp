#include <algorithm>
#include "gfx/ClassicAtmosphere.h"
#include <cmath>

#include "core/Parallel.h"
#include "core/PerfStats.h"
#include "effects/Blast.h"
#include "game/Game.h"
#include "game/RayMath.h"
#include "game/TiltScope.h"
#include "game/RayMath.h"
#include "gfx/Canvas.h"
#include "gfx/WorldProjection.h"
#include "game/WorldSprites.h"
#include "ui/Menus.h"

using namespace cfg;

namespace {

bool plainConcreteSeams(WallMat m) {
    return m == WallMat::Concrete || m == WallMat::Plaster;
}

} // namespace

// ============================================================
// FRAME
// ============================================================

void Game::render(Canvas& g) {
    renderSerial++;
    hudThisFrame = true;
    refreshWindowRows();
    // Orbiting the camera in third person: draw as if the player had turned, then put the real aim back.
    const double realAngle = player.angle, realPitch = player.pitch;
    if (thirdPerson) {
        player.angle += orbitYaw;
        player.pitch = std::max(-pitchMax(), std::min(pitchMax(), player.pitch + orbitPitch));
    }
    renderWorld(g);
    hudThisFrame = false;
    player.angle = realAngle;
    player.pitch = realPitch;
}

void Game::renderWorld(Canvas& g) {
    // Behind a scope the whole picture is magnified (the field of view narrows, see viewFov); the scope itself is the 3D
    // model in the view (drawViewmodel): one smooth picture, like looking through a red dot with more zoom.
    // The world and what is in your hands are seen through the lens (core/Lens.h); the HUD is drawn over it.
    const lens::Params lp = lensParams();
    const bool lensOn = lp.needed() && g.beginLens();
    nvgShader_ = lensOn && lp.nvg;
    {
        PERF_SCOPE("renderScene");
        renderScene(g);
    }
    {
        PERF_SCOPE("vignette+weather+nvg");
        if ((!lensOn || !lp.on) && !(lensOn && lp.nvg)) {
            applyVignette(g);   // the lens optics have their own (the pass may run for injury alone); the tube too
        }
        drawWeather(g, !lensOn || lp.nvg);   // a lightning flash under night vision goes through the tube
        drawNvgOverlay(g);
    }
    drawHeldItems(g);
    if (!lensOn && lp.injured()) {
        drawInjuryFallback(g, lp);   // the lens shader is unavailable: plain overlays, so hits still show
    }
    if (lensOn) {
        PERF_SCOPE("lens");
        g.endLens(lp);
        if (!lp.nvg) {
            drawLightningFlash(g);   // after the lens, so its glare does not amplify the flash past LIGHTNING SOFT
        }
    }
    PERF_SCOPE("drawHUD");
    drawHUD(g);
}

void Game::renderWorldCpu(std::vector<uint32_t>& rgbaOut) {
    refreshWindowRows();
    const int horizon = std::max(-HEIGHT, std::min(HEIGHT * 2, static_cast<int>(cameraHorizon())));
    renderWorldPixels(horizon);
    rgbaOut = worldRgba;
}

// The classic raycaster's photo textures. Called by the program after it makes the Game (the simulation does not
// load images); without them the procedural material is used.
void Game::loadVisualAssets() {
    // The procedural material remains a reliable no-asset fallback.
    if (!loadPixelImage(assetsDir + "/concrete-wall-photoreal.png", wallTexture)) {
        wallTexture = PixelImage{};
    }
    if (!loadPixelImage(assetsDir + "/concrete-floor-photoreal.png", floorTexture)) {
        floorTexture = PixelImage{};
    }
}

// Night vision: tinted wash and a round binocular view with black corners.
void Game::drawNvgOverlay(Canvas& g) const {
    if (!nvgOn || profile_.nvg == 0 || nvgShader_) {
        return;
    }
    const RGBA t = cosmetics::nvg(profile_.nvg).tint;
    g.setColor(RGBA(t.r, t.g, t.b, 34));
    g.fillRect(0, 0, WIDTH, HEIGHT);
    const int cx = WIDTH / 2;
    const int cy = HEIGHT / 2;
    const int R = 455;
    g.setColor(RGBA(0, 0, 0, 255));
    g.fillRect(0, 0, WIDTH, cy - R);
    g.fillRect(0, cy + R, WIDTH, HEIGHT - (cy + R));
    g.fillRect(0, cy - R, cx - R, R * 2);
    g.fillRect(cx + R, cy - R, WIDTH - (cx + R), R * 2);
    int cornerW = static_cast<int>(R * 0.5) + 4;
    int maskR = R + cornerW / 2;
    g.setStroke(cornerW);
    g.drawOval(cx - maskR, cy - maskR, maskR * 2, maskR * 2);
    g.setColor(RGBA(0, 0, 0, 160));
    g.setStroke(18);
    g.drawOval(cx - R, cy - R, R * 2, R * 2);
    g.setStroke(1);
}

void Game::renderBackdrop(Canvas& g, double dt) {
    timeNow += dt;
    updateEnvironment(dt);
    const double realAngle = player.angle, realPitch = player.pitch;
    backdropYaw_ = normAng(backdropYaw_ + dt * 0.07);
    player.angle = realAngle + backdropYaw_;
    player.pitch = 0.02;
    renderScene(g);
    applyVignette(g);
    drawWeather(g);
    player.angle = realAngle;
    player.pitch = realPitch;
}

// ============================================================
// SCENE
// ============================================================

void Game::renderScene(Canvas& g) {
    canvasGl_ = g.canDrawGl();
    sceneEye_ = eye();
    const Affine sceneTransform = g.getTransform();
    const Vec2 shift = shakeOffset();
    g.translate(shift.x, shift.y);

    int horizon = static_cast<int>(cameraHorizon());
    horizon = std::max(-HEIGHT, std::min(HEIGHT * 2, horizon));

    // Lean = real eye offset (leanEyeX/Y) + camera roll about the centre.
    if (leanRoll() != 0) {
        // Clear any sliver exposed at the corners by the roll.
        g.setColor(pal::ScopeBlack);
        g.fillRect(0, 0, WIDTH, HEIGHT);
    }
    applyLeanRoll(g);

    // The world pass (floor, ceiling, walls, doors) is rendered on the CPU
    // into worldPx, uploaded once, and drawn through the lean transform.
    {
        PERF_SCOPE("renderWorldPixels");
        renderWorldPixels(horizon);
    }
    bool cpuEdited = gpuWorldFrame && nvgOn && profile_.nvg > 0 && !nvgShader_;   // (CPU night vision recolours it)
    {
        PERF_SCOPE("applyAimFocus");
        cpuEdited = applyAimFocus() || cpuEdited;
    }
    {
        // The GPU's own frame is drawn as it is, with no upload, unless the CPU changed the picture (#205).
        PERF_SCOPE("drawPixels upload");
        const bool direct = gpuWorldFrame && !cpuEdited && gpu
                            && g.drawGlTexture(gpu->colorTexture(), WIDTH, HEIGHT, leanRoll() != 0);
        if (!direct) {
            g.drawPixels(worldRgba.data(), WIDTH, HEIGHT, leanRoll() != 0);
        }
    }

    drawThirdPersonPlayer(g);
    {
        PERF_SCOPE("drawHeli+ropes");
        drawHeli(g);    // the reinforcement helicopter (GameHeliRender.cpp), then its ropes and the men on them
        drawRopes(g);
    }
    {
        PERF_SCOPE("drawEnemies");
        drawEnemies(g);
    }
    PERF_SCOPE("scene sprites+fx");
    drawItemDrops(g);
    drawObjectiveProps(g);
    drawGrenades(g);
    drawTrajectory(g);
    drawParticles(g);
    drawFireballs(g);
    drawSmoke(g);

    // Fine blue haze at the vanishing point hides the transition between
    // distant panels and geometry and gives the space volume.
    // Thickest at the horizon and fading out both ways: it used to run from nothing above to its full strength at
    // its lower edge and stop there, a hard band across the view (darker below it), plainest at dusk, night and in fog.
    // (Unclamped: off the top or bottom of the screen the canvas clips it, and the fade keeps its slope.)
    // #798: not over the GPU world (its shader already fogs by distance and height, and the band stacked a second
    // haze on it), and in the time and weather's own fog colour, as strong as its fog is thick (it was a fixed blue:
    // blue at night, in an orange dusk and in grey fog).
    if (!gpuWorldFrame) {
        constexpr double kRefDist = 1500;                       // the band stands for haze about this far off...
        const double clearDay = kRefDist * 0.038 / 255.0;       // ...which is this thick at the default fog scale
        const int a = static_cast<int>(std::lround(std::clamp(34.0 * envLook.fogAmount(kRefDist) / clearDay, 0.0, 60.0)));
        if (a > 0) {
            const RGBA c = envLook.fog;
            g.fillVerticalGradient(0, horizon - 46, WIDTH, 46, c.withAlpha(0), c.withAlpha(a));
            g.fillVerticalGradient(0, horizon, WIDTH, 78, c.withAlpha(a), c.withAlpha(0));
        }
    }
    drawTracers(g);

    g.setTransform(sceneTransform);
    sceneEye_.reset();
}

// Down the sights the eye holds the middle of the picture sharp and the rest of the view goes soft: the world
// outside the sight picture is blurred in worldRgba, more the further out and the more the sights are up.
// Not used behind a scope lens (the lens has its own ring) or in third person.
bool Game::applyAimFocus() {
    if (ads01 < 0.04 || thirdPerson) {
        return false;
    }
    constexpr int S = 4;
    constexpr int sw = WIDTH / S, sh = HEIGHT / S;
    static std::vector<uint32_t> small, tmp;
    small.assign(static_cast<size_t>(sw) * sh, 0u);
    tmp.assign(static_cast<size_t>(sw) * sh, 0u);
    auto ch = [](uint32_t c, int k) { return static_cast<int>((c >> (8 * k)) & 255u); };
    // Down to a quarter size by averaging 4x4 blocks.
    parallelFor(0, sh, [&](int yBegin, int yEnd) {
        for (int y = yBegin; y < yEnd; y++) {
            for (int x = 0; x < sw; x++) {
                int sum[3] = {0, 0, 0};
                for (int j = 0; j < S; j++) {
                    const uint32_t* row = &worldRgba[static_cast<size_t>(y * S + j) * WIDTH + x * S];
                    for (int i = 0; i < S; i++) {
                        for (int k = 0; k < 3; k++) {
                            sum[k] += ch(row[i], k);
                        }
                    }
                }
                small[static_cast<size_t>(y) * sw + x] = 0xFF000000u | (static_cast<uint32_t>(sum[2] / (S * S)) << 16)
                        | (static_cast<uint32_t>(sum[1] / (S * S)) << 8) | static_cast<uint32_t>(sum[0] / (S * S));
            }
        }
    });
    // Two box passes each way: a soft blur about 10 px wide at full size.
    auto box = [&](const std::vector<uint32_t>& in, std::vector<uint32_t>& out, bool horizontal) {
        parallelFor(0, sh, [&](int yBegin, int yEnd) {
            for (int y = yBegin; y < yEnd; y++) {
                for (int x = 0; x < sw; x++) {
                    int sum[3] = {0, 0, 0};
                    for (int d = -1; d <= 1; d++) {
                        const int xx = std::max(0, std::min(sw - 1, x + (horizontal ? d : 0)));
                        const int yy = std::max(0, std::min(sh - 1, y + (horizontal ? 0 : d)));
                        const uint32_t c = in[static_cast<size_t>(yy) * sw + xx];
                        for (int k = 0; k < 3; k++) {
                            sum[k] += ch(c, k);
                        }
                    }
                    out[static_cast<size_t>(y) * sw + x] = 0xFF000000u | (static_cast<uint32_t>(sum[2] / 3) << 16)
                            | (static_cast<uint32_t>(sum[1] / 3) << 8) | static_cast<uint32_t>(sum[0] / 3);
                }
            }
        });
    };
    for (int pass = 0; pass < 2; pass++) {
        box(small, tmp, true);
        box(tmp, small, false);
    }
    // Blend the soft copy over the sharp picture, by distance from the middle. The falloff and the sample positions
    // depend only on the pixel, so they are worked out once (tables), not per frame.
    struct FocusTables {
        std::vector<double> fall;   // smoothstep of the distance from the middle per pixel; < 0: sharp, skip
        std::vector<int> x0, y0;
        std::vector<double> tx, ty;
    };
    static const FocusTables tab = [] {
        FocusTables f;
        f.fall.resize(static_cast<size_t>(WIDTH) * HEIGHT);
        f.x0.resize(WIDTH);
        f.tx.resize(WIDTH);
        f.y0.resize(HEIGHT);
        f.ty.resize(HEIGHT);
        for (int x = 0; x < WIDTH; x++) {
            const double fx = std::max(0.0, std::min(sw - 1.001, (x + 0.5) / S - 0.5));
            f.x0[static_cast<size_t>(x)] = static_cast<int>(fx);
            f.tx[static_cast<size_t>(x)] = fx - f.x0[static_cast<size_t>(x)];
        }
        for (int y = 0; y < HEIGHT; y++) {
            const double fy = std::max(0.0, std::min(sh - 1.001, (y + 0.5) / S - 0.5));
            f.y0[static_cast<size_t>(y)] = static_cast<int>(fy);
            f.ty[static_cast<size_t>(y)] = fy - f.y0[static_cast<size_t>(y)];
            const double ny = (y + 0.5 - HEIGHT / 2.0) / (HEIGHT / 2.0);
            for (int x = 0; x < WIDTH; x++) {
                const double nx = (x + 0.5 - WIDTH / 2.0) / (WIDTH / 2.0);
                double t = (std::sqrt(nx * nx + ny * ny) - 0.3) / 0.55;
                double fall = -1;
                if (t > 0) {
                    t = std::min(1.0, t);
                    fall = t * t * (3 - 2 * t);
                }
                f.fall[static_cast<size_t>(y) * WIDTH + x] = fall;
            }
        }
        return f;
    }();
    const double strength = ads01 * 0.6;
    parallelFor(0, HEIGHT, [&](int yBegin, int yEnd) {
        for (int y = yBegin; y < yEnd; y++) {
            const int y0 = tab.y0[static_cast<size_t>(y)];
            const double ty = tab.ty[static_cast<size_t>(y)];
            const double* fallRow = &tab.fall[static_cast<size_t>(y) * WIDTH];
            for (int x = 0; x < WIDTH; x++) {
                if (fallRow[x] < 0) {
                    continue;
                }
                const double w = fallRow[x] * strength;
                const int x0 = tab.x0[static_cast<size_t>(x)];
                const double tx = tab.tx[static_cast<size_t>(x)];
                const uint32_t c00 = small[static_cast<size_t>(y0) * sw + x0], c10 = small[static_cast<size_t>(y0) * sw + x0 + 1];
                const uint32_t c01 = small[static_cast<size_t>(y0 + 1) * sw + x0], c11 = small[static_cast<size_t>(y0 + 1) * sw + x0 + 1];
                uint32_t& px = worldRgba[static_cast<size_t>(y) * WIDTH + x];
                uint32_t out = 0xFF000000u;
                for (int k = 0; k < 3; k++) {
                    const double soft = (ch(c00, k) * (1 - tx) + ch(c10, k) * tx) * (1 - ty)
                            + (ch(c01, k) * (1 - tx) + ch(c11, k) * tx) * ty;
                    const double v = ch(px, k) * (1 - w) + soft * w;
                    out |= static_cast<uint32_t>(v) << (8 * k);
                }
                px = out;
            }
        }
    });
    return true;
}

void Game::renderWorldPixels(int horizon) {
    floorDepthFresh = false;   // a new pixDepth / groundDepth this frame, whichever renderer draws it
    gpuWorldFrame = renderWorldGpu();
    tiltCam = gpuWorldFrame;   // only the GPU world really tilts; the raycaster slides its picture
    gpuFailed = !gpuWorldFrame && !options.classicRenderer;
    // Prepare the software viewmodel on either world path, overlapping the GPU when available.
    prepareViewmodel();
    if (gpuWorldFrame) {
        finishWorldGpu();
        if (!(nvgOn && profile_.nvg > 0) || nvgShader_) {
            return;
        }
    } else {
        const Vec2 e = eye();
        classicEyeHeight_ = eyeFrac();
        renderGroundAndCeiling(horizon, e.x, e.y);

        // Each ray owns its own screen columns and zbuffer slot, so the wall
        // pass splits cleanly across threads.
        parallelFor(0, NUM_RAYS, [&](int begin, int end) {
            for (int i = begin; i < end; i++) {
                drawWallColumn(i, horizon, e.x, e.y);
            }
        });
        if (onStairs) drawClassicStairwell(horizon, e);
        w3d::MeshData veils;
        addAtmosphere(veils);
        classic::atmosphere(veils, e.x, e.y, classicEyeHeight_ * WALL_WORLD_HEIGHT, player.angle,
                            focal(), horizon, WIDTH, HEIGHT, pixDepth.data(), worldPx.data());
    }

    // 0x00RRGGBB -> RGBA8 bytes (0xAABBGGRR on little-endian) for upload.
    // With night vision on, the image is amplified and re-tinted on the way.
    // The GPU already returned RGBA. Read it in place for software night vision
    // instead of converting the entire frame into worldPx and reading it back.
    const uint32_t* src = gpuWorldFrame ? worldRgba.data() : worldPx.data();
    uint32_t* dst = worldRgba.data();
    if (nvgOn && profile_.nvg > 0 && !nvgShader_) {   // (the lens shader's tube is far better: GameScene renderWorld)
        const cosmetics::NvgDef& nd = cosmetics::nvg(profile_.nvg);
        const int gain = static_cast<int>(nd.gain * nvgbat::flicker(nvgCharge, timeNow) * 256);
        const int highWeight = gpuWorldFrame ? 29 : 77, lowWeight = gpuWorldFrame ? 77 : 29;
        const int tr = nd.tint.r, tg = nd.tint.g, tb = nd.tint.b;
        const uint32_t frame = static_cast<uint32_t>(timeNow * 30);
        parallelFor(0, HEIGHT, [&](int yBegin, int yEnd) {
            for (int y = yBegin; y < yEnd; y++) {
                for (int x = 0; x < WIDTH; x++) {
                    uint32_t c = src[y * WIDTH + x];
                    int lum = (static_cast<int>((c >> 16) & 255) * highWeight + static_cast<int>((c >> 8) & 255) * 150
                               + static_cast<int>(c & 255) * lowWeight) >> 8;
                    uint32_t h = (static_cast<uint32_t>(x) * 73856093u) ^ (static_cast<uint32_t>(y) * 19349663u)
                            ^ (frame * 83492791u);
                    int grain = static_cast<int>((h >> 13) & 31) - 15;
                    int v = std::max(0, std::min(255, ((lum * gain) >> 8) + 16 + grain));
                    uint32_t r = static_cast<uint32_t>(v * tr / 255);
                    uint32_t gg = static_cast<uint32_t>(v * tg / 255);
                    uint32_t b = static_cast<uint32_t>(v * tb / 255);
                    dst[y * WIDTH + x] = 0xFF000000u | (b << 16) | (gg << 8) | r;
                }
            }
        });
        return;
    }
    parallelFor(0, HEIGHT, [&](int yBegin, int yEnd) {
        for (int i = yBegin * WIDTH; i < yEnd * WIDTH; i++) {
            uint32_t c = src[i];
            dst[i] = 0xFF000000u | ((c & 0xFFu) << 16) | (c & 0xFF00u) | ((c >> 16) & 0xFFu);
        }
    });
}

// Look up through the active flight. The ceiling intersection must still be
// inside the opening, then the destination floor owns the rest of the ray.
void Game::drawClassicStairwell(int horizon, Vec2 e) {
    if (horizon <= 0) return;
    for (const Stair& s : stairs) {
        if (!s.up || !s.rect.contains(e.x, e.y) || s.toLevel == curLevel ||
            s.toLevel < 0 || s.toLevel >= static_cast<int>(levels.size())) continue;
        const LevelData& upper = levels[s.toLevel];
        if (upper.gridStart.empty()) return;
        const double opening = std::max(0.0, 1.0 - classicEyeHeight_) * projScale();
        const double ceiling = (2.0 - classicEyeHeight_) * projScale();
        for (int x = 0; x < WIDTH; ++x) {
            const double dx = viewDirX[x], dy = viewDirY[x];
            const double exit = raymath::rayBoxExit(e.x, e.y, dx, dy, s.rect) / viewInvCos[x];
            if (exit <= 0 || opening >= horizon * exit) continue;
            double hit = VIEW_DIST;
            RGBA tint(150, 146, 136);
            raymath::traverseGrid(e.x, e.y, dx, dy, hit, upper.gridW, upper.gridH,
                [&](size_t cell, double, double end) {
                    for (int j = upper.gridStart[cell]; j < upper.gridStart[cell + 1]; ++j) {
                        const size_t i = upper.gridItems[j];
                        if (upper.wallHeight[i] < 0.999f || (upper.wallTint[i] & kTintStep)) continue;
                        const double t = raymath::rayBoxEntry(e.x, e.y, dx, dy, upper.walls[i]);
                        if (t > 0 && t < hit) {
                            hit = t;
                            tint = upper.wallMat[i] == WallMat::Brick ? RGBA(142, 95, 76) : RGBA(176, 171, 160);
                        }
                    }
                    return hit <= end;
                });
            for (const DoorBox& door : upper.doorBoxes) {
                if (!door.solid) continue;
                const double t = raymath::rayBoxEntry(e.x, e.y, dx, dy, door.r);
                if (t > 0 && t < hit) {
                    hit = t;
                    tint = pal::DoorWood;
                }
            }
            const double wall = hit / viewInvCos[x];
            const int shade = static_cast<int>(std::clamp(195.0 - wall * 0.08, 55.0, 195.0));
            const uint32_t wallColour = shadeRgb(tint, shade);
            for (int y = 0; y < std::min(HEIGHT, horizon); ++y) {
                const double slope = horizon - y - 0.5;
                const double crossing = opening / slope;
                if (crossing >= exit || crossing >= wall) break;
                const size_t at = static_cast<size_t>(y) * WIDTH + x;
                if (pixDepth[at] < crossing) continue;
                const double roof = ceiling / slope;
                if (roof < wall) {
                    const double along = roof * viewInvCos[x];
                    const int wx = static_cast<int>(e.x + dx * along), wy = static_cast<int>(e.y + dy * along);
                    worldPx[at] = ((wx & 255) < 3 || (wy & 255) < 3) ? 0x171c23 : 0x20252c;
                } else {
                    worldPx[at] = wallColour;
                }
                pixDepth[at] = static_cast<float>(std::min(roof, wall));
            }
        }
        return;
    }
}

void Game::drawWallColumn(int i, int horizon, double ex, double ey) {
    float* depth = pixDepth.data();

    int sx = i * WIDTH / NUM_RAYS;
    int stripWidth = std::max(1, (i + 1) * WIDTH / NUM_RAYS - sx);
    int xa = sx;
    int xb = std::min(WIDTH, sx + stripWidth);
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = xa; x < xb; x++) {
            depth[y * WIDTH + x] = 1e9f;
        }
    }

    double rayAngle = player.angle + columnAngle((i + 0.5) * WIDTH / static_cast<double>(NUM_RAYS));
    LowHits low;
    RayHit hit = raycast(ex, ey, rayAngle, VIEW_DIST, 0.999, &low);

    double correctedDistance = std::max(1.0, hit.dist * std::cos(rayAngle - player.angle));
    zbuffer[i] = correctedDistance;

    if (hit.door >= 0) {
        drawDoorColumn(i, horizon, ex, ey, rayAngle, hit, low, 0, HEIGHT);
    } else if (hit.idx < 0) {
        drawLowCover(i, horizon, ex, ey, rayAngle, low, hit.dist);
    } else {
        drawWallSlice(i, horizon, ex, ey, rayAngle, hit, 0, HEIGHT, 0, low);
    }
    drawArchLintels(i, horizon, ex, ey, rayAngle, hit.dist);

    // On the upper landing the flight belongs to the floor below. Look
    // through the actual stair opening instead of painting steps on a flat lid.
    const double fish = std::cos(rayAngle - player.angle);
    const double dx = std::cos(rayAngle) / fish, dy = std::sin(rayAngle) / fish;
    const double projection = projScale();
    for (const Stair& stair : stairs) {
        if (stair.up || stair.toLevel < 0) continue;
        const IRect& well = stair.rect;
        const bool alongX = well.width > well.height;
        const int len = alongX ? well.width : well.height;
        constexpr int count = bal::STAIR_TREADS;
        const int run = len / count;
        double entry = 0, exit = VIEW_DIST;
        if (run < 6 || !raymath::clipToBox(ex, ey, dx, dy, well, entry, exit) || exit <= entry) continue;
        // Rays to a lower tread must also clear the lip at this floor's height.
        const double eyeZ = classicEyeHeight_;
        if (eyeZ <= 0 && entry > 0) continue;
        const int lip = entry > 0 ? static_cast<int>(std::min(double(HEIGHT),
            horizon + projection * eyeZ / entry + 0.5)) : HEIGHT;
        const double light = lightAt(ZoneType::Interior) * litFactor(well.x + well.width * 0.5,
                                                                     well.y + well.height * 0.5);
        for (int k = 0; k < count; ++k) {
            IRect step = well;
            const int width = k == count - 1 ? len - k * run : run;
            if (alongX) { step.x += k * run; step.width = width; }
            else { step.y += k * run; step.height = width; }
            double near = std::max(1.0, entry), far = exit;
            if (!raymath::clipToBox(ex, ey, dx, dy, step, near, far) || near >= far) continue;
            const double top = double(k + 1) / count - 1.0;
            if (top >= eyeZ) continue;
            const double rise = projection * (eyeZ - top);
            const int first = std::max(0, int(std::ceil(horizon + rise / far - 0.5)));
            const int last = std::min(lip, int(std::ceil(horizon + rise / near - 0.5)));
            for (int y = first; y < last; ++y) {
                const double dist = rise / (y + 0.5 - horizon);
                const double across = alongX ? ey + dy * dist - well.y : ex + dx * dist - well.x;
                const double edge = std::min(across, (alongX ? well.height : well.width) - across);
                const bool nose = ((alongX ? ex + dx * dist - step.x : ey + dy * dist - step.y) < 3);
                const int rgb = edge < 6 ? 0xc6a546 : nose ? 0xe1dbca : k % 2 ? 0x99978f : 0xa6a39b;
                const uint32_t color = texturedWallRgb(rgb, light * (0.56 + 0.44 * (top + 1)),
                    std::min(1.0, dist / (FOG_DIST * envLook.fogScale)), false, false, 1, 1, 1);
                for (int x = xa; x < xb; ++x) {
                    const int at = y * WIDTH + x;
                    if (depth[at] <= dist) continue;
                    worldPx[at] = color;
                    depth[at] = static_cast<float>(dist);
                }
            }
        }
    }
}

// Wall above doorless openings, drawn over whatever the opening shows behind it (far to near). The opening is
// kArchOpen of a wall tall; the rest is the neighbouring wall carried across, two storeys of it on a building
// seen from the street.
void Game::drawArchLintels(int i, int horizon, double ex, double ey, double rayAngle, double limit) {
    if (arches.empty()) {
        return;
    }
    constexpr double kArchOpen = 0.76;
    const double ca = std::cos(rayAngle), sa = std::sin(rayAngle);
    struct Hit {
        double t;
        const IRect* r;
    };
    Hit found[6];
    int n = 0;
    for (const IRect& r : arches) {
        // Slab test against the opening's box.
        double t0 = 0, t1 = limit;
        bool ok = true;
        const double o[2] = {ex, ey}, d[2] = {ca, sa};
        const double lo[2] = {static_cast<double>(r.x), static_cast<double>(r.y)};
        const double hi[2] = {static_cast<double>(r.x + r.width), static_cast<double>(r.y + r.height)};
        for (int k = 0; k < 2 && ok; k++) {
            if (std::fabs(d[k]) < 1e-9) {
                ok = o[k] >= lo[k] && o[k] <= hi[k];
            } else {
                double a = (lo[k] - o[k]) / d[k], b = (hi[k] - o[k]) / d[k];
                if (a > b) {
                    std::swap(a, b);
                }
                t0 = std::max(t0, a);
                t1 = std::min(t1, b);
                ok = t0 <= t1;
            }
        }
        if (ok && t0 > 0.5 && t0 < limit && n < 6) {
            found[n++] = {t0, &r};
        }
    }
    std::sort(found, found + n, [](const Hit& a, const Hit& b) { return a.t > b.t; });
    for (int k = 0; k < n; k++) {
        const IRect& r = *found[k].r;
        const bool alongX = r.width > r.height;
        const int cx = r.x + r.width / 2, cy = r.y + r.height / 2;
        const int probe[2][2] = {{alongX ? r.x - 6 : cx, alongX ? cy : r.y - 6},
                                 {alongX ? r.x + r.width + 6 : cx, alongX ? cy : r.y + r.height + 6}};
        int wi = -1;
        for (const auto& pr : probe) {
            wi = wallAt(pr[0], pr[1], 0.99);
            if (wi >= 0) {
                break;
            }
        }
        if (wi < 0) {
            continue;
        }
        const double t = found[k].t;
        const double corrected = std::max(1.0, t * std::cos(rayAngle - player.angle));
        const int wallPx = static_cast<int>(projScale() / (corrected + 1));
        const int floorY = horizon + static_cast<int>(wallPx * classicEyeHeight_);
        const int archTop = floorY - static_cast<int>(wallPx * kArchOpen);
        RayHit h{t, wi, -1, ex + ca * t, ey + sa * t};
        drawWallSlice(i, horizon, ex, ey, rayAngle, h, 0, std::min(HEIGHT, archTop), 0, LowHits(), alongX ? 0 : 1);
    }
}

// A door (or sealed gate) hit drawn into column i within rows [clipY0, clipY1): the painted lintel up to the
// ceiling, then the door leaf. Used for doors seen directly and for ones seen through a broken window pane.
void Game::drawDoorColumn(int i, int horizon, double ex, double ey, double rayAngle, const RayHit& hit, const LowHits& low,
                          int clipY0, int clipY1) {
    uint32_t* px = worldPx.data();
    float* depth = pixDepth.data();
    const int sx = i * WIDTH / NUM_RAYS;
    const int xa = sx;
    const int xb = std::min(WIDTH, sx + std::max(1, (i + 1) * WIDTH / NUM_RAYS - sx));
    const double correctedDistance = std::max(1.0, hit.dist * std::cos(rayAngle - player.angle));
    const float depthF = static_cast<float>(correctedDistance);
    const int wallHeight = static_cast<int>(projScale() / (correctedDistance + 1));
    auto put = [&](int y, uint32_t c) {
        int row = y * WIDTH;
        for (int x = xa; x < xb; x++) {
            px[row + x] = c;
            depth[row + x] = depthF;
        }
    };
        int doorH = static_cast<int>(wallHeight * DOOR_HEIGHT_FRAC);
        int floorY = horizon + static_cast<int>(wallHeight * classicEyeHeight_);
        int dsy = floorY - doorH;
        int shadeV = static_cast<int>(std::max(80, std::min(200, static_cast<int>(180 * (1 - correctedDistance / FOG_DIST)) + 40))
                                      * std::min(1.0, lightAt(ZoneType::Interior)));
        uint32_t darkRgb = static_cast<uint32_t>(shadeRgb(pal::DoorDark, shadeV - 30));
        uint32_t mainRgb = static_cast<uint32_t>(shadeRgb(pal::DoorWood, shadeV));
        uint32_t lintel = static_cast<uint32_t>(shadeRgb(RGBA(150, 146, 136), shadeV));
        uint32_t frame = static_cast<uint32_t>(shadeRgb(RGBA(70, 66, 60), shadeV));

        int mainTop = dsy + doorH / 8;
        int mainBot = mainTop + doorH * 6 / 8;
        const Door& door = doors[hit.door];
        double along = door.w > door.h
                ? hit.hx - static_cast<int>(door.x + door.slideX * door.open01)
                : hit.hy - static_cast<int>(door.y + door.slideY * door.open01);
        double length = door.w > door.h ? door.w : door.h;
        bool plankSeam = static_cast<int>(along * 4 / length) != static_cast<int>((along + 2) * 4 / length);
        bool handle = std::fabs(along - length * 0.85) < 4;

        // A door in the facade of a two-storey building: the storey above it is the neighbouring wall's, drawn
        // through the same path so there is no gap of sky over the doorway.
        if (curLevel == 0 && !upperBuildings.empty() && floorY - wallHeight > clipY0) {
            const IRect dr = door.rect();
            const bool alongX = door.w > door.h;
            const int cx = dr.x + dr.width / 2, cy = dr.y + dr.height / 2;
            const int probe[2][2] = {{alongX ? dr.x - 6 : cx, alongX ? cy : dr.y - 6},
                                     {alongX ? dr.x + dr.width + 6 : cx, alongX ? cy : dr.y + dr.height + 6}};
            for (const auto& pr : probe) {
                const int wi = wallAt(pr[0], pr[1], 0.99);
                if (wi >= 0 && (wallTint[wi] & kTintStorey)) {
                    RayHit upper = hit;
                    upper.idx = wi;
                    upper.door = -1;
                    drawWallSlice(i, horizon, ex, ey, rayAngle, upper, clipY0, std::min(clipY1, floorY - wallHeight), 0, LowHits(),
                                  alongX ? 0 : 1);
                    break;
                }
            }
        }
        int top = std::max(0, floorY - wallHeight);
        for (int y = std::max(top, clipY0); y < std::min(clipY1, dsy); y++) {
            put(y, y >= dsy - std::max(1, wallHeight / 60) ? frame : lintel);
        }
        int y0 = std::max(0, dsy);
        int y1 = std::min(HEIGHT, floorY);
        int handleY = dsy + doorH / 2;
        for (int y = y0; y < y1; y++) {
            uint32_t c = (y >= mainTop && y < mainBot && !plankSeam) ? mainRgb : darkRgb;
            if (door.barricaded) {
                // Three boards nailed across, nail heads at both ends.
                const double f = static_cast<double>(y - dsy) / std::max(1, doorH);
                const bool board = (f > 0.17 && f < 0.31) || (f > 0.43 && f < 0.57) || (f > 0.69 && f < 0.83);
                if (board) {
                    c = static_cast<uint32_t>(shadeRgb(RGBA(184, 146, 96), shadeV));
                    if (along < 5 || along > length - 5) {
                        c = 0x2a2a2a;
                    }
                }
            }
            if (handle && std::abs(y - handleY) < std::max(1, doorH / 40)) {
                c = 0x2a2a2a;
            }
            // Keypad light above the handle: red locked, green open.
            if (std::fabs(along - length * 0.85) < 5 && std::abs(y - (handleY - doorH / 9)) < std::max(1, doorH / 50)) {
                c = door.locked || door.barricaded ? 0xd83020 : 0x30c050;
            }
            put(y, c);
        }
    drawLowCover(i, horizon, ex, ey, rayAngle, low, hit.dist, clipY0, clipY1);
}

// A wall hit drawn into column i, only within rows [clipY0, clipY1). Looking
// through a broken window recurses: the glass-free band shows whatever the
// ray finds beyond, clipped to that band.
void Game::drawWallSlice(int i, int horizon, double ex, double ey, double rayAngle, const RayHit& hit, int clipY0,
                         int clipY1, int level, const LowHits& low, int faceHint) {
    uint32_t* px = worldPx.data();
    float* depth = pixDepth.data();
    const int sx = i * WIDTH / NUM_RAYS;
    const int stripWidth = std::max(1, (i + 1) * WIDTH / NUM_RAYS - sx);
    const int xa = sx;
    const int xb = std::min(WIDTH, sx + stripWidth);
    const double correctedDistance = std::max(1.0, hit.dist * std::cos(rayAngle - player.angle));
    const float depthF = static_cast<float>(correctedDistance);
    const int wallHeight = static_cast<int>(projScale() / (correctedDistance + 1));

    int sy = horizon + static_cast<int>(wallHeight * classicEyeHeight_) - wallHeight;

    // Much softer lighting.
    int brightness = std::max(70, std::min(190, static_cast<int>(170 * (1 - correctedDistance / FOG_DIST)) + 35));

    // Texture along the face the ray actually struck. (The Java build chose
    // by wall orientation, which smeared one texel across short end caps.)
    const IRect& wall = walls[hit.idx];
    double toX = std::min(std::fabs(hit.hx - wall.x), std::fabs(hit.hx - (wall.x + wall.width)));
    double toY = std::min(std::fabs(hit.hy - wall.y), std::fabs(hit.hy - (wall.y + wall.height)));
    bool xFace = faceHint >= 0 ? faceHint == 1 : toX < toY;
    double texturePosition = xFace ? hit.hy : hit.hx;

    int pattern = (static_cast<int>(texturePosition) / 30) % 6;
    if (pattern < 0) {
        pattern += 6;
    }
    RGBA base = pattern == 0 || pattern == 5 ? pal::WallDark : pattern == 3 ? pal::WallLight : pal::Wall;

    // Soft fog with distance so far walls melt into the dark.
    double fog = std::max(0.0, std::min(1.0, correctedDistance / (FOG_DIST * envLook.fogScale)));
    int fogA = static_cast<int>(fog * 110);

    // Side shading + fog blended into one body colour.
    double lit = brightness / 255.0;
    if (xFace) {
        lit *= 230.0 / 255.0;
    }
    // Light level where the ray struck: open air follows the sky (time of
    // day, weather, lightning); inside, the lights are on. Rain darkens walls.
    double tintR = 1, tintG = 1, tintB = 1;
    bool fromOutside = false;
    {
        ZoneType z = zoneAt(hit.hx - std::cos(rayAngle) * 8, hit.hy - std::sin(rayAngle) * 8);
        // The face seen is the street side of a two-storey building when the point just in front of it lies
        // outside that building's footprint. (A zone test is unreliable here: zones overlap near the walls.)
        // Only the first look counts, so the far side of a broken window never gets a storey over a ceiling.
        if (curLevel == 0 && (level == 0 || faceHint >= 0) && (wallTint[hit.idx] & kTintStorey)) {
            const double wx = walls[hit.idx].x + walls[hit.idx].width / 2.0, wy = walls[hit.idx].y + walls[hit.idx].height / 2.0;
            for (const IRect& b : upperBuildings) {
                if (wx >= b.x - 4 && wx <= b.x + b.width + 4 && wy >= b.y - 4 && wy <= b.y + b.height + 4) {
                    fromOutside = !b.contains(hit.hx - std::cos(rayAngle) * 20, hit.hy - std::sin(rayAngle) * 20);
                    break;
                }
            }
        }
        lit *= lightAt(z) * (outdoor(z) ? 1.08 : 1.0) * (envLook.wet && outdoor(z) ? 0.84 : 1.0);
        lit *= litFactor(hit.hx - std::cos(rayAngle) * 8, hit.hy - std::sin(rayAngle) * 8);
        if (outdoor(z)) {
            tintR = envLook.tintR;
            tintG = envLook.tintG;
            tintB = envLook.tintB;
        }
    }
    double keep = 1.0 - fogA / 255.0;
    int cr = clamp255(static_cast<int>(base.r * lit * keep + 10 * (1 - keep)));
    int cg = clamp255(static_cast<int>(base.g * lit * keep + 10 * (1 - keep)));
    int cb = clamp255(static_cast<int>(base.b * lit * keep + 14 * (1 - keep)));

    // Top highlight (ceiling light catching the wall top) and bottom
    // contact shadow ground the walls in the room.
    int hlH = std::max(1, wallHeight / 14);
    int shH = std::max(2, wallHeight / 8);
    int hlA = static_cast<int>(46 * (1 - fog));
    int shA = static_cast<int>(80 * (1 - fog * 0.5));

    int grit = static_cast<int>((materialNoise(static_cast<int>(hit.hx * 0.35),
                                               static_cast<int>(hit.hy * 0.35)) >> 27) & 15) - 7;
    cr = clamp255(cr + grit);
    cg = clamp255(cg + grit);
    cb = clamp255(cb + grit);
    uint32_t bodyC = static_cast<uint32_t>((cr << 16) | (cg << 8) | cb);
    uint32_t hlC = static_cast<uint32_t>(mixRgb(cr, cg, cb, 255, 240, 200, hlA));
    uint32_t shC = static_cast<uint32_t>(mixRgb(cr, cg, cb, 0, 0, 0, shA));

    // Panel seams every ~90 world units sell the scale.
    bool seam = plainConcreteSeams(wallMat[hit.idx]) && static_cast<int>(texturePosition / 90) % 2 == 0;

    // A building with an upper floor is two storeys tall from the street: the second one is drawn on top of
    // the first, with its own windows and cornice, so the floor you can walk on up there is not invisible from
    // outside. Indoors the wall still stops at the ceiling.
    const bool twoStorey = fromOutside && (wallTint[hit.idx] & kTintStorey) && this->wallHeight[hit.idx] > 0.99f;
    const windows::Row* upperRow = twoStorey ? &upperWindowRowAt(hit.hx, hit.hy, xFace) : nullptr;
    const int upperTop = twoStorey ? sy - wallHeight : sy;

    int hlEnd = sy + hlH;
    int shStart = sy + wallHeight - shH;
    int y0 = std::max(clipY0, upperTop);
    int y1 = std::min(clipY1, sy + wallHeight);
    int m1 = std::max(y0, std::min(y1, hlEnd));
    int m2 = std::max(m1, std::min(y1, shStart));

    const bool textured = !wallTexture.empty();
    const bool plainConcrete = wallMat[hit.idx] == WallMat::Concrete && !(wallTint[hit.idx] & (kTintWindows | kTintStorey));
    int texU = textured ? floorMod(static_cast<int>(texturePosition * 1.35), wallTexture.width) : 0;

    // A window with no glass in this pane: the band between the frames is open air.
    const int pane = level < 3 && faceHint < 0 && !brokenPanes.empty() ? paneKey(hit.idx, hit.hx, hit.hy) : -1;
    const bool open = pane >= 0 && paneBroken(pane);
    const int openY0 = sy + static_cast<int>(windows::kTop * wallHeight);
    const int openY1 = sy + static_cast<int>(windows::kBottom * wallHeight);

    // Looking through a broken pane: the scene beyond is drawn first, then whatever pieces of glass are still
    // in the frame are drawn over it.
    if (open) {
        LowHits lowFar;
        const RayHit far = raycastBeyond(hit, rayAngle, VIEW_DIST, &lowFar);
        const int by0 = std::max(clipY0, openY0);
        const int by1 = std::min(clipY1, openY1);
        if (level == 0) {
            // Sprites seen through the gap are clipped by the far wall, not this one.
            zbuffer[i] = std::max(1.0, far.dist * std::cos(rayAngle - player.angle));
        }
        if (by1 > by0) {
            if (far.idx >= 0) {
                drawWallSlice(i, horizon, ex, ey, rayAngle, far, by0, by1, level + 1, lowFar);
            } else if (far.door >= 0) {
                drawDoorColumn(i, horizon, ex, ey, rayAngle, far, lowFar, by0, by1);
            } else {
                drawLowCover(i, horizon, ex, ey, rayAngle, lowFar, far.dist, by0, by1);
            }
        }
    }
    const auto pieceLeft = [&](int y) {
        auto it = paneAge.find(pane);
        if (it == paneAge.end()) {
            return false;
        }
        const double centre = windows::paneCentre(windowRow(pane / 64), pane % 64);
        const double u = (texturePosition - (centre - 26.5)) / 53.0;
        const double v = ((y - sy) / static_cast<double>(wallHeight) - windows::kTop) / (windows::kBottom - windows::kTop);
        return paneHasPiece(pane, u, v, it->second);
    };

    const bool torch = flashlightOn() && hit.dist < flashlight::reach;
    const double pitchCos = std::cos(player.pitch), pitchSin = std::sin(player.pitch);
    const double rowScale = correctedDistance / focal();
    for (int y = y0; y < y1; y++) {
        if (open && y >= openY0 && y < openY1 && !pieceLeft(y)) {
            continue;
        }
        double beam = 0;
        if (torch) {
            const double dz = (horizon - y - 0.5) * rowScale;
            const double d = std::max(0.001, std::hypot(hit.dist, dz));
            beam = flashlight::beam((correctedDistance * pitchCos + dz * pitchSin) / d, d);
        }
        uint32_t c;
        if (!textured && plainConcrete && beam == 0) {
            c = y < m1 ? hlC : y < m2 ? bodyC : shC;
        } else {
            // Each storey uses its own window positions.
            const int base = y < sy ? upperTop : sy;
            int texV = textured ? static_cast<int>(static_cast<long long>(y - base) * wallTexture.height / wallHeight) : 0;
            double v01 = (y - base) / static_cast<double>(wallHeight);
            int albedo = materialRgb(hit.idx, xFace, texturePosition, v01, texU, texV, y < sy ? upperRow : nullptr);
            c = static_cast<uint32_t>(texturedWallRgb(albedo, lit + beam, fog, y < base + hlH, y >= m2, tintR, tintG, tintB));
        }
        int row = y * WIDTH;
        for (int x = xa; x < xb; x++) {
            px[row + x] = seam && x == sx ? static_cast<uint32_t>(mixPacked(static_cast<int>(c), 0, 0, 0, 35)) : c;
            depth[row + x] = depthF;
        }
    }
    drawLowCover(i, horizon, ex, ey, rayAngle, low, hit.dist, clipY0, clipY1);
}

// Waist-high and chest-high cover in front of the column's full-height
// hit, painted far to near: the side face, then the top surface wherever
// the eye is above it.
void Game::drawLowCover(int i, int horizon, double ex, double ey, double rayAngle, const LowHits& low, double limit,
                        int clipY0, int clipY1) {
    if (low.n == 0) {
        return;
    }
    uint32_t* px = worldPx.data();
    float* depth = pixDepth.data();
    const int xa = i * WIDTH / NUM_RAYS;
    const int xb = std::min(WIDTH, xa + std::max(1, (i + 1) * WIDTH / NUM_RAYS - xa));
    const double ca = std::cos(rayAngle);
    const double sa = std::sin(rayAngle);
    const double fish = std::cos(rayAngle - player.angle);
    const bool textured = !wallTexture.empty();

    int order[LowHits::kMax];
    int n = 0;
    for (int k = 0; k < low.n; k++) {
        if (low.h[k].t0 < limit) {
            order[n++] = k;
        }
    }
    std::sort(order, order + n, [&](int a, int b) { return low.h[a].t0 > low.h[b].t0; });

    for (int oi = 0; oi < n; oi++) {
        const LowHits::Hit& lh = low.h[order[oi]];
        const int idx = lh.idx;
        const double h = wallHeight[idx];
        const double d0 = std::max(1.0, lh.t0 * fish);
        const double d1 = std::max(d0 + 1, std::min(limit, lh.t1) * fish);
        const double wh0 = projScale() / (d0 + 1);
        const double wh1 = projScale() / (d1 + 1);
        const int floor0 = horizon + static_cast<int>(wh0 * classicEyeHeight_);
        const int top0 = floor0 - static_cast<int>(wh0 * h);
        const int top1 = horizon + static_cast<int>(wh1 * classicEyeHeight_) - static_cast<int>(wh1 * h);
        const float df = static_cast<float>(d0);

        const double hx = ex + ca * lh.t0;
        const double hy = ey + sa * lh.t0;
        const IRect& w = walls[idx];
        double toX = std::min(std::fabs(hx - w.x), std::fabs(hx - (w.x + w.width)));
        double toY = std::min(std::fabs(hy - w.y), std::fabs(hy - (w.y + w.height)));
        bool xFace = toX < toY;
        double tp = xFace ? hy : hx;

        int brightness = std::max(70, std::min(195, static_cast<int>(170 * (1 - d0 / FOG_DIST)) + 40));
        double fog = std::max(0.0, std::min(1.0, d0 / (FOG_DIST * envLook.fogScale)));
        double lit = brightness / 255.0 * (xFace ? 0.9 : 1.0);
        ZoneType z = zoneAt(hx - ca * 8, hy - sa * 8);
        lit *= lightAt(z) * (outdoor(z) ? 1.08 : 1.0) * (envLook.wet && outdoor(z) ? 0.84 : 1.0);
        lit *= litFactor(hx - ca * 8, hy - sa * 8);
        const double ctR = outdoor(z) ? envLook.tintR : 1.0;
        const double ctG = outdoor(z) ? envLook.tintG : 1.0;
        const double ctB = outdoor(z) ? envLook.tintB : 1.0;
        int texU = textured ? floorMod(static_cast<int>(tp * 1.35), wallTexture.width) : 0;

        // Shelving is open: its top and the gaps in its face are not drawn, so soldiers behind it show through.
        const bool rack = wallMat[idx] == WallMat::Rack;
        // Top surface (seen from above).
        for (int y = std::max(clipY0, top1); y < std::min(clipY1, rack ? clipY0 : top0); y++) {
            double dy = y - horizon;
            double dist = std::fabs(dy) > 0.5 ? projScale() * (classicEyeHeight_ - h) / dy - 1 : d1;
            dist = std::max(d0, std::min(d1, dist));
            double t = dist / fish;
            int wx = static_cast<int>(ex + ca * t);
            int wy = static_cast<int>(ey + sa * t);
            uint32_t c = static_cast<uint32_t>(texturedWallRgb(capRgb(idx, wx, wy), lit * 1.08, fog, false, false, ctR, ctG, ctB));
            int row = y * WIDTH;
            for (int x = xa; x < xb; x++) {
                px[row + x] = c;
                depth[row + x] = df;
            }
        }
        // Side face. A stair riser is darker than its tread, so a flight reads as steps and not as a ramp.
        const double riser = (wallTint[idx] & kTintStep) ? 0.74 : 1.0;
        const int faceH = std::max(1, floor0 - top0);
        const int shadeFrom = floor0 - std::max(1, faceH / 7);
        for (int y = std::max(clipY0, top0); y < std::min(clipY1, floor0); y++) {
            double v01 = (y - top0) / static_cast<double>(faceH);
            if (rack && rackOpen(tp, v01)) {
                continue;
            }
            int texV = textured ? std::min(wallTexture.height - 1,
                                           static_cast<int>((1.0 - h + h * v01) * wallTexture.height)) : 0;
            int albedo = materialRgb(idx, xFace, tp, v01, texU, texV);
            uint32_t c = static_cast<uint32_t>(
                    texturedWallRgb(albedo, lit * riser, fog, y < top0 + std::max(1, faceH / 12), y >= shadeFrom, ctR, ctG, ctB));
            int row = y * WIDTH;
            for (int x = xa; x < xb; x++) {
                px[row + x] = c;
                depth[row + x] = df;
            }
        }
    }
}

bool Game::pixelHidden(double x, double y, double depth) const {
    if (!gpuWorldFrame || pixDepth.size() != static_cast<size_t>(WIDTH) * HEIGHT) {
        return false;
    }
    double ox = x, oy = y;
    if (tiltCam) {
        if (!tiltPoint(x, y, ox, oy)) {
            return false;
        }
        depth = tiltDepth(x, y, depth);
    }
    const int ix = static_cast<int>(std::floor(ox)), iy = static_cast<int>(std::floor(oy));
    if (ix < 0 || iy < 0 || ix >= WIDTH || iy >= HEIGHT) {
        return false;
    }
    return pixDepth[static_cast<size_t>(iy) * WIDTH + ix] < depth - 10;
}


void Game::restoreNearer(Canvas& g, double fx0, double fy0, double fx1, double fy1, double depthLimit, bool otherFloor) {
    if (tiltCam) {
        // The rectangle and depth come from the slid picture: take them into the tilted one (pixDepth's frame).
        depthLimit = tiltDepth((fx0 + fx1) / 2, (fy0 + fy1) / 2, depthLimit);
        double bx0 = 1e18, by0 = 1e18, bx1 = -1e18, by1 = -1e18;
        const double xs[2] = {fx0, fx1}, ys[2] = {fy0, fy1};
        for (double cx : xs) {
            for (double cy : ys) {
                double ox, oy;
                tiltPoint(cx, cy, ox, oy);   // a corner behind the view keeps its slid place: clip too much, not too little
                bx0 = std::min(bx0, ox);
                by0 = std::min(by0, oy);
                bx1 = std::max(bx1, ox);
                by1 = std::max(by1, oy);
            }
        }
        fx0 = bx0;
        fy0 = by0;
        fx1 = bx1;
        fy1 = by1;
    }
    int x0 = std::max(0, static_cast<int>(std::floor(fx0)));
    int y0 = std::max(0, static_cast<int>(std::floor(fy0)));
    int x1 = std::min(WIDTH, static_cast<int>(std::ceil(fx1)));
    int y1 = std::min(HEIGHT, static_cast<int>(std::ceil(fy1)));
    if (x1 <= x0 || y1 <= y0) {
        return;
    }
    const int w = x1 - x0;
    const int h = y1 - y0;
    const float limit = static_cast<float>(depthLimit - 10);
    const float* dep = depthFor(otherFloor);
    if (gpuWorldFrame && !worldColourRead_ && gpu) {
        // No CPU copy of the picture this frame: the GPU's own texture, masked to the nearer pixels (#205).
        maskBuf_.resize(static_cast<size_t>(w) * h);
        bool anyNear = false;
        for (int y = 0; y < h; y++) {
            const int row = (y0 + y) * WIDTH + x0;
            uint8_t* out = maskBuf_.data() + static_cast<size_t>(y) * w;
            for (int x = 0; x < w; x++) {
                const bool nearer = dep[row + x] < limit;
                out[x] = nearer ? 255 : 0;
                anyNear = anyNear || nearer;
            }
        }
        if (anyNear) {
            PERF_SCOPE("restoreNearer masked");
            g.drawGlTextureMasked(gpu->colorTexture(), WIDTH, HEIGHT, x0, y0, w, h, maskBuf_.data(), leanRoll() != 0);
        }
        return;
    }
    overlayBuf.resize(static_cast<size_t>(w) * h);
    bool any = false;
    for (int y = 0; y < h; y++) {
        const int row = (y0 + y) * WIDTH + x0;
        uint32_t* out = overlayBuf.data() + static_cast<size_t>(y) * w;
        for (int x = 0; x < w; x++) {
            bool nearer = dep[row + x] < limit;
            out[x] = nearer ? worldRgba[row + x] : 0u;
            any = any || nearer;
        }
    }
    if (any) {
        g.drawPixelsRegion(overlayBuf.data(), x0, y0, w, h, WIDTH, HEIGHT, leanRoll() != 0);
    }
}

// ============================================================
// SPRITES
// ============================================================

// A blast (#143): the soft puffs of effects/Blast.h (smoke, a dust ring, the fireball, the flash), each placed in the
// world, hidden behind walls on its own and drawn as a disc that fades out to its rim.
void Game::drawFireballs(Canvas& g) const {
    static thread_local std::vector<blastfx::Puff> puffs;
    for (const Fireball& f : fireballs) {
        blastfx::puffs(f.size, f.t, f.seed, puffs);
        for (const blastfx::Puff& p : puffs) {
            int sx;
            double depth;
            if (p.alpha <= 0.01 || p.radius <= 0 || !worldToScreen(f.x + p.dx, f.y + p.dy, sx, depth) || depth < 12
                || occluded(sx, depth)) {
                continue;
            }
            const double pxPerUnit = projScale() / std::max(1.0, depth) / cfg::WALL_WORLD_HEIGHT;
            const double r = std::min(static_cast<double>(HEIGHT) * 1.5, p.radius * pxPerUnit);
            if (r < 0.6) {
                continue;
            }
            const double cx = sx;
            const double cy = projectHeight(std::max(1.0, depth), p.z / cfg::WALL_WORLD_HEIGHT + f.rise).y;
            TiltScope tilt(g, *this, cx, cy);
            if (!tilt.ok) {
                continue;
            }
            // Opaque middle, a shoulder at 55 % of the radius and nothing at the rim: soft, never a hard disc.
            RGBA mid = p.color, shoulder = p.color, rim = p.color;
            mid.a = static_cast<uint8_t>(std::clamp(p.alpha, 0.0, 1.0) * 255);
            shoulder.a = static_cast<uint8_t>(mid.a * 0.7);
            rim.a = 0;
            constexpr int sides = 18;
            g.beginTriangles();
            for (int i = 0; i < sides; i++) {
                const double a0 = 2 * kPi * i / sides, a1 = 2 * kPi * (i + 1) / sides;
                const double c0 = std::cos(a0), s0 = std::sin(a0), c1 = std::cos(a1), s1 = std::sin(a1);
                const double ri = r * 0.55;
                g.vertex(cx, cy, mid);
                g.vertex(cx + c0 * ri, cy + s0 * ri, shoulder);
                g.vertex(cx + c1 * ri, cy + s1 * ri, shoulder);
                g.vertex(cx + c0 * ri, cy + s0 * ri, shoulder);
                g.vertex(cx + c0 * r, cy + s0 * r, rim);
                g.vertex(cx + c1 * r, cy + s1 * r, rim);
                g.vertex(cx + c0 * ri, cy + s0 * ri, shoulder);
                g.vertex(cx + c1 * r, cy + s1 * r, rim);
                g.vertex(cx + c1 * ri, cy + s1 * ri, shoulder);
            }
            g.endTriangles();
        }
    }
}

// Smoke clouds: soft grey puffs scattered through each cloud (drawn far to near among the other sprites, hidden behind
// walls like them), slowly rolling, and a grey veil over everything when the eye is inside one.
void Game::drawSmoke(Canvas& g) const {
    if (smokes.empty()) {
        return;
    }
    struct Puff {
        double depth;
        int sx;
        double h, r;   // height (fraction of a wall) and radius (world units)
        double a;      // opacity 0..1
        int shade;
    };
    static thread_local std::vector<Puff> puffs;
    puffs.clear();
    for (const SmokeCloud& c : smokes) {
        if (c.level != curLevel) {
            continue;
        }
        const double dens = c.density();
        if (dens <= 0.01) {
            continue;
        }
        c.forEachPuff([&](double px, double py, double h, double pr, double alpha, int shade) {
            int sx;
            double depth;
            if (!worldToScreen(px, py, sx, depth) || depth < 25 || occluded(sx, depth)) {
                return;
            }
            puffs.push_back({depth, sx, h, pr, alpha, shade});
        });
    }
    std::sort(puffs.begin(), puffs.end(), [](const Puff& a, const Puff& b) { return a.depth > b.depth; });
    for (const Puff& p : puffs) {
        const double pxPerUnit = projScale() / std::max(1.0, p.depth) / cfg::WALL_WORLD_HEIGHT;
        const double r = std::min(static_cast<double>(HEIGHT) * 1.5, p.r * pxPerUnit);
        const double cx = p.sx;
        const double cy = projectHeight(std::max(1.0, p.depth), p.h).y;
        TiltScope tilt(g, *this, cx, cy);
        if (!tilt.ok) {
            continue;
        }
        // Near puffs are thinner, so the cloud does not slap a solid disc over the screen on the way in.
        const double nearK = std::min(1.0, p.depth / 140.0);
        const int base = 150 + p.shade;
        // Rings of falling opacity, so a puff has a soft edge rather than a disc's hard one.
        const double ring[4] = {1.0, 0.82, 0.62, 0.42};
        const int alpha[4] = {40, 52, 64, 76};
        for (int k = 0; k < 4; k++) {
            const int sh = base - 22 + k * 8;
            g.setColor(RGBA(sh, sh + 2, sh + 6, static_cast<int>(alpha[k] * p.a * nearK)));
            g.fillOval(cx - r * ring[k], cy - r * 0.86 * ring[k], r * 2 * ring[k], r * 1.72 * ring[k]);
        }
    }
    drawSmokeVeil(g);
}

void Game::drawSmokeVeil(Canvas& g) const {
    const int alpha = smokeVeilAlpha();
    if (alpha > 0) {
        g.setColor(RGBA(156, 159, 164, alpha));
        g.fillRect(-WIDTH, -HEIGHT, WIDTH * 3, HEIGHT * 3);
    }
}

void Game::drawParticles(Canvas& g) const {
    const Vec2 e = eye();
    for (const Particle& p : particles) {
        double d = std::hypot(p.x - e.x, p.y - e.y);
        if (d < 20) {
            continue;
        }
        int sx;
        double depth;
        if (!worldToScreen(p.x, p.y, sx, depth) || occluded(sx, depth)) {
            continue;
        }
        int y = projectHeight(std::max(1.0, depth), p.height01).y;
        if (pixelHidden(sx, y, depth)) {
            continue;
        }
        double f = 1.0 - p.age / std::max(0.01, p.life);
        f = std::max(0.0, std::min(1.0, f));
        double scale = std::max(0.4, std::min(1.8, 420.0 / (d + 150)));
        int sz = std::max(1, static_cast<int>(p.size * scale * (0.5 + f * 0.5)));
        int alpha = static_cast<int>(200 * f) + 20;
        if (p.dust) {   // a dust puff swells and thins out (#121)
            sz = std::max(2, static_cast<int>(p.size * scale * (1.0 + 2.0 * (1.0 - f))));
            alpha = static_cast<int>(110 * f * f);
        }
        g.setColor(p.color.withAlpha(std::min(255, alpha)));
        if (p.blood) {
            // A droplet in flight smears along its path: a short streak from where it just was.
            const double bx = p.x - p.vx * 0.035, by = p.y - p.vy * 0.035;
            int psx;
            double pdepth;
            if (worldToScreen(bx, by, psx, pdepth)) {
                int py = projectHeight(std::max(1.0, pdepth), p.height01 - p.vz * 0.035).y;
                int hx = sx, hy = y;
                if (!tiltXY(psx, py) || !tiltXY(hx, hy)) {
                    continue;
                }
                g.setStroke(std::max(1.0, sz * 0.7), Cap::Round);
                g.drawLine(psx, py, hx, hy);
                g.setStroke(1);
                continue;
            }
        }
        double ox = sx, oy = y, k = 1;
        if (!tiltPoint(sx, y, ox, oy, &k)) {
            continue;
        }
        const double szk = std::max(1.0, sz * k);
        g.fillOval(ox - szk / 2, oy - szk / 2, szk, szk);
    }
}

// The operator in the shoulder camera: same soldier model and projection
// as enemies, seen mostly from behind.
void Game::drawThirdPersonPlayer(Canvas& g) {
    if (!thirdPerson) {
        return;
    }
    const Vec2 e = eye();
    double distance = std::hypot(player.x - e.x, player.y - e.y);
    int screenX;
    double depth;
    if (!worldToScreen(player.x, player.y, screenX, depth) || distance < 30 || occluded(screenX, depth)) {
        return;
    }
    double wallH = std::min(HEIGHT * 2.0, projScale() / std::max(1.0, depth));
    SoldierPose pose;
    pose.height = wallH * (0.52 - player.crouchAmount * 0.2);
    pose.feetY = cameraHorizon() + wallH * standEyeFrac();   // the camera rises with the body
    pose.x = screenX + player.lean * pose.height * 0.12;
    // The camera may have been swung round: show the soldier from the angle it is now seen at.
    {
        const Vec2 cam = eye();
        const double face = player.angle - orbitYaw;
        const double rel = normAng(face - std::atan2(cam.y - player.y, cam.x - player.x));
        pose.front = std::cos(rel) * 0.9;
        const double rx = std::cos(player.angle + kPi / 2), ry = std::sin(player.angle + kPi / 2);
        pose.dir = std::cos(face) * rx + std::sin(face) * ry >= 0 ? 1 : -1;
    }
    pose.armed = !player.holstered;
    pose.walk = gait;
    pose.speed01 = motion::weight(std::hypot(velX, velY));
    pose.strideDirection(velX, velY, player.angle - orbitYaw);
    pose.run = player.sprinting ? std::max(0.0, std::min(1.0, (std::hypot(velX, velY) / std::max(1.0, player.speed) - 0.6) / 0.5)) : 0.0;
    pose.idle = timeNow;
    pose.raise = std::max(ads01, timeNow - firedT < 0.6 ? 1.0 : 0.35);
    pose.muzzle = muzzle > 0;
    pose.aimX = WIDTH / 2.0;
    pose.aimY = HEIGHT / 2.0;
    pose.crouch = player.crouchAmount;
    pose.lean = player.lean;
    pose.aimPitch = player.pitch;
    pose.brightness = static_cast<int>(230 * (0.42 + 0.58 * std::min(1.0, ambientNow() * litFactor(player.x, player.y))));
    SoldierLook look = lookFromProfile(profile_);
    look.nvgDown = nvgOn;
    const bool gpuPlayer = gpuWorldFrame && gpu && gpu->skinReady();
    if (!gpuPlayer) {
        TiltScope tilt(g, *this, pose.x, pose.feetY);
        if (tilt.ok) {
            tilt.ground(*this, pose.x, pose.feetY, 0.045 / 0.34);
            drawSoldierShadow(g, pose);
        }
    }
    if (!gpuPlayer) {
        restoreNearer(g, pose.x - pose.height * 0.6, pose.feetY - pose.height * 0.2, pose.x + pose.height * 0.6,
                      pose.feetY + pose.height * 0.06, depth);
        drawSoldier3D(g, pose, look, player.x, player.y, standEyeFrac() * WALL_WORLD_HEIGHT, player.angle - orbitYaw, 0, 1);
    }
    if (player.meleeT > 0) {
        TiltScope tilt(g, *this, pose.x, pose.feetY);
        // The swing in third person: a bright arc cutting across in front of the soldier.
        const double t = meleeProgress();
        const double a0 = -2.2 + 3.6 * std::min(1.0, t / 0.7);
        const double fade = t < 0.3 ? t / 0.3 : std::max(0.0, 1.0 - (t - 0.3) / 0.7);
        const double cx = pose.x, cy = pose.feetY - pose.height * 0.55, rad = pose.height * 0.62;
        g.setStroke(std::max(2.0, pose.height * 0.035), Cap::Round);
        for (int k = 0; k < 8; k++) {
            const double aa = a0 - k * 0.12, bb = a0 - (k + 1) * 0.12;
            g.setColor(RGBA(235, 240, 250, static_cast<int>(210 * fade * (1.0 - k / 8.0))));
            g.drawLine(cx + std::cos(aa) * rad, cy + std::sin(aa) * rad * 0.6, cx + std::cos(bb) * rad, cy + std::sin(bb) * rad * 0.6);
        }
        g.setStroke(1);
    }
    restoreNearer(g, pose.x - pose.height * 0.6, pose.feetY - pose.height * 1.05, pose.x + pose.height * 0.6,
                  pose.feetY + pose.height * 0.06, depth);
}

// The door itself is raycast with the walls; only the interaction prompt
// is screen-space so it cannot slide off the door surface.
void Game::drawDoorHints(Canvas& g) const {
    int idx = doorInFront();
    if (idx < 0) {
        return;
    }
    const Door& door = doors[idx];
    int screenX;
    double depth;
    if (!worldToScreen(door.centerX(), door.centerY(), screenX, depth) || occluded(screenX, depth)) {
        return;
    }
    int wallHRef = static_cast<int>(projScale() / std::max(1.0, depth));
    int hintY = static_cast<int>(cameraHorizon()) + static_cast<int>(wallHRef * eyeFrac()) + 8;
    if (!tiltXY(screenX, hintY)) {
        return;
    }
    lensXY(screenX, hintY);
    drawDoorHintAt(g, idx, screenX, hintY);
}

void Game::drawDoorHintAt(Canvas& g, int idx, int screenX, int hintY) const {
    const Door& door = doors[idx];
    hintY = std::max(70, std::min(HEIGHT - 190, hintY));
    g.setFont(15, true);
    const std::string kick = keyName(settings_.keys[settings::ACT_KICK]) + "  KICK  (LOUD)";
    std::string hint;
    if (door.sealed && curLevel == 0 && gateStage(idx) >= 0 && !raid_) {
        hint = keyName(settings_.keys[settings::ACT_INTERACT]) + "  OVERRIDE THE GATE LOCK  (QUIET)   OR CLEAR THE AREA";
    } else if (door.sealed) {
        hint = gateStage(idx) >= 0 && raid_ ? "LOCKED DOWN BY THE ALARM  -  CLEAR THE AREA" : "SEALED  -  CLEAR THE AREA";
    } else if (door.barricaded) {
        hint = "BARRICADED     " + kick;
    } else {
        hint = keyName(settings_.keys[settings::ACT_INTERACT]) +
               (door.locked ? "  PICK LOCK  (QUIET)     " : "  OPEN  (QUIET)     ") + kick;
    }
    int hw = g.stringWidth(hint);
    g.setColor(RGBA(0, 0, 0, 150));
    g.fillRoundRect(screenX - hw / 2 - 14, hintY, hw + 28, 28, 14, 14);
    g.setColor(RGBA(255, 255, 255, 60));
    g.drawRoundRect(screenX - hw / 2 - 14, hintY, hw + 28, 28, 14, 14);
    g.setColor(pal::White);
    g.drawString(hint, screenX - hw / 2, hintY + 19);
    if (door.locked) {
        g.setColor(RGBA(255, 90, 70));
        g.fillOval(screenX - hw / 2 - 8, hintY + 10, 8, 8);
    }
    if (pickDoor == idx && pickProgress > 0) {
        int bw = hw;
        g.setColor(RGBA(0, 0, 0, 160));
        g.fillRoundRect(screenX - bw / 2, hintY + 34, bw, 8, 4, 4);
        g.setColor(RGBA(150, 215, 255));
        g.fillRoundRect(screenX - bw / 2, hintY + 34, bw * pickProgress, 8, 4, 4);
    }
}

namespace {
void objectiveHintBox(Canvas& g, const std::string& hint, int x, int y) {
    g.setFont(15, true);
    const int hw = g.stringWidth(hint);
    y = std::clamp(y, 70, cfg::HEIGHT - 190);
    g.setColor(RGBA(0, 0, 0, 150));
    g.fillRoundRect(x - hw / 2 - 14, y, hw + 28, 28, 14, 14);
    g.setColor(RGBA(255, 214, 90));
    g.drawString(hint, x - hw / 2, y + 19);
}

void pickupHint(Canvas& g, const std::string& key, const std::string& name, int x, int y) {
    g.setFont(15, true);
    const std::string hint = key + "  PICK UP  " + name;
    const int hw = g.stringWidth(hint);
    y = std::clamp(y, 70, cfg::HEIGHT - 190);
    g.setColor(RGBA(0, 0, 0, 150));
    g.fillRoundRect(x - hw / 2 - 14, y, hw + 28, 28, 14, 14);
    g.setColor(pal::White);
    g.drawString(hint, x - hw / 2, y + 19);
}
}

void Game::drawWorldInteractionHints(Canvas& g) const {
    {
        const int oi = objectiveInReach();
        if (oi >= 0 && doorInFront() < 0) {
            const Objective& o = objectives_[static_cast<size_t>(oi)];
            w3d::View v;
            fillWorldCamera(v);
            double sx, sy;
            if (los(v.ex, v.ey, o.x, o.y, 0.02) && w3d::project(v, o.x, o.y, 9, sx, sy) && sx >= 0 && sx < WIDTH && sy >= 0 && sy < HEIGHT) {
                objectiveHintBox(g, objectiveHint(o, keyName(settings_.keys[settings::ACT_INTERACT])), int(sx), int(sy) - 34);
            }
        }
    }
    const int door = doorInFront(), arrest = door < 0 ? arrestTarget() : -1;
    const int drop = interactPress() == InteractPress::Pickup ? nearestItemDrop() : -1;
    if (door < 0 && drop < 0 && arrest < 0) return;
    w3d::View view;
    fillWorldCamera(view);
    double x, y;
    // doorInFront already requires this door to be the interaction ray's first hit.
    if (door >= 0 && w3d::project(view, doors[door].centerX(), doors[door].centerY(), 0, x, y)
        && x >= 0 && x < WIDTH)
        drawDoorHintAt(g, door, int(x), int(std::clamp(y + 8, 70.0, double(HEIGHT - 190))));
    if (arrest >= 0) {
        const Enemy& e = enemies[static_cast<size_t>(arrest)];
        if (w3d::project(view, e.x, e.y, 9, x, y) && x >= 0 && x < WIDTH && y >= 0 && y < HEIGHT) {
            g.setFont(15, true);
            const std::string hint = "HOLD " + keyName(settings_.keys[settings::ACT_INTERACT]) + "  RESTRAIN";
            const int hw = g.stringWidth(hint);
            const int hx = int(x), hy = int(y) - 34;
            g.setColor(RGBA(0, 0, 0, 150));
            g.fillRoundRect(hx - hw / 2 - 14, hy, hw + 28, 28, 14, 14);
            g.setColor(RGBA(255, 255, 255, 60));
            g.drawRoundRect(hx - hw / 2 - 14, hy, hw + 28, 28, 14, 14);
            g.setColor(pal::White);
            g.drawString(hint, hx - hw / 2, hy + 19);
            if (arrestId_ == e.id && arrestT_ > 0) {
                g.setColor(RGBA(0, 0, 0, 160));
                g.fillRoundRect(hx - hw / 2, hy + 34, hw, 8, 4, 4);
                g.setColor(RGBA(150, 215, 255));
                g.fillRoundRect(hx - hw / 2, hy + 34, hw * arrestProgress(), 8, 4, 4);
            }
        }
    }
    if (drop >= 0) {
        const ItemDrop& it = itemDrops[drop];
        if (los(view.ex, view.ey, it.x, it.y, 0.02) && w3d::project(view, it.x, it.y, 9, x, y)
            && x >= 0 && x < WIDTH && y >= 0 && y < HEIGHT)
            pickupHint(g, keyName(settings_.keys[settings::ACT_INTERACT]), itemDropName(it), int(x), int(y) - 34);
    }
}

// Things dropped from the backpack, lying on the floor with a soft shadow; the nearest one in reach gets a prompt.
void Game::drawItemDrops(Canvas& g) const {
    const int near = interactPress() == InteractPress::Pickup ? nearestItemDrop() : -1;
    for (size_t i = 0; i < itemDrops.size(); i++) {
        const ItemDrop& it = itemDrops[i];
        int sx;
        double depth;
        if (!worldToScreen(it.x, it.y, sx, depth) || occluded(sx, depth)) {
            continue;
        }
        const double r = std::max(4.0, std::min(46.0, 3000.0 * zoomK() / std::max(40.0, depth)));
        const int floorY = projectHeight(std::max(1.0, depth), 0).y;
        if (pixelHidden(sx, floorY - r * 0.3, depth)) {
            continue;   // behind the wall under a broken window, or a thin wall the column test lets through
        }
        TiltScope tilt(g, *this, sx, floorY);
        if (!tilt.ok) {
            continue;
        }
        g.setColor(RGBA(0, 0, 0, 80));
        const Affine upright = g.getTransform();
        tilt.ground(*this, sx, floorY, 0.45 / 2.2);
        g.fillOval(sx - r * 1.1, floorY - r * 0.25, r * 2.2, std::max(2.0, r * 0.45));
        g.setTransform(upright);
        const double bx = sx - r * 0.6, by = floorY - r * 0.7;
        switch (static_cast<inv::Kind>(it.kind)) {
            case inv::Kind::Mag:
                g.setColor(RGBA(46, 48, 54));
                g.fillRect(bx, by, r * 1.2, r * 0.7);
                g.setColor(RGBA(190, 160, 70));
                g.fillRect(bx + r * 0.1, by + r * 0.05, r * 0.25, std::max(1.0, r * 0.12));   // the top round
                g.setColor(RGBA(120, 124, 130));
                g.fillRect(bx, by, r * 1.2, std::max(1.0, r * 0.08));
                break;
            case inv::Kind::Box:
                g.setColor(RGBA(84, 96, 58));
                g.fillRect(bx, by, r * 1.2, r * 0.7);
                g.setColor(RGBA(210, 190, 90));
                g.fillRect(bx + r * 0.15, by + r * 0.2, r * 0.9, std::max(1.0, r * 0.14));
                g.setColor(RGBA(40, 48, 28));
                g.drawRect(bx, by, r * 1.2, r * 0.7);
                break;
            case inv::Kind::Medkit:
                g.setColor(RGBA(238, 238, 236));
                g.fillRect(bx, by, r * 1.2, r * 0.75);
                g.setColor(RGBA(200, 30, 30));
                g.fillRect(sx - r * 0.1, by + r * 0.1, r * 0.2, r * 0.55);
                g.fillRect(sx - r * 0.3, by + r * 0.27, r * 0.6, r * 0.2);
                break;
            default: {
                // (in a tilted view the canvas turns the picture, so only the fog applies there)
                const gunmodel::GrenadeInWorld w = grenadeInWorld(it.x, it.y, 0.05, depth, !tilted());
                drawGrenadeSprite(g, sx, floorY - r * 0.55, r * 0.55, (it.x + it.y) * 0.04, 0.0, it.util,
                                  thrownGrenadeLit(it.x, it.y), &w);
                break;
            }
        }
        if (static_cast<int>(i) == near) {
            pickupHint(g, keyName(settings_.keys[settings::ACT_INTERACT]), itemDropName(it), sx, static_cast<int>(floorY - r * 2.4 - 34));
        }
    }
}

void Game::drawGrenades(Canvas& g) const {
    for (const Grenade& gr : grenades) {
        int sx;
        double depth;
        if (!worldToScreen(gr.x, gr.y, sx, depth) || occluded(sx, depth)) {
            continue;
        }
        double r = std::max(5.0, std::min(60.0, 4200.0 * zoomK() / std::max(40.0, depth)));
        int floorY = projectHeight(std::max(1.0, depth), 0).y;
        int y = projectHeight(std::max(1.0, depth), gr.h).y;
        if (pixelHidden(sx, y - r, depth)) {
            continue;
        }
        TiltScope tilt(g, *this, sx, floorY);
        if (!tilt.ok) {
            continue;
        }
        double air = std::max(0.0, gr.h - 0.06);
        g.setColor(RGBA(0, 0, 0, static_cast<int>(90 - std::min(60.0, air * 100))));
        const Affine upright = g.getTransform();
        tilt.ground(*this, sx, floorY, 0.5 / 2.2);
        g.fillOval(sx - r * 1.1, floorY - r * 0.28, r * 2.2, std::max(2.0, r * 0.5));
        g.setTransform(upright);
        double roll = (gr.x + gr.y) * 0.04 + (gr.h > 0.06 ? timeNow * 9 : 0);
        const double lit = thrownGrenadeLit(gr.x, gr.y, gr.h);
        const double blink = worldsprites::fuseLight(gr, timeNow);
        if (tilted()) {
            // In the air the body is not at the shadow's spot in a tilted view: put it where its own point goes.
            double bx, by, k;
            g.setTransform(tilt.saved);
            if (tiltPoint(sx, y - r, bx, by, &k)) {
                const gunmodel::GrenadeInWorld w = grenadeInWorld(gr.x, gr.y, gr.h, tiltDepth(sx, y - r, depth), true);
                drawGrenadeSprite(g, bx, by, r * k, roll, blink, gr.kind, lit, &w);
            }
            continue;
        }
        const gunmodel::GrenadeInWorld w = grenadeInWorld(gr.x, gr.y, gr.h, depth, true);
        drawGrenadeSprite(g, sx, y - r, r, roll, blink, gr.kind, lit, &w);
    }
}

// Rain streaks and the white of a lightning flash, over the finished scene.
void Game::drawWeather(Canvas& g, bool withFlash) const {
    if (envLook.rain && rainIndoor < 0.5) {
        // Each drop is drawn as the short streak it makes in a frame at its own depth (near ones long and bright, far
        // ones fine), slanted by the wind, hidden behind walls, lit by the place it falls through. Where they land,
        // small rings spread on the ground.
        const double box = 1100;
        const double windX = 0.12;      // slant (wall heights across per wall height down)
        const double fade = rainFade();
        const float* depthBuf = pixDepth.data();
        std::vector<RainDrop>& drops = rainDropBuf_;
        rainDrops(drops);
        for (const RainDrop& d : drops) {
            const double wx = d.x, wy = d.y, hgt = d.h, len = d.len;
            int sx;
            double dist;
            if (!worldToScreen(wx, wy, sx, dist) || dist < 30) {
                continue;
            }
            Projection pa = projectHeight(dist, hgt + len), pb = projectHeight(dist, hgt);
            double x0 = sx - windX * pa.wallH * len * 0.5, y0 = pa.y, x1 = sx + windX * pb.wallH * len * 0.5, y1 = pb.y;
            const double smx = (x0 + x1) / 2, smy = (y0 + y1) / 2;   // the middle, before the camera's tilt
            if (!tiltXY(x0, y0) || !tiltXY(x1, y1)) {
                continue;
            }
            const int mx = static_cast<int>((x0 + x1) / 2), my = static_cast<int>((y0 + y1) / 2);
            if (mx < 0 || my < 0 || mx >= WIDTH || my >= HEIGHT) {
                continue;
            }
            // Behind a wall or a car (the GPU's depth is along the tilted view: pixelHidden converts).
            if (gpuWorldFrame ? pixelHidden(smx, smy, dist * 0.97)
                              : depthBuf[static_cast<size_t>(my) * WIDTH + mx] < dist * 0.97) {
                continue;
            }
            const double near = std::max(0.0, 1.0 - dist / (box * 0.55));
            const double light = d.light;
            const int a = static_cast<int>((30 + 110 * near) * fade * std::min(1.0, light));
            g.setColor(RGBA(static_cast<int>(185 * light), static_cast<int>(196 * light), static_cast<int>(212 * light), a));
            g.setStroke(0.7 + 1.1 * near);
            g.drawLine(x0, y0, x1, y1);
        }
        g.setStroke(1);
        std::vector<RainRing>& rings = rainRingBuf_;
        rainRings(rings);
        for (const RainRing& r : rings) {
            const double wx = r.x, wy = r.y, ph = r.phase;
            // A point on the ground as the world is drawn (unclamped perspective: the same rule as the floor).
            auto ground = [&](double px, double py, double& ox, double& oy, double& dd, double& sx0, double& sy0) {
                int col;
                if (!worldToScreen(px, py, col, dd)) {
                    return false;
                }
                ox = col;
                oy = cameraHorizon() + projScale() / std::max(1.0, dd) * eyeFrac();
                sx0 = ox;
                sy0 = oy;
                return tiltXY(ox, oy);
            };
            double gx, gy, dist, sgx, sgy;
            if (!ground(wx, wy, gx, gy, dist, sgx, sgy) || gx < 0 || gy < 0 || gx >= WIDTH || gy >= HEIGHT) {
                continue;
            }
            if (gpuWorldFrame ? pixelHidden(sgx, sgy - 2, dist * 0.97)
                              : depthBuf[static_cast<size_t>(gy) * WIDTH + static_cast<int>(gx)] < dist * 0.97) {
                continue;   // something nearer stands in front of the spot
            }
            // A real circle on the ground, a few centimetres across and spreading: each point of it projected, so
            // it lies flat on the ground in true perspective (round looking down at your feet, a thin line far off).
            const double rad = r.radius;
            const int a = static_cast<int>(130 * (1 - ph) * (1 - ph) * fade);
            g.setColor(RGBA(205, 214, 226, a));
            g.setStroke(std::max(0.6, 1.4 * (1 - dist / 600.0)));
            constexpr int kSeg = 14;
            double px0 = 0, py0 = 0;
            bool have = false;
            for (int sgi = 0; sgi <= kSeg; sgi++) {
                const double t = kPi * 2 * sgi / kSeg;
                double ox, oy, dd, sx0, sy0;
                const bool ok = ground(wx + std::cos(t) * rad, wy + std::sin(t) * rad, ox, oy, dd, sx0, sy0);
                if (ok && have) {
                    g.drawLine(px0, py0, ox, oy);
                }
                have = ok;
                px0 = ox;
                py0 = oy;
            }
            g.setStroke(1);
            if (ph < 0.15) {
                // The instant it lands: a bright fleck of spray.
                g.setColor(RGBA(225, 232, 240, static_cast<int>(160 * fade)));
                const double fr = std::max(0.8, 2.4 * (1 - dist / 500.0));
                g.fillOval(gx - fr, gy - fr * 1.6, fr * 2, fr * 2);
            }
        }
    }
    if (withFlash) {
        drawLightningFlash(g);
    }
}

void Game::drawLightningFlash(Canvas& g) const {
    if (flashVisual() > 0) {
        g.setColor(RGBA(235, 240, 255, static_cast<int>(flashVisual() * 130)));
        g.fillRect(0, 0, WIDTH, HEIGHT);
    }
}
