#pragma once

#include <string>

#include "core/Balance.h"
#include "core/Config.h"

#include "core/Lens.h"
#include "core/Mix.h"
#include "core/Rgba.h"

// Player preferences: controls, audio and comfort options. Stored as a tiny
// text file next to (but separate from) the profile, so wiping progress does
// not reset the player's mouse sensitivity.
namespace settings {

// What the screen turns into when a flashbang goes off in your face.
enum FlashColor { FLASH_WHITE = 0, FLASH_GRAY, FLASH_AMBER, FLASH_BLUE, FLASH_BLACK, FLASH_COLOR_COUNT };

// How strongly lightning lights the scene (and flickers the screen).
enum Lightning { LIGHTNING_FULL = 0, LIGHTNING_SOFT, LIGHTNING_OFF, LIGHTNING_COUNT };

// How much is drawn over the view: REALISTIC shows only what you could see in real life (the gear itself, the
// state of your body), CLASSIC the old game HUD (ammo card, slots, crosshair, minimap, compass strip, markers).
enum HudMode { HUD_REALISTIC = 0, HUD_CLASSIC, HUD_COUNT };
const char* hudName(int h);

// Edge smoothing of the 3D world (core/Smoothing.h): AUTO lowers it while frames run long.
enum Smoothing { SMOOTH_AUTO = 0, SMOOTH_HIGH, SMOOTH_OFF, SMOOTH_COUNT };
const char* smoothingName(int s);

// Colour blind palette of the stealth HUD (core/StatusPalette.h). Every state also has a non-colour cue.
enum ColorBlind { CB_OFF = 0, CB_PROTANOPIA, CB_DEUTERANOPIA, CB_TRITANOPIA, CB_COUNT };
const char* colorBlindName(int c);

// Crouch, sprint, lean and aim: held down, or pressed once to switch on and again to switch off (#74).
enum HoldMode { MODE_HOLD = 0, MODE_TOGGLE, MODE_COUNT };
const char* holdModeName(int m);

const char* flashColorName(int c);
const char* lightningName(int l);
RGBA flashColorRgb(int c);

// Everything the player can rebind. A binding is a raylib keyboard code, or
// kMouseBase + button for a mouse button (0 left, 1 right, 2 middle).
enum Action {
    ACT_FORWARD = 0, ACT_BACK, ACT_LEFT, ACT_RIGHT, ACT_CROUCH, ACT_SPRINT, ACT_LEAN_LEFT, ACT_LEAN_RIGHT,
    ACT_JUMP, ACT_INTERACT, ACT_KICK, ACT_FIRE, ACT_FIRE_ALT, ACT_AIM, ACT_RELOAD, ACT_MELEE, ACT_FIRE_MODE,
    ACT_PRIMARY, ACT_SECONDARY, ACT_HOLSTER, ACT_UTIL1, ACT_UTIL2, ACT_MEDKIT, ACT_LASER, ACT_FLASHLIGHT,
    ACT_NVG, ACT_CAMERA, ACT_BIG_MAP, ACT_LOAD_MAGS, ACT_INVENTORY, ACT_AIM_TOGGLE, ACT_INSPECT,
    ACT_MAGNIFIER, ACT_CHECK_AMMO, ACT_COMPASS, ACT_MIRROR, ACT_RADIO, ACT_SHOUT,   // new actions go on the end: saved key lists keep their places
    ACT_ORBIT,   // hold to swing the third-person camera round (#119)
    ACT_NEXT_WEAPON, ACT_PREV_WEAPON,   // the mouse wheel by default (#114)
    ACTION_COUNT
};
constexpr int kMouseBase = 1000;
constexpr int kKeyNone = 0;
// The mouse wheel, as binding codes: one step up or down counts as a press (#114).
constexpr int kWheelUp = kMouseBase + 100;
constexpr int kWheelDown = kMouseBase + 101;
// Bumped whenever default bindings change; older files are migrated on load (see Settings::load).
constexpr int kSettingsVersion = 7;   // 7: the camera orbit is an action (middle mouse), the magnifier moves to I; 6: 3 equips the melee weapon, 4 cycles utilities, Z is free; 5: B toggles aiming, E leans right again (older files keep their other settings but get the new keys)

// Key lists from this version on use today's action order (new actions only ever go on the end), so they are kept:
// a key still on that version's default moves to today's default, a key the player chose stays (#79). Versions 1
// and 2 had another action list and start from the defaults.
constexpr int kKeysKeptSince = 3;
// The default key of action `a` in a settings file of `version` (kKeysKeptSince .. kSettingsVersion).
int defaultKeyIn(int version, int a);

// double -> int without undefined behaviour: NaN gives lo, otherwise clamped into lo..hi before the cast.
int toIntClamped(double v, int lo, int hi);

const char* actionName(int a);
bool heldAction(int a);   // held down rather than pressed: never bindable to the mouse wheel
int defaultKey(int a);

enum DisplayMode { DISPLAY_WINDOWED = 0, DISPLAY_BORDERLESS, DISPLAY_FULLSCREEN, DISPLAY_MODE_COUNT };
struct WindowResolution { int width, height; };
// Keep entries stable: the saved setting is an index into this table.
inline constexpr WindowResolution kWindowResolutions[] = {
    {960, 640}, {cfg::WIDTH, cfg::HEIGHT}, {1280, 720}, {1600, 900}, {1920, 1080}
};
inline constexpr int kWindowResolutionCount = sizeof(kWindowResolutions) / sizeof(kWindowResolutions[0]);
inline constexpr int kDefaultWindowResolution = 1;

struct Settings {
    int displayMode = DISPLAY_WINDOWED;
    int windowResolution = kDefaultWindowResolution;
    double mouseSens = 1.0;     // multiplier on the base look speed
    double aimSens = 1.0;       // extra multiplier while aiming down sights
    double verticalSens = 1.0;  // vertical look relative to horizontal (1 = the same speed both ways; #69)
    double padSens = 1.0;       // controller right-stick look speed (core/Gamepad.h, #107), kSensMin..kSensMax
    double padDeadzone = bal::PAD_LOOK_DEAD;
    double padMoveDeadzone = bal::PAD_MOVE_DEAD;
    double padCurve = bal::PAD_LOOK_CURVE;
    bool padInvertY = false;
    bool invertY = false;
    int crouchMode = MODE_HOLD;  // HoldMode (#74)
    int sprintMode = MODE_HOLD;
    int leanMode = MODE_HOLD;
    int aimMode = MODE_HOLD;
    bool mouseSmoothing = false;
    double masterVolume = 1.0;  // everything
    double weatherVolume = 1.0; // rain and thunder (on top of ambience)
    double effectsVolume = 1.0;  // the volume channels (core/Mix.h, #98): gunfire, footsteps, impacts, doors
    double ambienceVolume = 1.0; // rain, thunder, wind and the other beds
    double voiceVolume = 1.0;    // enemy callouts, radio, pain and death cries
    double uiVolume = 1.0;       // menu clicks, purchase chimes, the stage jingle
    double musicVolume = 1.0;    // the menu theme, the mission score and its stingers (#174)
    int flashColor = FLASH_WHITE;
    double hitFlinch = 1.0;     // 0..1: how hard being hit knocks the view (0 = off, a comfort option)
    double cameraShake = 1.0;   // 0..1: how far blasts, falls and vehicles shake the picture (cosmetic; #105)
    double viewBob = 1.0;       // 0..1: the gun's walking bob and the eye's dip on stair treads (cosmetic; #105)
    double fov = kFovDefault;   // horizontal field of view at the hip, degrees (#90); aiming still ends at the gun's own view
    double flashStrength = 1.0; // 0.1..1: peak opacity of the flashbang screen
    int lightning = LIGHTNING_FULL;
    bool gore = true;           // blood sprays, pools and stains
    int smoothing = SMOOTH_AUTO;
    int lens = lens::LENS_FULL;  // the view through a visor / body camera (core/Lens.h): OFF, SUBTLE or FULL
    int hud = HUD_REALISTIC;
    int colorblind = CB_OFF;     // palette of the noise meter, alert chip and minimap marks
    bool classicHud() const { return hud == HUD_CLASSIC; }

