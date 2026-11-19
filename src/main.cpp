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
//   --fit-suppressor                deploy with a suppressor on the primary (screenshots)
//   --tab N                         open the menu on tab 0 map / 1 loadout / 2 character (with --menu)
//   --time N --weather N            0 day / 1 dusk / 2 night; 0 clear / 1 rain / 2 storm / 3 fog
//   --menu                          screenshot the start menu instead
//   --stairs / --floor              stand by the first staircase / on the floor it leads to (screenshots)
//   --outside                       stand in the street facing a building with an upper floor (screenshots)
//   --car                           stand at the roadside with a car coming (COMPOUND / TOWN; screenshots)
//   --truck                         stand beside the parked field truck (FIELD; screenshots)
//   --pos X Y                       start at a map position (screenshots; combine with --yaw)
//   --darken                        put out every other light (screenshots)
//   --holster / --orbit RAD         hands empty / swing the third-person camera round by RAD (screenshots)
//   --reload F                      empty the magazine and show the reload F (0..1) of the way through (add --frames 2)
//   --melee K                       start a swing of melee weapon K (use --frames to pick the moment; screenshots)
//   --kill                          down the nearest soldier (with --frame-enemy, --frames 30)
//   --blast                         a grenade fireball ahead (use --frames 20)
//   --heli                          the reinforcement helicopter hovering near you, unloading (use --frames 60)
//   --crouch                        crouched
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
//   --utils A B                     two utility types: 0 frag, 1 flash, 2 decoy, 3 smoke
//   --uniform N --helmet N --nvg N --gloves N  wear cosmetics without saving (screenshots)
//   --nvg-on                        start with night vision on (screenshots)
//   --lens N                        lens effects 0 off / 1 subtle / 2 full (screenshots; default: the saved setting)
//   --throw                         throw a grenade at start (screenshots)
//   --center                        start in the open middle of the map (screenshots)
//   --classic                       draw the world with the old CPU raycaster instead of the GPU 3D renderer
//   --weapon N                      start with weapon 0 rifle / 1 pistol (screenshots)
//   --fixed-step                    advance screenshot simulation by exactly 1/60 second per frame
//   --perf                          with --screenshot: print average ms per frame of each frame section (after 30 warm-up frames),
//                                   each measured frame's wall time and the dynamic world scale it was drawn at

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "audio/Audio.h"
#include "core/Config.h"
#include "core/PerfStats.h"
#include "game/Game.h"
#include "gfx/AttachModels.h"
#include "gfx/GunModels.h"
#include "gfx/Canvas.h"
#include "raylib.h"
#include "ui/InventoryScreen.h"
#include "ui/Menus.h"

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

