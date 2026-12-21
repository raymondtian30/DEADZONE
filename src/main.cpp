// Platform layer: window, input and frame loop (raylib). Replaces the
// libGDX GdxGame shell. The game renders its raycast world on the CPU and
// everything else (sprites, viewmodel, HUD) as anti-aliased GPU geometry.
//
// Usage:
//   fpsgame                         play
//   fpsgame --screenshot out.png    render ~2 s without input, save a frame,
//           [--frames N]            print timing, and quit (for testing)
//   --layout N                      0 compound, 1 warehouse, 2 office, 3 town,
//                                   4 harbor, 5 estate, 6 refinery, 7 border, 8 complex
//   --seed N                        reproducible map / AI randomness
//   --yaw RAD                       starting view direction (screenshots)
//   --frame-enemy                   start facing the nearest enemy (screenshots)
//   --surrender                     frame the first soldier and make him surrender (screenshots)
//   --fit-suppressor                deploy with a suppressor on the primary (screenshots)
//   --tab N                         open the menu on tab 0 map / 1 loadout / 2 character (with --menu)
//   --time N --weather N            0 day / 1 dusk / 2 night; 0 clear / 1 rain / 2 storm / 3 fog
//   --menu                          screenshot the start menu instead
//   --stairs / --floor              stand by the first staircase / on the floor it leads to (screenshots)
//   --below                         as --floor, with a soldier of the floor below standing at the foot of the flight (screenshots)
//   --outside                       stand in the street facing a building with an upper floor (screenshots)
//   --car                           stand at the roadside with a car coming (COMPOUND / TOWN; screenshots)
//   --truck                         stand beside the parked field truck (FIELD; screenshots)
//   --pos X Y                       start at a map position (screenshots; combine with --yaw)
//   --darken                        put out every other light (screenshots)
//   --holster / --orbit RAD         hands empty / swing the third-person camera round by RAD (screenshots)
//   --reload F                      empty the magazine and show the reload F (0..1) of the way through (add --frames 2)
//   --melee K                       start a swing of melee weapon K (use --frames to pick the moment; screenshots)
//   --kill                          down the nearest soldier (with --frame-enemy, --frames 30)
//   --hurt D                        take D damage from ahead and to the right at the start (screenshots: the hurt look)
//   --flashbang                     a flashbang goes off 150 units ahead at the start (screenshots: the white-out)
//   --blast                         a grenade fireball ahead (use --frames 20)
//   --heli                          the reinforcement helicopter hovering near you, unloading (use --frames 60)
//   --crouch                        crouched
//   --flashlight                    a flashlight fitted to the primary and switched on (screenshots)
//   --sprint                        the gun held in the sprint pose (screenshots)
//   --air H                         held H (game units, 0.4 = a crate) off the ground every frame, as if mid-jump (screenshots)
//   --pitch RADIANS                 look up (+) or down (-)
//   --shatter                       break every other window pane (screenshots)
//   --attach W A B C D E F          fit six attachment ids (0 = none) to weapon W
//   --skin N                        finish N (core/Attachments.h kSkins) on every part fitted with --attach (screenshots)
//   --mount S L SIDE                optic slide, laser slide (cm) and laser side (0 right, 1 left, 3 under), with --attach (screenshots; core/Attachments.h)
//   --money N                       money in the profile (screenshots)
//   --aim                           hold the aim button (aim-down-sights view)
//   --fire                          hold the trigger over the last three frames (screenshots: flash, streak, casing)
//   --melee-ready                   take the melee weapon out (key 3) (screenshots)
//   --pack                          screenshot the backpack screen (G) instead
//   --inspect F                     freeze-frame the H gun inspection F (0..1) of the way through (use --frames 2; screenshots)
//   --third-person                  start in the shoulder camera
//   --grenade                       drop a live grenade just ahead
//   --smoke D                       a spread smoke cloud D units ahead (0: around you) (screenshots)
//   --primary N --secondary N       weapon ids (see core/Weapons.h) (screenshots)
//   --free-roam                     the standard maps as an open sandbox: no objective, no extraction
//   --unlock-all                    every rank lock open for this session, never saved (testing; core/Progression.h)
//   --locked                        rank locks on in a screenshot run (they are off by default there)
//   --debrief / --debrief-dead      open on the after-action report, won / killed in action, with sample numbers (screenshots)
//   --loading                       the start menu with the LOADING frame over it (screenshots)
//   --pause                         open on the pause menu over the game (screenshots; with --perf: the paused frame's cost)
//   --utils A B                     two utility types: 0 frag, 1 flash, 2 decoy, 3 smoke, 4 breach charge
//   --uniform N --helmet N --nvg N --gloves N  wear cosmetics without saving (screenshots)
//   --nvg-on                        start with night vision on (screenshots)
//   --classic-hud                   draw the CLASSIC HUD (Settings > HUD) in a screenshot, without saving it
//   --lens N                        lens effects 0 off / 1 subtle / 2 full (screenshots; default: the saved setting)
//   --throw                         throw a grenade at start (screenshots)
//   --center                        start in the open middle of the map (screenshots)
//   --classic                       draw the world with the old CPU raycaster instead of the GPU 3D renderer
//   --weapon N                      start with weapon 0 rifle / 1 pistol (screenshots)
//   --fixed-step                    advance screenshot simulation by exactly 1/60 second per frame
//   --shadow-splits N               Metal build only: sun shadow splits, 0 off, 1 focused, 2-4 PSSM (default 3)
//   --perf                          with --screenshot: print average ms per frame of each frame section (after 30 warm-up frames),
//                                   each measured frame's wall time and the dynamic world scale it was drawn at