    int keys[ACTION_COUNT];
    int padKeys[ACTION_COUNT];
    void resetPad();
    void rebindPad(int action, int code);
    // Not saved. load() sets them when the file was from an older version (it is saved again in the new format) and
    // when that left one of the player's actions unbound because its new default was already taken (the menu shows a
    // notice until the KEYBINDS page is opened).
    bool upgraded = false;
    bool keysChanged = false;
    // The version line of the last loaded file (0: none). A file written by a newer build is read (its known keys are
    // kept) but never written back: this build would drop the keys it does not know (#812).
    int fileVersion = 0;
    bool fromNewerBuild() const { return fileVersion > kSettingsVersion; }

    Settings();

    static constexpr double kSensMin = 0.2, kSensMax = 3.0;
    static constexpr double kVertMin = 0.5, kVertMax = 2.0;
    static constexpr double kVertLegacy = 0.69;   // the old fixed ratio, for settings files written before it was a setting
    static constexpr double kFlashMin = 0.1;
    static constexpr double kFovDefault = 75.0, kFovMin = 65.0, kFovMax = 110.0;

    // Pulls every field back into its valid range (after loading or editing).
    void clamp();
    // Binds `code` to action `a`; whichever action had it swaps to a's old key. kKeyNone unbinds `a`.
    void rebind(int a, int code);
    void resetKeys();
    // The slider of volume channel `ch` (audiomix::Channel; 0 for an unknown channel).
    double channelVolume(int ch) const;
    // How loud a sound on channel `ch` plays: master x that channel (#98).
    double channelGain(int ch) const { return masterVolume * channelVolume(ch); }
    // Scale applied to the lightning's visual flash: 1, 0.35 or 0.
    double lightningScale() const;

    // Empty path = no persistence (tests, screenshots).
    bool load(const std::string& path);
    bool save(const std::string& path) const;
};

// The volume channel to play a sample on after a volume slider moved from `before` to `after` (#98), or -1 when no
// volume changed: MASTER plays a UI click, RAIN AND THUNDER a thunder clap (ambience).
int volumePreviewChannel(const Settings& before, const Settings& after);

// Remember which slider moved until the drag ends. Weather shares the ambience bus.
struct VolumePreview {
    int channel = -1;
    bool weather = false;

    void observe(const Settings& before, const Settings& after) {
        const int changed = volumePreviewChannel(before, after);
        if (changed >= 0) {
            channel = changed;
            weather = before.weatherVolume != after.weatherVolume;
        }
    }
};

// ~/.fpsgame_settings.txt (falls back to the working directory).
std::string defaultSettingsPath();

} // namespace settings
