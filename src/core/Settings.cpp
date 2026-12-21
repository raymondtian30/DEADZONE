#include "core/Settings.h"
#include "core/SaveFile.h"
#include "core/Gamepad.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <charconv>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace settings {

const char* flashColorName(int c) {
    static const char* const names[FLASH_COLOR_COUNT] = {"WHITE", "GRAY", "AMBER", "BLUE", "BLACK"};
    return names[std::max(0, std::min(c, FLASH_COLOR_COUNT - 1))];
}

const char* holdModeName(int m) {
    return m == MODE_TOGGLE ? "TOGGLE" : "HOLD";
}

const char* hudName(int h) {
    return h == HUD_CLASSIC ? "CLASSIC" : "REALISTIC";
}

const char* colorBlindName(int c) {
    static const char* const names[CB_COUNT] = {"OFF", "PROTAN", "DEUTAN", "TRITAN"};
    return names[std::max(0, std::min(c, CB_COUNT - 1))];
}

const char* smoothingName(int s) {
    static const char* const names[SMOOTH_COUNT] = {"AUTO", "HIGH", "OFF"};
    return names[std::max(0, std::min(s, SMOOTH_COUNT - 1))];
}

const char* lightningName(int l) {
    static const char* const names[LIGHTNING_COUNT] = {"FULL", "SOFT", "OFF"};
    return names[std::max(0, std::min(l, LIGHTNING_COUNT - 1))];
}

RGBA flashColorRgb(int c) {
    switch (c) {
        case FLASH_GRAY: return RGBA(120, 120, 124);
        case FLASH_AMBER: return RGBA(255, 176, 64);
        case FLASH_BLUE: return RGBA(40, 70, 150);
        case FLASH_BLACK: return RGBA(0, 0, 0);
        default: return RGBA(255, 252, 240);
    }
}

const char* actionName(int a) {
    static const char* const names[ACTION_COUNT] = {
        "MOVE FORWARD", "MOVE BACK", "MOVE LEFT", "MOVE RIGHT", "CROUCH", "SPRINT", "LEAN LEFT", "LEAN RIGHT",
        "JUMP", "OPEN DOOR / PICK UP", "KICK DOOR", "FIRE", "FIRE (ALT)", "AIM DOWN SIGHTS", "RELOAD", "EQUIP MELEE",
        "FIRE MODE", "PRIMARY WEAPON", "SECONDARY WEAPON", "HOLSTER", "UTILITY (NEXT)", "UTILITY (BACK)", "MEDKIT",
        "LASER", "FLASHLIGHT", "NIGHT VISION", "CAMERA", "BIG MAP", "LOAD MAGAZINES", "BACKPACK", "AIM (TOGGLE)", "INSPECT GUN",
        "FLIP MAGNIFIER", "CHECK AMMO", "WRIST COMPASS", "DOOR MIRROR (HOLD)", "RADIO (EXTRACTION)", "HANDS UP (SHOUT)",
        "ORBIT CAMERA (HOLD)", "NEXT WEAPON", "PREVIOUS WEAPON"};
    return names[std::max(0, std::min(a, ACTION_COUNT - 1))];
}

// Raylib codes: letters and digits are their ASCII value, 32 is space, 340 left shift. kKeyNone: unbound.
int defaultKey(int a) {
    static const int keys[ACTION_COUNT] = {
        'W', 'S', 'A', 'D', 'C', 340, 'Q', 'E',
        32, 'F', 'X', kMouseBase + 0, kKeyNone, kMouseBase + 1, 'R', '3', 'V',
        '1', '2', '0', '4', kKeyNone, '5', 'J', 'Y',
        'N', 'P', 'M', 'U', 'G', 'B', 'H',
        'I', 'T', 'K', 'Z', 'L', 'O',
        kMouseBase + 2, kWheelDown, kWheelUp};
    return keys[std::max(0, std::min(a, ACTION_COUNT - 1))];
}