// A binding is a keyboard code or kMouseBase + mouse button. Either shift counts as shift.
bool bindDown(int code) {
    if (code == settings::kKeyNone) {
        return false;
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
    if (code >= settings::kMouseBase) {
        return IsMouseButtonPressed(code - settings::kMouseBase);
    }
    return IsKeyPressed(code) || (code == KEY_LEFT_SHIFT && IsKeyPressed(KEY_RIGHT_SHIFT));
}
bool bindReleased(int code) {
    if (code == settings::kKeyNone) {
        return false;
    }
    if (code >= settings::kMouseBase) {
        return IsMouseButtonReleased(code - settings::kMouseBase);
    }
    return IsKeyReleased(code) || (code == KEY_LEFT_SHIFT && IsKeyReleased(KEY_RIGHT_SHIFT));
}

InputState pollHeldInput(const settings::Settings& s) {
    using namespace settings;
    InputState in;
    in.forward = bindDown(s.keys[ACT_FORWARD]);
    in.back = bindDown(s.keys[ACT_BACK]);
    in.left = bindDown(s.keys[ACT_LEFT]);
    in.right = bindDown(s.keys[ACT_RIGHT]);
    in.crouch = bindDown(s.keys[ACT_CROUCH]);
    in.sprint = bindDown(s.keys[ACT_SPRINT]);
    in.leanLeft = bindDown(s.keys[ACT_LEAN_LEFT]);
    in.leanRight = bindDown(s.keys[ACT_LEAN_RIGHT]);
    in.spaceHeld = bindDown(s.keys[ACT_FIRE_ALT]);
    in.interact = bindDown(s.keys[ACT_INTERACT]);
    in.fireHeld = bindDown(s.keys[ACT_FIRE]);
    in.aimHeld = bindDown(s.keys[ACT_AIM]);
    return in;
}

// Edge-triggered actions. (ESC opens the pause menu: see main.)
void handleActionKeys(Game& game, const settings::Settings& s) {
    using namespace settings;
    auto pressed = [&](Action a) { return bindPressed(s.keys[a]); };
    if (pressed(ACT_FIRE_ALT)) game.pressSpaceTrigger();
    if (pressed(ACT_RELOAD)) game.startReload();
    if (pressed(ACT_MELEE)) game.equipMeleeKey();
    if (pressed(ACT_MEDKIT)) game.medkitKey();
    if (pressed(ACT_LOAD_MAGS)) game.loadMagazines();
    if (pressed(ACT_JUMP)) game.jump();
    if (pressed(ACT_LASER)) game.toggleLaser();
    if (pressed(ACT_FLASHLIGHT)) game.toggleFlashlight();
    if (pressed(ACT_HOLSTER)) game.toggleHolster();
    if (pressed(ACT_BIG_MAP)) game.toggleBigMap();
    if (pressed(ACT_FIRE_MODE)) game.cycleFireMode();
    if (pressed(ACT_PRIMARY)) game.selectKey(0);
    if (pressed(ACT_SECONDARY)) game.selectKey(1);
    if (pressed(ACT_UTIL1)) game.utilityKey(1);
    if (pressed(ACT_UTIL2)) game.utilityKey(-1);
    if (pressed(ACT_CAMERA)) game.toggleCamera();
    if (pressed(ACT_KICK)) game.kickDoor();
    if (pressed(ACT_NVG)) game.toggleNvg();
    if (pressed(ACT_AIM_TOGGLE)) game.toggleAim();
    if (pressed(ACT_INSPECT)) game.inspectGun();
    if (pressed(ACT_CHECK_AMMO)) game.checkAmmo();
    if (pressed(ACT_COMPASS)) game.toggleCompass();     // raise / lower the left wrist and its compass   // pull the magazine and look; then a glance at the pouches
    if (pressed(ACT_MAGNIFIER)) game.toggleMagnifier();   // flips a fitted magnifier in or out while aiming
    if (pressed(ACT_INTERACT)) game.interactKey();
    if (pressed(ACT_FIRE)) game.pressTrigger();
    if (bindReleased(s.keys[ACT_FIRE])) game.releaseTrigger();
}

} // namespace

