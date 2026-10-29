// Platform layer: window, input and frame loop (raylib). Replaces the
// libGDX GdxGame shell. The game renders its raycast world on the CPU and
// everything else (sprites, viewmodel, HUD) as anti-aliased GPU geometry.
//
// Usage:
//   fpsgame                         play
//   fpsgame --screenshot out.png    render ~2 s without input, save a frame,
//           [--frames N]            print timing, and quit (for testing)
//   --layout N                      0 compound, 1 warehouse, 2 office, 3 town
//   --seed N                        reproducible map / AI randomness
//   --yaw RAD                       starting view direction (screenshots)
//   --frame-enemy                   start facing the nearest enemy (screenshots)
//   --fit-suppressor                start fitting the suppressor (screenshots)

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "audio/Audio.h"
#include "core/Config.h"
#include "game/Game.h"
#include "gfx/Canvas.h"
#include "raylib.h"

namespace {

// Assets live next to the project root; accept running from the root, from
// build/, or from anywhere via the executable's location.
std::string findAssetsDir() {
    const std::string appDir = GetApplicationDirectory();
    const std::string candidates[] = {"assets", appDir + "assets", appDir + "../assets", appDir + "../../assets"};
    for (const std::string& dir : candidates) {
        if (DirectoryExists(dir.c_str())) {
            return dir;
        }
    }
    return "assets";
}

InputState pollHeldInput() {
    InputState in;
    in.forward = IsKeyDown(KEY_W);
    in.back = IsKeyDown(KEY_S);
    in.left = IsKeyDown(KEY_A);
    in.right = IsKeyDown(KEY_D);
    in.crouch = IsKeyDown(KEY_C);
    in.sprint = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    in.leanLeft = IsKeyDown(KEY_Q);
    in.leanRight = IsKeyDown(KEY_E);
    in.spaceHeld = IsKeyDown(KEY_SPACE);
    in.fireHeld = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    in.aimHeld = IsMouseButtonDown(MOUSE_BUTTON_RIGHT);
    return in;
}

// Edge-triggered actions. ESC is raylib's exit key.
void handleActionKeys(Game& game) {
    if (IsKeyPressed(KEY_SPACE)) {
        game.pressSpaceTrigger();
    }
    if (IsKeyPressed(KEY_R)) {
        game.startReload();
    }
    if (IsKeyPressed(KEY_M)) {
        game.toggleBigMap();
    }
    if (IsKeyPressed(KEY_N)) {
        game.regenerateMap();
    }
    if (IsKeyPressed(KEY_V)) {
        game.cycleFireMode();
    }
    if (IsKeyPressed(KEY_ONE)) {
        game.selectWeapon(0);
    }
    if (IsKeyPressed(KEY_TWO)) {
        game.selectWeapon(1);
    }
    if (IsKeyPressed(KEY_THREE)) {
        game.toggleCamera();
    }
    if (IsKeyPressed(KEY_F)) {
        game.kickDoor();
    }
    if (IsKeyPressed(KEY_G)) {
        game.throwGrenade();
    }
    if (IsKeyPressed(KEY_T)) {
        game.toggleSuppressor();
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        game.pressTrigger();
    }
}

} // namespace

int main(int argc, char** argv) {
    const char* screenshotPath = nullptr;
    int screenshotFrames = 120;
    GameOptions options;
    double yaw = 0;
    bool hasYaw = false;
    bool frameEnemy = false;
    bool fitSuppressor = false;
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) {
            screenshotPath = argv[++i];
        } else if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            screenshotFrames = std::max(1, std::atoi(argv[++i]));
        } else if (std::strcmp(argv[i], "--layout") == 0 && i + 1 < argc) {
            options.layout = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--seed") == 0 && i + 1 < argc) {
            options.seed = std::strtoull(argv[++i], nullptr, 10);
        } else if (std::strcmp(argv[i], "--frame-enemy") == 0) {
            frameEnemy = true;
        } else if (std::strcmp(argv[i], "--fit-suppressor") == 0) {
            fitSuppressor = true;
        } else if (std::strcmp(argv[i], "--yaw") == 0 && i + 1 < argc) {
            yaw = std::atof(argv[++i]);
            hasYaw = true;
        }
    }
    const bool scripted = screenshotPath != nullptr;

    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_HIGHDPI | FLAG_VSYNC_HINT);
    InitWindow(cfg::WIDTH, cfg::HEIGHT, "FPS Game");
    SetExitKey(KEY_ESCAPE);

    const std::string assets = findAssetsDir();
    Audio audio;
    audio.init(assets);
    Canvas canvas;
    canvas.init(assets, GetWindowScaleDPI().x);

    {
        Game game(audio, assets, options);
        if (hasYaw) {
            game.setYaw(yaw);
        }
        if (frameEnemy) {
            game.frameNearestEnemy();
        }
        if (fitSuppressor) {
            game.toggleSuppressor();
        }
        if (!scripted) {
            DisableCursor();
        }

        int frame = 0;
        double cpuMs = 0;
        while (!WindowShouldClose()) {
            const auto t0 = std::chrono::steady_clock::now();
            double dt = std::min(0.05, static_cast<double>(GetFrameTime()));

            if (!scripted) {
                game.setInput(pollHeldInput());
                handleActionKeys(game);
                Vector2 look = GetMouseDelta();
                game.addMouseLook(look.x, look.y);
            }
            game.updateGame(dt);
            audio.update();

            BeginDrawing();
            ClearBackground(BLACK);
            canvas.beginFrame();
            game.render(canvas);
            cpuMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            EndDrawing();

            if (scripted && ++frame >= screenshotFrames) {
                Image shot = LoadImageFromScreen();
                bool ok = ExportImage(shot, screenshotPath);
                UnloadImage(shot);
                std::printf("%s %s | %d frames | avg CPU update+render %.2f ms\n",
                            ok ? "saved" : "FAILED to save", screenshotPath, frame, cpuMs / frame);
                break;
            }
        }
    }

    canvas.shutdown();
    audio.shutdown();
    CloseWindow();
    return 0;
}