int defaultKeyIn(int version, int a) {
    if (version <= 6 && a == ACT_MAGNIFIER) {
        return kMouseBase + 2;   // 7: the orbit camera took the middle button
    }
    if (version <= 5) {   // 6: 3 equips the melee weapon, 4 cycles utilities, Z is free
        if (a == ACT_MELEE) return 'Z';
        if (a == ACT_UTIL1) return '3';
        if (a == ACT_UTIL2) return '4';
    }
    if (version == 4) {   // 4 put the aim toggle on E and lean right on T; 5 moved them to B and E
        if (a == ACT_LEAN_RIGHT) return 'T';
        if (a == ACT_AIM_TOGGLE) return 'E';
    }
    return defaultKey(a);
}

Settings::Settings() {
    resetKeys();
    resetPad();
}

void Settings::resetPad() {
    for (int a = 0; a < ACTION_COUNT; ++a) padKeys[a] = pad::defaultCode(a);
}

void Settings::rebindPad(int a, int code) {
    if (a < 0 || a >= ACTION_COUNT || (code && !pad::validCode(code))) return;
    for (int& other : padKeys) {
        if (code && other == code) {
            std::swap(other, padKeys[a]);
            return;
        }
    }
    padKeys[a] = code;
}

void Settings::resetKeys() {
    for (int a = 0; a < ACTION_COUNT; a++) {
        keys[a] = defaultKey(a);
    }
}

// Actions that are held down (movement, firing, aiming...): a wheel step is never "held", so they cannot go on it.
bool heldAction(int a) {
    switch (a) {
        case ACT_FORWARD: case ACT_BACK: case ACT_LEFT: case ACT_RIGHT: case ACT_CROUCH: case ACT_SPRINT:
        case ACT_LEAN_LEFT: case ACT_LEAN_RIGHT: case ACT_FIRE: case ACT_FIRE_ALT: case ACT_AIM: case ACT_MIRROR:
        case ACT_ORBIT:
            return true;
        default:
            return false;
    }
}

static bool wheelConflict(int action, int code) {
    return (code == kWheelUp || code == kWheelDown) && heldAction(action);
}

void Settings::rebind(int a, int code) {
    if (a < 0 || a >= ACTION_COUNT) {
        return;
    }
    if (wheelConflict(a, code)) {
        return;   // (the old key stays)
    }
    if (code == kKeyNone) {
        keys[a] = kKeyNone;
        return;
    }
    // Validate the entire swap before changing any binding, including duplicate keys.
    for (int o = 0; o < ACTION_COUNT; o++) {
        if (o != a && keys[o] == code && wheelConflict(o, keys[a])) return;
    }
    for (int o = 0; o < ACTION_COUNT; o++) {
        if (o != a && keys[o] == code) {
            keys[o] = keys[a];
        }
    }
    keys[a] = code;
}

// A number read from a file as a double, made an int without the undefined behaviour of an out-of-range cast:
// NaN gives lo, anything else is clamped into lo..hi first.
int toIntClamped(double v, int lo, int hi) {
    if (std::isnan(v)) {
        return lo;
    }
    return static_cast<int>(std::max(static_cast<double>(lo), std::min(static_cast<double>(hi), v)));
}

namespace {
constexpr int kLastKeyboardCode = 348;   // raylib KEY_MENU: modifiers (Ctrl 341, Alt 342, Super 343, right-hand 345-347) and Menu can be bound
constexpr int kMouseButtonCount = 7;     // the controls screen listens for buttons 0..6

bool validBinding(int code) {
    return code == kKeyNone || (code > kKeyNone && code <= kLastKeyboardCode) ||
           (code >= kMouseBase && code < kMouseBase + kMouseButtonCount) || code == kWheelUp || code == kWheelDown;
}
}  // namespace

