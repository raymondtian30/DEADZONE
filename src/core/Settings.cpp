#include "core/Settings.h"

#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace settings {

const char* flashColorName(int c) {
    static const char* const names[FLASH_COLOR_COUNT] = {"WHITE", "GRAY", "AMBER", "BLUE", "BLACK"};
    return names[std::max(0, std::min(c, FLASH_COLOR_COUNT - 1))];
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
        "JUMP", "OPEN DOOR / PICK LOCK", "KICK DOOR", "FIRE", "FIRE (ALT)", "AIM DOWN SIGHTS", "RELOAD", "MELEE",
        "FIRE MODE", "PRIMARY WEAPON", "SECONDARY WEAPON", "HOLSTER", "THROW UTILITY", "SWITCH UTILITY", "MEDKIT",
        "LASER / FLASHLIGHT", "SUPPRESSOR", "NIGHT VISION", "CAMERA", "BIG MAP", "NEW MAP", "INTIMIDATE", "LOAD MAGAZINES", "BACKPACK"};
    return names[std::max(0, std::min(a, ACTION_COUNT - 1))];
}

// Raylib codes: letters and digits are their ASCII value, 32 is space, 340 left shift.
int defaultKey(int a) {
    static const int keys[ACTION_COUNT] = {
        'W', 'S', 'A', 'D', 'C', 340, 'Q', 'E',
        'J', 'X', 'F', kMouseBase + 0, 32, kMouseBase + 1, 'R', 'Z', 'V',
        '1', '2', '0', 'Y', 'H', 'K', 'L', 'T',
        'B', '3', 'M', 'N', 'I', 'U', 'G'};
    return keys[std::max(0, std::min(a, ACTION_COUNT - 1))];
}

Settings::Settings() {
    resetKeys();
}

void Settings::resetKeys() {
    for (int a = 0; a < ACTION_COUNT; a++) {
        keys[a] = defaultKey(a);
    }
}

void Settings::rebind(int a, int code) {
    if (a < 0 || a >= ACTION_COUNT || code == kKeyNone) {
        return;
    }
    for (int o = 0; o < ACTION_COUNT; o++) {
        if (o != a && keys[o] == code) {
            keys[o] = keys[a];
        }
    }
    keys[a] = code;
}

void Settings::clamp() {
    mouseSens = std::max(kSensMin, std::min(kSensMax, mouseSens));
    aimSens = std::max(kSensMin, std::min(kSensMax, aimSens));
    masterVolume = std::max(0.0, std::min(1.0, masterVolume));
    weatherVolume = std::max(0.0, std::min(1.0, weatherVolume));
    flashStrength = std::max(kFlashMin, std::min(1.0, flashStrength));
    flashColor = std::max(0, std::min(flashColor, FLASH_COLOR_COUNT - 1));
    lightning = std::max(0, std::min(lightning, LIGHTNING_COUNT - 1));
}

double Settings::lightningScale() const {
    return lightning == LIGHTNING_FULL ? 1.0 : lightning == LIGHTNING_SOFT ? 0.35 : 0.0;
}

bool Settings::load(const std::string& path) {
    if (path.empty()) {
        return false;
    }
    std::ifstream in(path);
    if (!in) {
        return false;
    }
    int version = 1;
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        std::string key;
        double v = 0;
        if (!(ls >> key >> v)) {
            continue;
        }
        if (key == "settings_version") version = static_cast<int>(v);
        else if (key == "mouse_sens") mouseSens = v;
        else if (key == "aim_sens") aimSens = v;
        else if (key == "invert_y") invertY = v != 0;
        else if (key == "master_volume") masterVolume = v;
        else if (key == "weather_volume") weatherVolume = v;
        else if (key == "flash_color") flashColor = static_cast<int>(v);
        else if (key == "flash_strength") flashStrength = v;
        else if (key == "lightning") lightning = static_cast<int>(v);
        else if (key == "gore") gore = v != 0;
        else if (key.compare(0, 4, "key_") == 0) {
            const int a = std::atoi(key.c_str() + 4);
            if (a >= 0 && a < ACTION_COUNT && v > 0) {
                keys[a] = static_cast<int>(v);
            }
        }
    }
    if (version < 2) {
        // v2 added the backpack key (G): whatever else held G in an older file goes back to its own default.
        for (int a = 0; a < ACTION_COUNT; a++) {
            if (a != ACT_INVENTORY && keys[a] == keys[ACT_INVENTORY]) {
                keys[a] = defaultKey(a);
            }
        }
    }
    clamp();
    return true;
}

bool Settings::save(const std::string& path) const {
    if (path.empty()) {
        return false;
    }
    // Written to a temporary file and renamed over the real one, so a crash or a full disk part-way
    // through cannot leave a half-written (or empty) file behind.
    const std::string tmp = path + ".tmp";
    std::ofstream out(tmp, std::ios::trunc);
    if (!out) {
        return false;
    }
    out << "settings_version " << kSettingsVersion << "\n"
        << "mouse_sens " << mouseSens << "\n"
        << "aim_sens " << aimSens << "\n"
        << "invert_y " << (invertY ? 1 : 0) << "\n"
        << "master_volume " << masterVolume << "\n"
        << "weather_volume " << weatherVolume << "\n"
        << "flash_color " << flashColor << "\n"
        << "flash_strength " << flashStrength << "\n"
        << "lightning " << lightning << "\n"
        << "gore " << (gore ? 1 : 0) << "\n";
    for (int a = 0; a < ACTION_COUNT; a++) {
        out << "key_" << a << " " << keys[a] << "\n";
    }
    out.close();
    if (!out) {
        std::remove(tmp.c_str());
        return false;
    }
    if (std::rename(tmp.c_str(), path.c_str()) != 0) {
        std::remove(tmp.c_str());
        return false;
    }
    return true;
}

std::string defaultSettingsPath() {
    const char* home = std::getenv("HOME");
    return std::string(home ? home : ".") + "/.fpsgame_settings.txt";
}

} // namespace settings