int main(int argc, char** argv) {
    attachmodel::preload();   // attachment model files load in the background while the window opens
    gunmodel::preload();      // and so do the gun model files
    const char* screenshotPath = nullptr;
    bool fixedStep = false;
    int screenshotFrames = 120;
    GameOptions options;
    double yaw = 0;
    bool hasYaw = false;
    double pitchShot = 0;
    bool hasPitch = false;
    bool crouchShot = false;
    double airShot = -1;
    bool blastShot = false;
    bool killShot = false;
    bool heliShot = false;
    bool frameEnemy = false;
    bool menuShot = false;
    bool settingsShot = false;
    bool packShot = false;
    bool meleeReady = false;
    bool aimShot = false;
    bool fireShot = false;
    bool shatterShot = false;
    int meleeShot = -1;
    double reloadShot = -1;
    double inspectShot = -1;
    int railMenuShot = -1;
    bool holsterShot = false;
    double orbitShot = 0;
    int stairsShot = 0;   // 1: by the first staircase, 2: after climbing it
    bool outsideShot = false;   // stand in the street facing a two-storey building
    bool carShot = false;       // stand at the roadside with a car coming
    bool truckShot = false;     // frame the parked field truck
    int attachWeapon = -1;
    int attachIds[attach::SLOT_COUNT] = {0, 0, 0, 0};
    int moneyShot = -1;
    int mountShot[3] = {0, 0, 0};
    int skinShot = 0;
    bool darkenShot = false;
    bool hasPos = false;
    double posX = 0, posY = 0;
    bool thirdShot = false;
    bool grenadeShot = false;
    bool centerShot = false;
    bool throwShot = false;
    double smokeShot = -1;   // --smoke D: a spread smoke cloud D units ahead
    int primaryShot = -1, secondaryShot = -1, utilA = -1, utilB = -1;
    int uniformShot = -1, helmetShot = -1, nvgShot = -1, glovesShot = -1;
    bool nvgOnShot = false;
    int lensShot = -1;
    int tabShot = 0;
    int timeShot = -2, weatherShot = -2;
    int weaponShot = 0;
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
        } else if (std::strcmp(argv[i], "--third-person") == 0) {
            thirdShot = true;
        } else if (std::strcmp(argv[i], "--primary") == 0 && i + 1 < argc) {
            primaryShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--secondary") == 0 && i + 1 < argc) {
            secondaryShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--utils") == 0 && i + 2 < argc) {
            utilA = std::atoi(argv[++i]);
            utilB = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--uniform") == 0 && i + 1 < argc) {
            uniformShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--helmet") == 0 && i + 1 < argc) {
            helmetShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--nvg") == 0 && i + 1 < argc) {
            nvgShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--gloves") == 0 && i + 1 < argc) {
            glovesShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--time") == 0 && i + 1 < argc) {
            timeShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--weather") == 0 && i + 1 < argc) {
            weatherShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--tab") == 0 && i + 1 < argc) {
            tabShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--lens") == 0 && i + 1 < argc) {
            lensShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--nvg-on") == 0) {
            nvgOnShot = true;
        } else if (std::strcmp(argv[i], "--throw") == 0) {
            throwShot = true;
        } else if (std::strcmp(argv[i], "--center") == 0) {
            centerShot = true;
        } else if (std::strcmp(argv[i], "--fixed-step") == 0) {
            fixedStep = true;
        } else if (std::strcmp(argv[i], "--perf") == 0) {
            perf::enabled() = true;
        } else if (std::strcmp(argv[i], "--classic") == 0) {
            options.classicRenderer = true;
        } else if (std::strcmp(argv[i], "--weapon") == 0 && i + 1 < argc) {
            weaponShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--grenade") == 0) {
            grenadeShot = true;
        } else if (std::strcmp(argv[i], "--smoke") == 0 && i + 1 < argc) {
            smokeShot = std::atof(argv[++i]);
        } else if (std::strcmp(argv[i], "--menu") == 0) {
            menuShot = true;
        } else if (std::strcmp(argv[i], "--attach") == 0 && i + 6 < argc) {
            attachWeapon = std::atoi(argv[++i]);
            for (int s = 0; s < 6; s++) {   // optic, muzzle, grip, mag, laser, rails (the flashlight slot is not on the command line)
                attachIds[s] = std::atoi(argv[++i]);
            }
        } else if (std::strcmp(argv[i], "--skin") == 0 && i + 1 < argc) {
            skinShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--mount") == 0 && i + 3 < argc) {
            for (int& v : mountShot) {
                v = std::atoi(argv[++i]);
            }
        } else if (std::strcmp(argv[i], "--money") == 0 && i + 1 < argc) {
            moneyShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--pos") == 0 && i + 2 < argc) {
            posX = std::atof(argv[++i]);
            posY = std::atof(argv[++i]);
            hasPos = true;
        } else if (std::strcmp(argv[i], "--outside") == 0) {
            outsideShot = true;
        } else if (std::strcmp(argv[i], "--car") == 0) {
            carShot = true;
        } else if (std::strcmp(argv[i], "--truck") == 0) {
            truckShot = true;
        } else if (std::strcmp(argv[i], "--stairs") == 0) {
            stairsShot = 1;
        } else if (std::strcmp(argv[i], "--floor") == 0) {
            stairsShot = 2;
        } else if (std::strcmp(argv[i], "--rail-menu") == 0 && i + 1 < argc) {
            railMenuShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--holster") == 0) {
            holsterShot = true;
        } else if (std::strcmp(argv[i], "--orbit") == 0 && i + 1 < argc) {
            orbitShot = std::atof(argv[++i]);
        } else if (std::strcmp(argv[i], "--reload") == 0 && i + 1 < argc) {
            reloadShot = std::atof(argv[++i]);
        } else if (std::strcmp(argv[i], "--melee-ready") == 0) {
            meleeReady = true;
        } else if (std::strcmp(argv[i], "--pack") == 0) {
            packShot = true;
        } else if (std::strcmp(argv[i], "--inspect") == 0 && i + 1 < argc) {
            inspectShot = std::atof(argv[++i]);
        } else if (std::strcmp(argv[i], "--melee") == 0 && i + 1 < argc) {
            meleeShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--darken") == 0) {
            darkenShot = true;
        } else if (std::strcmp(argv[i], "--shatter") == 0) {
            shatterShot = true;
        } else if (std::strcmp(argv[i], "--aim") == 0) {
            aimShot = true;
        } else if (std::strcmp(argv[i], "--fire") == 0) {
            fireShot = true;
        } else if (std::strcmp(argv[i], "--settings") == 0) {
            settingsShot = true;
        } else if (std::strcmp(argv[i], "--frame-enemy") == 0) {
            frameEnemy = true;
        } else if (std::strcmp(argv[i], "--fit-suppressor") == 0) {
            fitSuppressor = true;
        } else if (std::strcmp(argv[i], "--kill") == 0) {
            killShot = true;
        } else if (std::strcmp(argv[i], "--blast") == 0) {
            blastShot = true;
        } else if (std::strcmp(argv[i], "--heli") == 0) {
            heliShot = true;
        } else if (std::strcmp(argv[i], "--crouch") == 0) {
            crouchShot = true;
        } else if (std::strcmp(argv[i], "--air") == 0 && i + 1 < argc) {
            airShot = std::atof(argv[++i]);
        } else if (std::strcmp(argv[i], "--pitch") == 0 && i + 1 < argc) {
            pitchShot = std::atof(argv[++i]);
            hasPitch = true;
        } else if (std::strcmp(argv[i], "--yaw") == 0 && i + 1 < argc) {
            yaw = std::atof(argv[++i]);
            hasYaw = true;
        }
    }
    const bool scripted = screenshotPath != nullptr;