void Settings::clamp() {
    mouseSens = std::isnan(mouseSens) ? 1.0 : std::max(kSensMin, std::min(kSensMax, mouseSens));
    aimSens = std::isnan(aimSens) ? 1.0 : std::max(kSensMin, std::min(kSensMax, aimSens));
    displayMode = std::clamp(displayMode, 0, DISPLAY_MODE_COUNT - 1);
    windowResolution = std::clamp(windowResolution, 0, kWindowResolutionCount - 1);
    padDeadzone = std::isfinite(padDeadzone) ? std::clamp(padDeadzone, 0.0, 0.5) : bal::PAD_LOOK_DEAD;
    padMoveDeadzone = std::isfinite(padMoveDeadzone) ? std::clamp(padMoveDeadzone, 0.0, 0.5) : bal::PAD_MOVE_DEAD;
    padCurve = std::isfinite(padCurve) ? std::clamp(padCurve, 1.0, 3.0) : bal::PAD_LOOK_CURVE;
    padSens = std::isnan(padSens) ? 1.0 : std::max(kSensMin, std::min(kSensMax, padSens));
    verticalSens = std::isnan(verticalSens) ? 1.0 : std::max(kVertMin, std::min(kVertMax, verticalSens));
    masterVolume = std::max(0.0, std::min(1.0, masterVolume));
    weatherVolume = std::max(0.0, std::min(1.0, weatherVolume));
    for (double* v : {&effectsVolume, &ambienceVolume, &voiceVolume, &uiVolume, &musicVolume}) {
        *v = std::isnan(*v) ? 1.0 : std::max(0.0, std::min(1.0, *v));
    }
    hitFlinch = std::max(0.0, std::min(1.0, hitFlinch));
    cameraShake = std::max(0.0, std::min(1.0, cameraShake));
    viewBob = std::max(0.0, std::min(1.0, viewBob));
    fov = std::isnan(fov) ? kFovDefault : std::max(kFovMin, std::min(kFovMax, std::round(fov)));
    flashStrength = std::max(kFlashMin, std::min(1.0, flashStrength));
    flashColor = std::max(0, std::min(flashColor, FLASH_COLOR_COUNT - 1));
    lightning = std::max(0, std::min(lightning, LIGHTNING_COUNT - 1));
    smoothing = std::max(0, std::min(smoothing, SMOOTH_COUNT - 1));
    lens = std::max(0, std::min(lens, lens::LENS_COUNT - 1));
    hud = std::max(0, std::min(hud, HUD_COUNT - 1));
    colorblind = std::max(0, std::min(colorblind, CB_COUNT - 1));
    for (int* m : {&crouchMode, &sprintMode, &leanMode, &aimMode}) {
        *m = std::max(0, std::min(*m, MODE_COUNT - 1));
    }
    for (int a = 0; a < ACTION_COUNT; a++) {
        if (!validBinding(keys[a])) {
            keys[a] = defaultKey(a);
        }
    }
}

double Settings::channelVolume(int ch) const {
    switch (ch) {
        case audiomix::CH_EFFECTS: return effectsVolume;
        case audiomix::CH_AMBIENCE: return ambienceVolume;
        case audiomix::CH_VOICE: return voiceVolume;
        case audiomix::CH_UI: return uiVolume;
        case audiomix::CH_MUSIC: return musicVolume;
        default: return 0.0;
    }
}

int volumePreviewChannel(const Settings& before, const Settings& after) {
    for (int ch = 0; ch < audiomix::CH_COUNT; ch++) {
        if (before.channelVolume(ch) != after.channelVolume(ch)) {
            return ch;
        }
    }
    if (before.weatherVolume != after.weatherVolume) {
        return audiomix::CH_AMBIENCE;
    }
    return before.masterVolume != after.masterVolume ? audiomix::CH_UI : -1;
}

double Settings::lightningScale() const {
    return lightning == LIGHTNING_FULL ? 1.0 : lightning == LIGHTNING_SOFT ? 0.35 : 0.0;
}