#include "platform/RendererSelection.h"

#include <algorithm>
#include <chrono>
#include <cerrno>
#include <filesystem>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "audio/Audio.h"
#include "core/Config.h"
#include "core/Gamepad.h"
#include "core/PerfStats.h"
#include "core/HeldInput.h"
#include "game/ActionKeys.h"
#include "core/WheelSteps.h"
#include "platform/GameLaunch.h"
#include "platform/CaptureReport.h"
#include "gfx/AttachModels.h"
#include "gfx/GunModels.h"
#include "gfx/Canvas.h"
#include "raylib.h"
#include "rlgl.h"
#include "core/GameVersion.h"
#include "ui/InventoryScreen.h"
#include "world/MapGenerator.h"
#include "ui/Menus.h"
#include "ui/MenuInput.h"
#undef IsKeyPressed

namespace {

// Encode first, then create exclusively so even simultaneous captures cannot overwrite one another.
// Return an empty string on success or a diagnostic for reportCapture.
std::string saveCapture(Image image, const char* path) {
    namespace fs = std::filesystem;
    const fs::path target(path);
    const std::string extension = target.extension().string();
    if (!target.has_filename() || extension.size() < 2) return "expected a filename with an image extension";
    if (!image.data) return "could not read the screen";
    std::error_code ec;
    if (target.has_parent_path()) {
        fs::create_directories(target.parent_path(), ec);
        if (ec) return "could not create output directory: " + ec.message();
    }
    int size = 0;
    unsigned char* data = ExportImageToMemory(image, extension.c_str(), &size);
    if (!data || size <= 0) {
        MemFree(data);
        return "could not encode image as " + extension;
    }
    std::FILE* file = std::fopen(path, "wbx");
    if (!file) {
        const int reason = errno;
        MemFree(data);
        return reason == EEXIST ? "destination already exists, choose a new filename" : std::strerror(reason);
    }
    const size_t written = std::fwrite(data, 1, static_cast<size_t>(size), file);
    MemFree(data);
    if (std::fclose(file) != 0 || written != static_cast<size_t>(size)) {
        fs::remove(target, ec);
        return "could not write the complete image";
    }
    return {};
}

void applyDisplaySettings(const settings::Settings& s) {
    if (IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE)) {
        ToggleBorderlessWindowed();
    } else if (IsWindowFullscreen()) {
        ToggleFullscreen();
    }
    if (s.displayMode == settings::DISPLAY_BORDERLESS) {
        ToggleBorderlessWindowed();
    } else if (s.displayMode == settings::DISPLAY_FULLSCREEN) {
#if RAYLIB_VERSION_MAJOR < 6
        // Older raylib selects the fullscreen video mode from the current window size.
        const int monitor = GetCurrentMonitor();
        const int w = GetMonitorWidth(monitor), h = GetMonitorHeight(monitor);
        if (w > 0 && h > 0) {
            SetWindowSize(w, h);
        }
#endif
        ToggleFullscreen();
    } else {
        const auto desired = settings::kWindowResolutions[s.windowResolution];
        const int monitor = GetCurrentMonitor();
        const int availableW = GetMonitorWidth(monitor);
        const int availableH = GetMonitorHeight(monitor);
        if (availableW <= 80 || availableH <= 80) {
            SetWindowSize(desired.width, desired.height);
            return;
        }
        // Leave room for decorations and the desktop's menu bar or taskbar.
        const float scale = std::min({1.0f, (availableW - 40.0f) / desired.width,
                                     (availableH - 80.0f) / desired.height});
        const int w = std::max(1, static_cast<int>(desired.width * scale));
        const int h = std::max(1, static_cast<int>(desired.height * scale));
        const Vector2 origin = GetMonitorPosition(monitor);
        if (GetScreenWidth() != w || GetScreenHeight() != h) {
            SetWindowSize(w, h);
        }
        SetWindowPosition(static_cast<int>(origin.x) + (availableW - w) / 2,
                          static_cast<int>(origin.y) + (availableH - h) / 2);
    }
}

