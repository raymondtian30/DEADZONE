#pragma once

#include <string>

#include "core/Rgba.h"

// Player preferences: controls, audio and comfort options. Stored as a tiny
// text file next to (but separate from) the profile, so wiping progress does
// not reset the player's mouse sensitivity.
namespace settings {

// What the screen turns into when a flashbang goes off in your face.
enum FlashColor { FLASH_WHITE = 0, FLASH_GRAY, FLASH_AMBER, FLASH_BLUE, FLASH_BLACK, FLASH_COLOR_COUNT };

// How strongly lightning lights the scene (and flickers the screen).
enum Lightning { LIGHTNING_FULL = 0, LIGHTNING_SOFT, LIGHTNING_OFF, LIGHTNING_COUNT };

const char* flashColorName(int c);
const char* lightningName(int l);
RGBA flashColorRgb(int c);

struct Settings {
    double mouseSens = 1.0;     // multiplier on the base look speed
    double aimSens = 1.0;       // extra multiplier while aiming down sights
    bool invertY = false;
    double masterVolume = 1.0;  // everything
    double weatherVolume = 1.0; // rain and thunder
    int flashColor = FLASH_WHITE;
    double flashStrength = 1.0; // 0.1..1: peak opacity of the flashbang screen
    int lightning = LIGHTNING_FULL;

    static constexpr double kSensMin = 0.2, kSensMax = 3.0;
    static constexpr double kFlashMin = 0.1;

    // Pulls every field back into its valid range (after loading or editing).
    void clamp();
    // Scale applied to the lightning's visual flash: 1, 0.35 or 0.
    double lightningScale() const;

    // Empty path = no persistence (tests, screenshots).
    bool load(const std::string& path);
    bool save(const std::string& path) const;
};

// ~/.fpsgame_settings.txt (falls back to the working directory).
std::string defaultSettingsPath();

} // namespace settings