bool Settings::load(const std::string& path) {
    if (path.empty()) {
        return false;
    }
    discardOldSaveTemp(path);
    std::ifstream in(path);
    if (!in) {
        return false;
    }
    int version = 1;
    bool sawVertical = false, sawPadInvert = false;
    upgraded = false;
    keysChanged = false;
    fileVersion = 0;
    bool inFile[ACTION_COUNT] = {};
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        std::string key;
        double v = 0;
        if (!(ls >> key >> v)) {
            continue;
        }
        if (key == "settings_version") {
            version = toIntClamped(v, 1, INT_MAX);
            fileVersion = v < INT_MAX ? version : 0;   // (a number no build ever wrote is damage, not a newer build)
        }
        else if (key == "mouse_sens") mouseSens = v;
        else if (key == "aim_sens") aimSens = v;
        else if (key == "pad_deadzone") padDeadzone = v;
        else if (key == "pad_move_deadzone") padMoveDeadzone = v;
        else if (key == "pad_curve") padCurve = v;
        else if (key == "pad_invert_y") { padInvertY = v != 0; sawPadInvert = true; }
        else if (key == "pad_sens") padSens = v;
        else if (key == "vertical_sens") { verticalSens = v; sawVertical = true; }
        else if (key == "mouse_smoothing") mouseSmoothing = v != 0;
        else if (key == "invert_y") invertY = v != 0;
        else if (key == "crouch_mode") crouchMode = toIntClamped(v, 0, MODE_COUNT - 1);
        else if (key == "sprint_mode") sprintMode = toIntClamped(v, 0, MODE_COUNT - 1);
        else if (key == "lean_mode") leanMode = toIntClamped(v, 0, MODE_COUNT - 1);
        else if (key == "aim_mode") aimMode = toIntClamped(v, 0, MODE_COUNT - 1);
        else if (key == "master_volume") masterVolume = v;
        else if (key == "weather_volume") weatherVolume = v;
        else if (key == "effects_volume") effectsVolume = v;
        else if (key == "ambience_volume") ambienceVolume = v;
        else if (key == "voice_volume") voiceVolume = v;
        else if (key == "ui_volume") uiVolume = v;
        else if (key == "music_volume") musicVolume = v;
        else if (key == "flash_color") flashColor = toIntClamped(v, 0, FLASH_COLOR_COUNT - 1);
        else if (key == "flash_strength") flashStrength = v;
        else if (key == "hit_flinch") hitFlinch = v;
        else if (key == "camera_shake") cameraShake = v;
        else if (key == "view_bob") viewBob = v;
        else if (key == "display_mode") displayMode = toIntClamped(v, 0, DISPLAY_MODE_COUNT - 1);
        else if (key == "window_resolution") windowResolution = toIntClamped(v, 0, kWindowResolutionCount - 1);
        else if (key == "fov") fov = v;
        else if (key == "lightning") lightning = toIntClamped(v, 0, LIGHTNING_COUNT - 1);
        else if (key == "smoothing") smoothing = toIntClamped(v, 0, SMOOTH_COUNT - 1);
        else if (key == "gore") gore = v != 0;
        else if (key == "lens") lens = toIntClamped(v, 0, lens::LENS_COUNT - 1);
        else if (key == "hud") hud = toIntClamped(v, 0, HUD_COUNT - 1);
        else if (key == "colorblind") colorblind = toIntClamped(v, 0, CB_COUNT - 1);
        else if (key.compare(0, 7, "padkey_") == 0) {
            const int a = std::atoi(key.c_str() + 7);
            if (a >= 0 && a < ACTION_COUNT && v >= 0 && v < 3 * pad::BUTTON_COUNT)
                rebindPad(a, static_cast<int>(v));
        }
        else if (key.compare(0, 4, "key_") == 0) {
            // Require a complete unsigned decimal index. An empty suffix,
            // trailing junk or overflow must never alias a real action.
            unsigned index = 0;
            const char* end = key.data() + key.size();
            const auto parsed = std::from_chars(key.data() + 4, end, index);
            if (parsed.ec != std::errc{} || parsed.ptr != end || index >= ACTION_COUNT) continue;
            const int a = static_cast<int>(index);
            // Files from before the current version used another action list: their keys are not carried over.
            if (version >= kKeysKeptSince && v >= 0) {
                keys[a] = toIntClamped(v, kKeyNone, INT_MAX);
                inFile[a] = true;
            }
        }
    }
    // Defaults changed since the file was written: a key still on its old default (one the player never touched)
    // moves to today's default, and a key the player chose is kept (#79).
    upgraded = version < kSettingsVersion;
    bool moved[ACTION_COUNT] = {};
    if (version >= kKeysKeptSince && version < kSettingsVersion) {
        for (int a = 0; a < ACTION_COUNT; a++) {
            if (inFile[a] && keys[a] == defaultKeyIn(version, a) && keys[a] != defaultKey(a)) {
                keys[a] = defaultKey(a);
                inFile[a] = false;
                moved[a] = true;
            }
        }
    }
    // An action added (or moved) since the file was written takes its default key, unless the player already gave
    // that key to something else: then it starts unbound (two actions never share a key).
    for (int a = 0; a < ACTION_COUNT; a++) {
        if (inFile[a] || keys[a] == kKeyNone) {
            continue;
        }
        for (int o = 0; o < ACTION_COUNT; o++) {
            if (o != a && inFile[o] && keys[o] == keys[a]) {
                keys[a] = kKeyNone;
                keysChanged = keysChanged || moved[a] || upgraded;
                break;
            }
        }
    }
    if (!sawPadInvert) padInvertY = invertY;
    if (!sawVertical) {
        // A file from before VERTICAL SENSITIVITY: up and down looked at 0.0045 / 0.0065 of the turn speed. Keep that
        // feel (it is 1:1 only for new players); the slider moves it to 1.0 (#69).
        verticalSens = kVertLegacy;
    }
    clamp();
    // Validation can restore a default already in use. Keep the first action
    // for each binding after migration and explicit overrides have settled.
    for (int a = 0; a < ACTION_COUNT; ++a) {
        if (keys[a] != kKeyNone && std::find(keys, keys + a, keys[a]) != keys + a) {
            keys[a] = kKeyNone;
            keysChanged = true;
        }
    }
    return true;
}