#if defined(__EMSCRIPTEN__)
    // WebGL2 cannot read the depth buffer back, which the GPU world renderer needs: the browser build uses the raycaster.
    options.classicRenderer = true;
#endif
    // Screenshot runs never touch the player's real save file.
    if (!scripted) {
        options.profilePath = defaultProfilePath();
        options.env = {-1, -1};   // a fresh sky every mission until the menu says otherwise
    }
    if (!scripted) options.settingsPath = settings::defaultSettingsPath();
    if (timeShot > -2) options.env.time = timeShot;
    if (weatherShot > -2) options.env.weather = weatherShot;

    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_HIGHDPI | FLAG_VSYNC_HINT);
    InitWindow(cfg::WIDTH, cfg::HEIGHT, "FPS Game");
    if (!IsWindowReady()) {
        std::fprintf(stderr, "Could not open a window (no display available?)\n");
        return 1;
    }
    SetExitKey(KEY_NULL);

    const std::string assets = findAssetsDir();
    Audio audio;
    audio.init(assets);
    Canvas canvas;
    canvas.init(assets, GetWindowScaleDPI().x);

    {
        enum class Screen { Menu, Playing, Paused, Settings, Inventory };
        // Interactive runs start at the menu; screenshot runs go straight in.
        Screen screen = scripted && !menuShot ? Screen::Playing : Screen::Menu;
        if (settingsShot) {
            screen = Screen::Settings;
        }
        if (packShot) {
            screen = Screen::Inventory;
        }
        MainMenu mainMenu;
        mainMenu.openTab(tabShot);
        if (railMenuShot >= 0) {
            mainMenu.previewRailMenu(attachWeapon >= 0 ? attachWeapon : 0, railMenuShot);
        }
        PauseMenu pauseMenu;
        SettingsMenu settingsMenu;
        InventoryScreen inventoryScreen;
        inv::Bag bag;
        Screen settingsFrom = Screen::Menu;   // where BACK returns to
        Game game(audio, assets, options);
        game.loadVisualAssets();   // the classic raycaster's photo textures (the simulation loads no images)
        if (packShot) {
            bag = game.backpackBag();
            bag.util[loadout::UTIL_FLASH] += 3;   // a few spare ones to show
            bag.util[loadout::UTIL_DECOY] += 2;
        }
        if (frameEnemy) {
            game.frameNearestEnemy();
        }
        {
            // Screenshot-only overrides: loadout and cosmetics.
            loadout::Loadout kit = game.currentLoadout();
            if (primaryShot >= 0) kit.primary = primaryShot;
            if (secondaryShot >= 0) kit.secondary = secondaryShot;
            if (utilA >= 0 && utilB >= 0) {
                for (int& u : kit.utils) u = 0;
                kit.utils[utilA] = loadout::utilDef(utilA).count;
                kit.utils[utilB] = loadout::utilDef(utilB).count;
            }
            if (primaryShot >= 0 || secondaryShot >= 0 || utilA >= 0) {
                game.setLoadout(kit);
                game.newLevel(options.layout);
            }
            Profile& pr = game.profile();
            if (uniformShot >= 0) pr.uniform = uniformShot;
            if (helmetShot >= 0) pr.helmet = helmetShot;
            if (nvgShot >= 0) pr.nvg = nvgShot;
            if (glovesShot >= 0) pr.gloves = glovesShot;
            if (moneyShot >= 0) pr.money = moneyShot;
            if (fitSuppressor) {
                // Screw a can onto the gun in hand and redeploy with it.
                const int gun = game.currentLoadout().primary;
                if (attach::fits(gun, attach::SUPPRESSOR)) {
                    pr.attOwned |= uint64_t{1} << attach::SUPPRESSOR;
                    pr.fit[gun][attach::MUZZLE] = attach::SUPPRESSOR;
                    game.newLevel(options.layout);
                }
            }
            if (attachWeapon >= 0 && attachWeapon < loadout::WEAPON_COUNT) {
                for (int id : attachIds) {
                    if (attach::fits(attachWeapon, id)) {
                        pr.attOwned |= uint64_t{1} << id;
                        pr.fit[attachWeapon][attach::def(id).slot] = id;
                    }
                }
                attach::Fit& f = pr.fit[attachWeapon];
                for (int sl = 0; sl < attach::SLOT_COUNT; sl++) {
                    f.skin[sl] = f[sl] != attach::NONE ? skinShot : 0;
                }
                f.opticSlide = mountShot[0];
                f.laserSlide = mountShot[1];
                f.laserSide = mountShot[2];
                f.clampMounts(attachWeapon);
                game.newLevel(options.layout);   // pick the parts up
            }
            if (nvgOnShot) game.toggleNvg();
            if (lensShot >= 0) {
                settings::Settings s = game.settings();
                s.lens = lensShot;
                s.clamp();
                game.setSettings(s);
            }
        }
        if (meleeShot >= 0) {
            loadout::Loadout kit = game.currentLoadout();
            kit.melee = meleeShot;
            game.setLoadout(kit);
            game.newLevel(options.layout);
            game.skipFade();
            game.meleeKey();   // start swinging: pick the frame with --frames
        }
        if (reloadShot >= 0) {
            game.skipFade();
            game.startReloadAt(reloadShot);   // with --frames 2 the frame shows this moment of the reload
        }
        if (meleeReady) {
            game.skipFade();
            game.equipMeleeKey();   // key 3: the melee weapon out and ready (screenshots)
        }
        if (inspectShot >= 0) {
            game.skipFade();
            game.inspectAt(inspectShot);   // freeze-frame the H inspection at this fraction (with --frames 2)
        }
        if (stairsShot > 0) {
            game.standByStairs(stairsShot == 2);
        }
        if (outsideShot) {
            game.standOutsideStoreyBuilding();
        }
        if (carShot) {
            game.standByTraffic();
        }
        if (truckShot) {
            game.standByFieldTruck();
        }
        if (shatterShot) {
            game.shatterEveryOtherPane();
        }
        if (centerShot) {
            game.moveToCenter();
        }
        if (darkenShot) {
            game.breakEveryOtherLight();
        }
        if (hasPos) {
            game.moveTo(posX, posY);
        }
        if (killShot) {
            game.killNearestForShot();
        }
        if (blastShot) {
            game.demoBlast();
        }
        if (heliShot) {
            game.heliForShot();
        }
        if (crouchShot) {
            game.setCrouchForShot(1.0);
        }
        if (hasPitch) {
            game.setPitchForShot(pitchShot);
        }
        if (hasYaw) {
            game.setYaw(yaw);
        }
        if (weaponShot != 0) {
            game.selectWeapon(weaponShot);
        }
        if (throwShot) {
            game.skipFade();
            game.throwUtility();
        }
        if (holsterShot) {
            game.toggleHolster();
        }
        if (thirdShot) {
            game.toggleCamera();
            game.setOrbit(orbitShot);
        }
        if (grenadeShot) {
            game.dropDemoGrenade();
        }
        if (smokeShot >= 0) {
            game.dropDemoSmoke(smokeShot);
        }
        auto enterPlay = [&] {
            screen = Screen::Playing;
            if (!scripted) {
                DisableCursor();
                GetMouseDelta();  // drop the jump from re-capturing the cursor
            }
        };
        auto enterMenu = [&](Screen s) {
            screen = s;
            EnableCursor();
        };
        if (screen == Screen::Playing) {
            enterPlay();
        }

        int frame = 0;
        int perfFrames = 0;
        const int perfWarmup = screenshotFrames > 60 ? 30 : 0;
        std::vector<double> wallSamples;
        std::vector<int> scaleSamples;   // the dynamic world scale each measured frame was drawn at
        if (scripted && perf::enabled()) {
            wallSamples.reserve(screenshotFrames - perfWarmup);
            scaleSamples.reserve(screenshotFrames - perfWarmup);
        }
        double cpuMs = 0;
        double menuTime = 0;
        bool quit = false;
        while (!quit && !WindowShouldClose()) {
            if (scripted && perf::enabled() && frame == perfWarmup) {
                perf::reset();
                perfFrames = 0;
            }
            const auto t0 = std::chrono::steady_clock::now();
            const double dt = scripted && fixedStep ? 1.0 / 60.0 : std::min(0.05, static_cast<double>(GetFrameTime()));
            menuTime += dt;

            switch (screen) {
                case Screen::Menu: {
                    MenuAction a = scripted ? MenuAction::None : mainMenu.update(game.profile());
                    if (a == MenuAction::SelectionChanged) {
                        game.setLoadout(mainMenu.loadout());
                        game.setEnvChoice(mainMenu.environment());
                        game.newLevel(mainMenu.layout());
                    } else if (a == MenuAction::ProfileChanged) {
                        game.saveProfile();
                    } else if (a == MenuAction::Play) {
                        game.setLoadout(mainMenu.loadout());
                        game.setEnvChoice(mainMenu.environment());
                        game.newLevel(mainMenu.layout());
                        enterPlay();
                    } else if (a == MenuAction::Settings) {
                        settingsFrom = Screen::Menu;
                        enterMenu(Screen::Settings);
                    } else if (a == MenuAction::Quit) {
                        quit = true;
                    }
                    break;
                }
                case Screen::Playing:
                    if (!scripted && IsKeyPressed(KEY_ESCAPE)) {
                        enterMenu(Screen::Paused);
                        break;
                    }
                    if (!scripted && bindPressed(game.settings().keys[settings::ACT_INVENTORY]) && !game.playerDead()) {
                        game.setInput(InputState());
                        bag = game.backpackBag();
                        inventoryScreen.reset();
                        enterMenu(Screen::Inventory);
                        break;
                    }
                    if (!scripted) {
                        game.setInput(pollHeldInput(game.settings()));
                        handleActionKeys(game, game.settings());
                        const float wheel = GetMouseWheelMove();
                        if (wheel != 0.0f) {
                            game.adjustScopeZoom(wheel > 0 ? 1 : -1);   // variable scope magnification
                        }
                        Vector2 look = GetMouseDelta();
                        // Third person: the middle button (or the right one with empty hands) drags the camera round.
                        const bool orbit = game.orbitAllowed()
                                && (IsMouseButtonDown(MOUSE_BUTTON_MIDDLE) || (game.unarmed() && bindDown(game.settings().keys[settings::ACT_AIM])));
                        if (orbit) {
                            game.addOrbit(look.x, look.y);
                        } else {
                            game.addMouseLook(look.x, look.y);
                        }
                    }
                    if (scripted && (aimShot || fireShot)) {
                        InputState aim;
                        aim.aimHeld = aimShot;
                        aim.fireHeld = fireShot && frame >= screenshotFrames - 3;
                        game.setInput(aim);
                    }
                    if (scripted && airShot >= 0) {
                        game.setAirForShot(airShot);
                    }
                    {
                        PERF_SCOPE("updateGame");
                        game.updateGame(dt);
                    }
                    break;
                case Screen::Inventory: {
                    const InventoryScreen::Result r =
                        inventoryScreen.update(bag, bindPressed(game.settings().keys[settings::ACT_INVENTORY]));
                    if (r == InventoryScreen::Result::Changed) {
                        game.setBackpackBag(bag);
                    } else if (r == InventoryScreen::Result::Close) {
                        game.setBackpackBag(bag);
                        enterPlay();
                    }
                    break;
                }
                case Screen::Paused: {
                    MenuAction a = pauseMenu.update();
                    if (a == MenuAction::Resume) {
                        enterPlay();
                    } else if (a == MenuAction::Restart) {
                        game.saveProfile();
                        game.regenerateMap();
                        enterPlay();
                    } else if (a == MenuAction::Loadout) {
                        mainMenu.openTab(1);
                        enterMenu(Screen::Menu);
                    } else if (a == MenuAction::Settings) {
                        settingsFrom = Screen::Paused;
                        enterMenu(Screen::Settings);
                    } else if (a == MenuAction::MainMenu) {
                        game.saveProfile();
                        game.newLevel(mainMenu.layout());
                        mainMenu.openTab(0);
                        enterMenu(Screen::Menu);
                    } else if (a == MenuAction::Quit) {
                        quit = true;
                    }
                    break;
                }
                case Screen::Settings: {
                    settings::Settings edited = game.settings();
                    MenuAction a = scripted ? MenuAction::None : settingsMenu.update(edited);
                    if (a == MenuAction::SettingsChanged) {
                        game.setSettings(edited);
                        if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                            game.saveSettings();   // not on every frame of a slider drag
                        }
                    } else if (a == MenuAction::Back) {
                        game.saveSettings();
                        enterMenu(settingsFrom);
                    }
                    break;
                }
            }
            audio.update();

            BeginDrawing();
            ClearBackground(BLACK);
            canvas.beginFrame();
            const bool backdrop = screen == Screen::Menu || (screen == Screen::Settings && settingsFrom == Screen::Menu);
            if (backdrop) {
                game.renderBackdrop(canvas, dt);
                if (screen == Screen::Menu) {
                    mainMenu.draw(canvas, menuTime, game.profile(), game);
                }
            } else {
                PERF_SCOPE("render");
                game.render(canvas);
                if (screen == Screen::Paused) {
                    pauseMenu.draw(canvas, game.currentMapName());
                } else if (screen == Screen::Inventory) {
                    inventoryScreen.draw(canvas, bag);
                }
            }
            if (screen == Screen::Settings) {
                settingsMenu.draw(canvas, game.settings());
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
            perfFrames++;

            if (scripted && ++frame >= screenshotFrames) {
                Image shot = LoadImageFromScreen();
                bool ok = ExportImage(shot, screenshotPath);
                UnloadImage(shot);
                std::printf("%s %s | %d frames | avg CPU update+render %.2f ms\n",
                            ok ? "saved" : "FAILED to save", screenshotPath, frame, cpuMs / frame);
                if (perf::enabled()) {
                    perf::report(perfFrames);
                    for (size_t i = 0; i < wallSamples.size(); ++i) {
                        std::printf("wall_sample %zu %.6f ms\n", i + perfWarmup + 1, wallSamples[i]);
                    }
                    const auto at2 = std::count(scaleSamples.begin(), scaleSamples.end(), 2);
                    std::printf("world_scale frames_at_2 %td frames_at_1 %td\n", at2,
                                static_cast<std::ptrdiff_t>(scaleSamples.size()) - at2);
                    for (size_t i = 0; i < scaleSamples.size(); ++i) {
                        std::printf("scale_sample %zu %d\n", i + perfWarmup + 1, scaleSamples[i]);
                    }
                }
                break;
            }
        }
        game.saveProfile();   // points scored since the last save count as experience
    }

    canvas.shutdown();
    audio.shutdown();
    CloseWindow();
    return 0;
}