struct FrameFit {
    Rectangle destination;
    float scale;
};

FrameFit fitFrame() {
    const int w = std::max(1, GetScreenWidth()), h = std::max(1, GetScreenHeight());
    const float scale = std::min(static_cast<float>(w) / cfg::WIDTH, static_cast<float>(h) / cfg::HEIGHT);
    const float width = cfg::WIDTH * scale, height = cfg::HEIGHT * scale;
    return {{static_cast<float>(static_cast<int>((w - width) / 2)),
             static_cast<float>(static_cast<int>((h - height) / 2)), width, height}, scale};
}

void drawFrameTexture(Texture2D tex, Rectangle destination, bool flipped) {
    // The lens can store phosphor intensity in alpha. The completed picture is opaque.
    rlSetBlendFactors(RL_ONE, RL_ZERO, RL_FUNC_ADD);
    BeginBlendMode(BLEND_CUSTOM);
    const float h = static_cast<float>(tex.height);
    DrawTexturePro(tex, {0, 0, static_cast<float>(tex.width), flipped ? -h : h},
                   destination, {0, 0}, 0, WHITE);
    EndBlendMode();
}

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

// This frame's wheel step (+1 up, -1 down, 0 none) for the wheel bindings; 0 while the wheel zooms a scope instead.
// Worked out once at the top of every frame, whatever the screen (core/WheelSteps.h).
int gWheelStep = 0;
WheelSteps gWheel;

// A binding is a keyboard code, kMouseBase + mouse button, or a wheel direction. Either shift counts as shift.
bool bindDown(int code) {
    if (code == settings::kKeyNone || code == settings::kWheelUp || code == settings::kWheelDown) {
        return false;   // (a wheel step is a press, never held)
    }
    if (code >= settings::kMouseBase) {
        return IsMouseButtonDown(code - settings::kMouseBase);
    }
    return IsKeyDown(code) || (code == KEY_LEFT_SHIFT && IsKeyDown(KEY_RIGHT_SHIFT));
}
bool bindPressed(int code) {
    if (code == settings::kKeyNone) {
        return false;
    }
    if (code == settings::kWheelUp || code == settings::kWheelDown) {
        return gWheelStep == (code == settings::kWheelUp ? 1 : -1);
    }
    if (code >= settings::kMouseBase) {
        return IsMouseButtonPressed(code - settings::kMouseBase);
    }
    return IsKeyPressed(code) || (code == KEY_LEFT_SHIFT && IsKeyPressed(KEY_RIGHT_SHIFT));
}
bool bindReleased(int code) {
    if (code == settings::kKeyNone || code == settings::kWheelUp || code == settings::kWheelDown) {
        return false;
    }
    if (code >= settings::kMouseBase) {
        return IsMouseButtonReleased(code - settings::kMouseBase);
    }
    return IsKeyReleased(code) || (code == KEY_LEFT_SHIFT && IsKeyReleased(KEY_RIGHT_SHIFT));
}

// The first connected controller as it is this frame (#107). raylib numbers buttons and axes as pad::State does.
pad::State readGamepad() {
    pad::State s;
    for (int g = 0; g < 4; g++) {
        if (!IsGamepadAvailable(g)) {
            continue;
        }
        s.connected = true;
        const int axes = std::min(GetGamepadAxisCount(g), static_cast<int>(pad::AXIS_COUNT));
        for (int a = 0; a < axes; a++) {
            s.axis[a] = GetGamepadAxisMovement(g, a);
        }
        for (int b = 1; b < pad::BUTTON_COUNT; b++) {
            s.button[b] = IsGamepadButtonDown(g, b);
        }
        break;
    }
    return s;
}

} // namespace