bool Settings::save(const std::string& path) const {
    if (fromNewerBuild()) {
        return false;   // a newer build's settings: read, never written over (it has keys this build would drop, #812)
    }
    // Written to a temporary file and renamed over the real one (core/SaveFile.h).
    return saveFileAtomically(path, [&](std::ostream& out) {
        out << "settings_version " << kSettingsVersion << "\n"
            << "mouse_sens " << mouseSens << "\n"
            << "aim_sens " << aimSens << "\n"
            << "vertical_sens " << verticalSens << "\n"
            << "pad_deadzone " << padDeadzone << "\n"
            << "pad_move_deadzone " << padMoveDeadzone << "\n"
            << "pad_curve " << padCurve << "\n"
            << "pad_invert_y " << padInvertY << "\n"
            << "pad_sens " << padSens << "\n"
            << "mouse_smoothing " << mouseSmoothing << "\n"
            << "invert_y " << (invertY ? 1 : 0) << "\n"
            << "crouch_mode " << crouchMode << "\n"
            << "sprint_mode " << sprintMode << "\n"
            << "lean_mode " << leanMode << "\n"
            << "aim_mode " << aimMode << "\n"
            << "master_volume " << masterVolume << "\n"
            << "weather_volume " << weatherVolume << "\n"
            << "effects_volume " << effectsVolume << "\n"
            << "ambience_volume " << ambienceVolume << "\n"
            << "voice_volume " << voiceVolume << "\n"
            << "ui_volume " << uiVolume << "\n"
            << "music_volume " << musicVolume << "\n"
            << "flash_color " << flashColor << "\n"
            << "flash_strength " << flashStrength << "\n"
            << "hit_flinch " << hitFlinch << "\n"
            << "camera_shake " << cameraShake << "\n"
            << "view_bob " << viewBob << "\n"
            << "display_mode " << displayMode << "\n"
            << "window_resolution " << windowResolution << "\n"
            << "fov " << fov << "\n"
            << "lightning " << lightning << "\n"
            << "smoothing " << smoothing << "\n"
            << "gore " << (gore ? 1 : 0) << "\n"
            << "lens " << lens << "\n"
            << "hud " << hud << "\n"
            << "colorblind " << colorblind << "\n";
        for (int a = 0; a < ACTION_COUNT; a++) {
            out << "padkey_" << a << " " << padKeys[a] << "\n";
            out << "key_" << a << " " << keys[a] << "\n";
        }
    });
}

std::string defaultSettingsPath() {
    const char* home = std::getenv("HOME");
    return std::string(home ? home : ".") + "/.fpsgame_settings.txt";
}

} // namespace settings
