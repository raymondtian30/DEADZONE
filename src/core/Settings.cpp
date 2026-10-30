#include "core/Settings.h"

#include <algorithm>
#include <cstdlib>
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
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        std::string key;
        double v = 0;
        if (!(ls >> key >> v)) {
            continue;
        }
        if (key == "mouse_sens") mouseSens = v;
        else if (key == "aim_sens") aimSens = v;
        else if (key == "invert_y") invertY = v != 0;
        else if (key == "master_volume") masterVolume = v;
        else if (key == "weather_volume") weatherVolume = v;
        else if (key == "flash_color") flashColor = static_cast<int>(v);
        else if (key == "flash_strength") flashStrength = v;
        else if (key == "lightning") lightning = static_cast<int>(v);
    }
    clamp();
    return true;
}

bool Settings::save(const std::string& path) const {
    if (path.empty()) {
        return false;
    }
    std::ofstream out(path, std::ios::trunc);
    if (!out) {
        return false;
    }
    out << "mouse_sens " << mouseSens << "\n"
        << "aim_sens " << aimSens << "\n"
        << "invert_y " << (invertY ? 1 : 0) << "\n"
        << "master_volume " << masterVolume << "\n"
        << "weather_volume " << weatherVolume << "\n"
        << "flash_color " << flashColor << "\n"
        << "flash_strength " << flashStrength << "\n"
        << "lightning " << lightning << "\n";
    return static_cast<bool>(out);
}

std::string defaultSettingsPath() {
    const char* home = std::getenv("HOME");
    return std::string(home ? home : ".") + "/.fpsgame_settings.txt";
}

} // namespace settings