int main(int argc, char** argv) {
    if (platform::prefersOgre(argc, argv)) return platform::launchSibling(platform::Renderer::Ogre, argc, argv);   // V15
    const int selected = platform::selectRenderer(platform::Renderer::Legacy, argc, argv);
    if (selected >= 0) return selected;
    attachmodel::preload();   // attachment model files load in the background while the window opens
    gunmodel::preload();      // and so do the gun model files
    platform::GameLaunch launch;
    if (!launch.parse(argc, argv)) return 2;
    const bool scripted = launch.screenshotPath != nullptr;
    perf::enabled() = launch.perf;
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_HIGHDPI | FLAG_VSYNC_HINT);
    InitWindow(cfg::WIDTH, cfg::HEIGHT, (std::string(gameinfo::kName) + "  v" + gameinfo::kVersion).c_str());
    if (!IsWindowReady()) {
        std::fprintf(stderr, "Could not open a window (no display available?)\n");
        return 1;
    }
    SetExitKey(KEY_NULL);

    const std::string assets = findAssetsDir();
    Audio audio;
    audio.init(assets);
    bool captureSaved = false;
    Canvas canvas;
    canvas.init(assets, GetWindowScaleDPI().x);
    RenderTexture2D frameTarget{};
    if (!scripted) {
        frameTarget = LoadRenderTexture(std::max(cfg::WIDTH, GetRenderWidth()),
                                        std::max(cfg::HEIGHT, GetRenderHeight()));
        if (frameTarget.id) {
            SetTextureFilter(frameTarget.texture, TEXTURE_FILTER_BILINEAR);
            canvas.setFrameTarget(&frameTarget);
        } else {
            TraceLog(LOG_WARNING, "Display scaling unavailable: could not create the frame texture");
        }
    }

    {
        using platform::Screen;
        Screen screen = launch.initialScreen();
        MainMenu mainMenu;
        PauseMenu pauseMenu;
        DebriefMenu debriefMenu;
        platform::BackdropPreview preview;          // a change of map waits until browsing stops (#202)
        platform::MenuLoad pendingLoad = platform::MenuLoad::None;   // built next frame, after a LOADING frame
        // While the world stands still (pause, backpack, debrief, settings from pause) it is drawn once and kept: the
        // first such frame renders it and grabs it before the menu goes on top; later frames draw the grab (#207).
        Texture2D still{};
        bool stillValid = false;
        auto dropStill = [&] {
            if (stillValid) {
                UnloadTexture(still);
                stillValid = false;
            }
        };
        SettingsMenu settingsMenu;
        settings::VolumePreview volumePreview;   // the channel of a moved volume slider, heard once it is let go (#98)
        InventoryScreen inventoryScreen;
        inv::Bag bag;
        Screen settingsFrom = Screen::Menu;   // where BACK returns to
        Game game(audio, assets, launch.options);
        game.loadVisualAssets();   // the classic raycaster's photo textures (the simulation loads no images)
        launch.prepare(game, mainMenu, bag);
        int previousWindowMode = settings::DISPLAY_WINDOWED;
        auto changeDisplay = [&](const settings::Settings& prefs) {
            if (prefs.displayMode != settings::DISPLAY_FULLSCREEN) {
                previousWindowMode = prefs.displayMode;
            }
            applyDisplaySettings(prefs);
        };
        if (frameTarget.id) {
            changeDisplay(game.settings());
        }
        auto enterPlay = [&] {
            screen = Screen::Playing;
            if (!scripted) {
                DisableCursor();
                GetMouseDelta();  // drop the jump from re-capturing the cursor
            }
        };
        auto enterMenu = [&](Screen s) {
            if (screen == Screen::Playing) {
                // #808: leaving play for any menu (pause, inventory, debrief, focus loss) lets go of everything held.
                // The button's release happens in the menu, where bindReleased never reaches the game, so a grenade
                // held ready stayed "aiming" with its fuse running. A cooked grenade is thrown, as on release.
                if (s != Screen::Debrief) {
                    game.releaseTrigger();   // (the round is over at the debrief: nothing is thrown after it)
                }
                game.setInput(InputState());
            }
            screen = s;
            EnableCursor();
        };
        if (screen == Screen::Playing) {
            enterPlay();
        } else if (screen == Screen::Debrief) {
            debriefMenu.open(true, false, !game.debrief().won);   // a capture of the report: the bar already full
        }

        int frame = 0;
        const int perfWarmup = launch.screenshotFrames > 60 ? 30 : 0;
        std::vector<double> wallSamples;
        std::vector<int> scaleSamples;   // the dynamic world scale each measured frame was drawn at
        if (scripted && perf::enabled()) {
            wallSamples.reserve(launch.screenshotFrames - perfWarmup);
            scaleSamples.reserve(launch.screenshotFrames - perfWarmup);
        }
        double cpuMs = 0;
        double menuTime = 0;
        bool quit = false;
        double screenFadeSince = -1e9;   // when the screen last changed: the new one fades in from the dark (#115)
        while (!quit && !WindowShouldClose()) {
            const bool toggledDisplay = frameTarget.id && IsKeyPressed(KEY_ENTER)
                    && (IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT));
            if (toggledDisplay) {
                settings::Settings edited = game.settings();
                edited.displayMode = edited.displayMode == settings::DISPLAY_FULLSCREEN
                        ? previousWindowMode : settings::DISPLAY_FULLSCREEN;
                changeDisplay(edited);
                game.setSettings(edited);
                game.saveSettings();
            }
            if (frameTarget.id && screen != Screen::Playing) {
                const FrameFit fit = fitFrame();
                Rectangle pointerViewport = fit.destination;
                Vector2 units{1 / fit.scale, 1 / fit.scale};
#if defined(__APPLE__) && RAYLIB_VERSION_MAJOR >= 6
                // Fullscreen raylib exposes framebuffer pixels while Cocoa mouse events use window points.
                if (IsWindowFullscreen()) {
                    const int monitor = GetCurrentMonitor();
                    const float sx = static_cast<float>(std::max(1, GetMonitorWidth(monitor))) / GetScreenWidth();
                    const float sy = static_cast<float>(std::max(1, GetMonitorHeight(monitor))) / GetScreenHeight();
                    pointerViewport.x *= sx;
                    pointerViewport.y *= sy;
                    units.x /= sx;
                    units.y /= sy;
                }
#endif
                menuInput::setPointerViewport(pointerViewport, units);
            }
            if (scripted && perf::enabled() && frame == perfWarmup) {
                perf::reset();
            }
            const auto t0 = std::chrono::steady_clock::now();
            // Real frame time: Game::advance sub-steps a long frame (and drops a stall past bal::MAX_FRAME_TIME).
            // (Captures keep the old 50 ms cap, so frame-counted screenshots stay steady on a busy machine.)
            const double dt = scripted && launch.fixedStep ? 1.0 / 60.0
                    : std::min(scripted ? 0.05 : bal::MAX_FRAME_TIME, static_cast<double>(GetFrameTime()));
            menuTime += dt;
            pad::Reader& gamepad = pad::reader();
            gamepad.configureSticks(game.settings());
            gamepad.next(scripted ? pad::State() : readGamepad(), dt, game.settings().padKeys);
            if (!scripted && (GetMouseDelta().x != 0 || GetMouseDelta().y != 0 || IsMouseButtonPressed(MOUSE_BUTTON_LEFT))) {
                gamepad.keyboardMouseUsed();   // (prompts in controller glyphs can follow this, #63)
            }
            gWheelStep = screen == Screen::Playing ? gWheel.step(GetMouseWheelMove(), dt) : 0;
            if (screen != Screen::Playing) {
                game.flushProfile();   // menus have no simulation tick to flush the previous frame
                gWheel = WheelSteps();
            }

            const Screen screenBefore = screen;
            const int tabBefore = mainMenu.tab();
            const int moneyBefore = game.profile().money;
            // The shortcut owns this Enter press so it can't also activate a menu item or gameplay binding.
            if (!toggledDisplay) switch (screen) {
                case Screen::Menu: {
                    if (pendingLoad != platform::MenuLoad::None) {
                        // The LOADING frame is on screen: build now.
                        if (platform::runMenuLoad(game, mainMenu.layout(), mainMenu.environment(), mainMenu.loadout(), pendingLoad)) {
                            enterPlay();
                        }
                        break;
                    }
                    MenuAction a = scripted ? MenuAction::None : mainMenu.update(game.profile());
                    if (a == MenuAction::SelectionChanged) {
                        platform::menuSelectionChanged(game, mainMenu.layout(), mainMenu.environment(), mainMenu.loadout(), preview,
                                                       pendingLoad);
                    } else if (a == MenuAction::ProfileChanged) {
                        game.requestProfileSave();
                    } else if (a == MenuAction::Play) {
                        game.setDifficulty(mainMenu.difficultyLevel());
                        if (platform::menuPlay(game, mainMenu.layout(), mainMenu.environment(), mainMenu.loadout(), preview, pendingLoad)) {
                            enterPlay();
                        }
                    } else if (a == MenuAction::Settings) {
                        settingsFrom = Screen::Menu;
                        enterMenu(Screen::Settings);
                    } else if (a == MenuAction::Quit) {
                        quit = true;
                    }
                    if (preview.due(dt) && pendingLoad == platform::MenuLoad::None) {
                        pendingLoad = platform::MenuLoad::Backdrop;
                    }
                    break;
                }
                case Screen::Playing:
                    if (!scripted && platform::pausesForFocus(screen, IsWindowFocused(), IsWindowMinimized())) {
                        // Alt-tab or minimise: let go of everything held (a cooked grenade is thrown, as on release)
                        // and pause (#83). enterPlay drops the first mouse delta on RESUME.
                        enterMenu(Screen::Paused);   // (enterMenu releases the trigger and clears the input, #808)
                        break;
                    }
                    if (!scripted && (IsKeyPressed(KEY_ESCAPE) || gamepad.pausePressed())) {
                        enterMenu(Screen::Paused);
                        break;
                    }
                    if (!scripted && (bindPressed(game.settings().keys[settings::ACT_INVENTORY]) || gamepad.actionPressed(settings::ACT_INVENTORY)) && !game.playerDead()) {
                        bag = game.backpackBag();
                        inventoryScreen.reset();
                        enterMenu(Screen::Inventory);
                        break;
                    }
                    if (!scripted) {
                        InputState held = heldInput(game.settings(), bindDown);
                        gamepad.addHeld(held, game.settings());   // a controller holds the same actions (#107)
                        game.setInput(held);
                        const auto& keys = game.settings().keys;
                        // Aiming a variable scope the wheel changes its power; otherwise it is a bindable press (#114).
                        if (gWheelStep != 0 && game.wheelZoomsNow()) {
                            game.adjustScopeZoom(gWheelStep);   // variable scope magnification
                            gWheelStep = 0;
                        }
                        handleActionKeys(game, [&](settings::Action a) { return bindPressed(keys[a]) || gamepad.actionPressed(a); },
                                         bindReleased(keys[settings::ACT_FIRE]) || gamepad.actionReleased(settings::ACT_FIRE));
                        Vector2 look = GetMouseDelta();
                        const pad::Vec2 stick = gamepad.lookCounts(game.settings(), dt);
                        look.x += static_cast<float>(stick.x);
                        look.y += static_cast<float>(stick.y);
                        // Third person: the middle button (or the right one with empty hands) drags the camera round.
                        const bool orbit = game.orbitAllowed()
                                && (bindDown(game.settings().keys[settings::ACT_ORBIT]) || gamepad.actionDown(settings::ACT_ORBIT)
                                    || (game.unarmed() && (bindDown(game.settings().keys[settings::ACT_AIM])
                                        || gamepad.actionDown(settings::ACT_AIM))));
                        if (orbit) {
                            game.addOrbit(look.x, look.y);
                        } else {
                            game.addMouseLook(look.x, look.y);
                        }
                    }
                    if (scripted) launch.frameInput(game, frame);
                    {
                        PERF_SCOPE("updateGame");
                        game.advance(dt);
                    }
                    if (!scripted && game.debriefReady()) {
                        game.requestProfileSave();
                        debriefMenu.open(false, game.canRetryCheckpoint(), !game.debrief().won);
                        enterMenu(Screen::Debrief);
                    }
                    break;
                case Screen::Debrief: {
                    const MenuAction a = scripted ? MenuAction::None : debriefMenu.update(dt);
                    if (a == MenuAction::MainMenu) {
                        game.requestProfileSave();
                        pendingLoad = platform::MenuLoad::Backdrop;   // built behind a LOADING frame
                        mainMenu.openTab(0);
                        enterMenu(Screen::Menu);
                    } else if (a == MenuAction::RetryCheckpoint) {
                        if (!game.retryFromCheckpoint()) {
                            game.restartMap();
                        }
                        game.requestProfileSave();
                        enterPlay();
                    } else if (a == MenuAction::Restart || a == MenuAction::NextMap) {
                        game.requestProfileSave();
                        const int n = MapGenerator::kLayoutCount;
                        if (a == MenuAction::Restart) {
                            game.restartMap();   // RETRY: the same map again (#76)
                        } else {
                            game.replayLayout((game.playedLayout() + 1) % n);
                        }
                        enterPlay();
                    }
                    break;
                }
                case Screen::Inventory: {
                    const InventoryScreen::Result r =
                        inventoryScreen.update(bag, (bindPressed(game.settings().keys[settings::ACT_INVENTORY]) || gamepad.actionPressed(settings::ACT_INVENTORY)));
                    if (r == InventoryScreen::Result::Changed) {
                        game.setBackpackBag(bag);
                        dropStill();   // things dropped into the world, or a grenade put away: show it
                    } else if (r == InventoryScreen::Result::Close) {
                        game.setBackpackBag(bag);
                        enterPlay();
                    }
                    break;
                }
                case Screen::Paused: {
                    MenuAction a = scripted ? MenuAction::None : pauseMenu.update();
                    if (a == MenuAction::Resume) {
                        enterPlay();
                    } else if (a == MenuAction::Restart || a == MenuAction::NewMap) {
                        game.requestProfileSave();
                        if (a == MenuAction::Restart) {
                            game.restartMap();
                        } else {
                            game.regenerateMap();
                        }
                        enterPlay();
                    } else if (a == MenuAction::Loadout) {
                        mainMenu.openTab(1);
                        enterMenu(Screen::Menu);
                    } else if (a == MenuAction::Settings) {
                        settingsFrom = Screen::Paused;
                        enterMenu(Screen::Settings);
                    } else if (a == MenuAction::MainMenu) {
                        game.requestProfileSave();
                        pendingLoad = platform::MenuLoad::Backdrop;   // built behind a LOADING frame
                        mainMenu.openTab(0);
                        enterMenu(Screen::Menu);
                    } else if (a == MenuAction::Quit) {
                        quit = true;
                    }
                    break;
                }
                case Screen::Settings: {
                    settings::Settings edited = game.settings();
                    MenuAction a = scripted ? MenuAction::None : settingsMenu.update(edited, &game.profile());
                    if (a == MenuAction::ProfileChanged) {
                        game.requestProfileSave();
                    } else if (a == MenuAction::SettingsChanged) {
                        volumePreview.observe(game.settings(), edited);
                        if (settingsFrom == Screen::Paused && platform::settingsChangePicture(game.settings(), edited)) {
                            dropStill();   // the paused picture is drawn again with the new look
                        }
                        const auto& before = game.settings();
                        const bool displayChanged = before.displayMode != edited.displayMode;
                        const bool resolutionChanged = before.windowResolution != edited.windowResolution;
                        if (frameTarget.id && (displayChanged ||
                            (resolutionChanged && edited.displayMode == settings::DISPLAY_WINDOWED))) {
                            changeDisplay(edited);
                        }
                        game.setSettings(edited);
                        if (displayChanged || resolutionChanged || !IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                            game.saveSettings();   // not on every frame of a slider drag
                        }
                    } else if (a == MenuAction::Back) {
                        game.saveSettings();
                        enterMenu(settingsFrom);
                    }
                    if (volumePreview.channel >= 0 && !IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                        game.previewChannel(volumePreview);   // a step of the arrow keys, or the end of a drag
                        volumePreview = {};
                    }
                    break;
                }
            }
            if (screen != screenBefore) {
                screenFadeSince = menuTime;
            }
            game.flushProfile();   // a menu's changes are written once, at the end of the frame's input (#515)
            if (!scripted && screen != Screen::Playing) {
                // Menu sounds: a purchase, a new tab, or a click on a button, tab or card (#115).
                if (game.profile().money < moneyBefore) {
                    game.uiSound(Game::UiSound::Buy);
                } else if (screen == Screen::Menu && mainMenu.tab() != tabBefore) {
                    game.uiSound(Game::UiSound::Tab);
                } else if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && menuHover().anyHot()) {
                    game.uiSound(Game::UiSound::Click);
                }
            }
            game.applyMusic(scripted ? music::MODE_SILENT : platform::musicModeFor(screen, settingsFrom));   // captures stay silent
            audio.update();

            BeginDrawing();
            if (frameTarget.id) {
                BeginTextureMode(frameTarget);
                rlScalef(static_cast<float>(frameTarget.texture.width) / cfg::WIDTH,
                         static_cast<float>(frameTarget.texture.height) / cfg::HEIGHT, 1);
            }
            ClearBackground(BLACK);
            canvas.beginFrame();
            menuHover().frame(menuTime);
            const bool backdrop = screen == Screen::Menu || (screen == Screen::Settings && settingsFrom == Screen::Menu);
            const bool standsStill = platform::worldStandsStill(screen, settingsFrom);
            if (!standsStill) {
                dropStill();   // the world moves again (or the menu shows another level): grab afresh next time
            }
            if (backdrop) {
                game.renderBackdrop(canvas, dt);
                if (screen == Screen::Menu) {
                    mainMenu.draw(canvas, menuTime, game.profile(), game);
                    if (pendingLoad != platform::MenuLoad::None || launch.loadingCapture()) {
                        drawLoadingOverlay(canvas, mainMenu.selectedMapName());
                    }
                }
            } else {
                PERF_SCOPE("render");
                if (!standsStill) {
                    game.render(canvas);
                } else if (stillValid) {
                    drawFrameTexture(still, {0, 0, cfg::WIDTH, cfg::HEIGHT}, frameTarget.id != 0);
                } else {
                    game.render(canvas);
                    rlDrawRenderBatchActive();   // everything drawn so far is in the framebuffer
                    Image grab = frameTarget.id ? LoadImageFromTexture(frameTarget.texture) : LoadImageFromScreen();
                    still = LoadTextureFromImage(grab);
                    UnloadImage(grab);
                    stillValid = still.id != 0;   // (a failed upload: render live again next frame)
                    if (stillValid) {
                        SetTextureFilter(still, TEXTURE_FILTER_BILINEAR);
                    }
                }
                if (screen == Screen::Paused) {
                    pauseMenu.draw(canvas, game.currentMapName(), {game.conditionsText(), game.keyHintText()}, &game.settings());
                } else if (screen == Screen::Inventory) {
                    inventoryScreen.draw(canvas, bag, game.settings());
                } else if (screen == Screen::Debrief) {
                    debriefMenu.draw(canvas, game);
                }
            }
            if (screen == Screen::Settings) {
                settingsMenu.draw(canvas, game.settings());
            }
            {
                const double fade = uiease::fadeLeft(menuTime - screenFadeSince, bal::UI_SCREEN_FADE);
                if (fade > 0) {
                    canvas.setColor(RGBA(0, 0, 0, static_cast<int>(255 * bal::UI_SCREEN_FADE_PEAK * fade)));
                    canvas.fillRect(0, 0, cfg::WIDTH, cfg::HEIGHT);
                }
            }
            if (menuHover().takeRose() && !scripted && screen != Screen::Playing) {
                game.uiSound(Game::UiSound::Hover);
            }
            if (frameTarget.id) {
                EndTextureMode();
                ClearBackground(BLACK);
                drawFrameTexture(frameTarget.texture, fitFrame().destination, true);
            }
            cpuMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            {
                PERF_SCOPE("EndDrawing (GPU+swap)");
                EndDrawing();
            }
            if (scripted && perf::enabled() && frame >= perfWarmup) {
                const auto end = std::chrono::steady_clock::now();
                const double wallMs = std::chrono::duration<double, std::milli>(end - t0).count();
                wallSamples.push_back(wallMs);
                scaleSamples.push_back(game.worldScale());
                perf::add("frame (wall)", wallMs);
            }

            if (scripted && ++frame >= launch.screenshotFrames) {
                Image shot = LoadImageFromScreen();
                const std::string error = saveCapture(shot, launch.screenshotPath);
                const bool ok = error.empty();
                UnloadImage(shot);
                platform::reportCapture(ok, launch.screenshotPath, frame, cpuMs, perfWarmup, wallSamples, scaleSamples, error);
                captureSaved = ok;
                break;
            }
        }
        dropStill();
        game.saveProfile();   // points scored since the last save count as experience
    }

    canvas.shutdown();
    if (frameTarget.id) {
        UnloadRenderTexture(frameTarget);
    }
    audio.shutdown();
    CloseWindow();
    return scripted && !captureSaved ? 1 : 0;
}
