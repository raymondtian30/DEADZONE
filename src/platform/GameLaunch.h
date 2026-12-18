#pragma once

#include "game/Game.h"

class MainMenu;

namespace platform {
enum class Screen { Menu, Playing, Paused, Settings, Inventory, Debrief };

// The main menu's backdrop level (#202). A new map is built only once browsing stops (BackdropPreview), and a build
// waits one frame so a LOADING frame is on screen while it runs (MenuLoad). Both front ends drive the same steps.
struct BackdropPreview {
    static constexpr double kSettle = 0.25;   // seconds after the last change of map before the backdrop is rebuilt
    double wait = -1;                         // < 0: nothing pending
    void mapChanged() { wait = kSettle; }
    bool pending() const { return wait >= 0; }
    void cancel() { wait = -1; }
    // True on the frame the wait runs out.
    bool due(double dt) {
        if (wait < 0) return false;
        wait -= dt;
        if (wait > 0) return false;
        wait = -1;
        return true;
    }
};
enum class MenuLoad { None, Backdrop, Relight, Play };

// The game is not updated on these screens, so its picture can be drawn once and kept (#207): pause, backpack, the
// debrief, and settings opened from the pause menu (not from the main menu, which shows the live backdrop).
inline bool worldStandsStill(Screen s, Screen settingsFrom) {
    return s == Screen::Paused || s == Screen::Inventory || s == Screen::Debrief
        || (s == Screen::Settings && settingsFrom == Screen::Paused);
}
// Music (#174, #558): the menu theme on the start menu and the debrief, the mission score in play, held down under the
// pause menu, the backpack and settings opened from pause. Both front ends ask for the layers through this.
inline music::Mode musicModeFor(Screen s, Screen settingsFrom) {
    if (s == Screen::Playing) return music::MODE_PLAY;
    const bool overMission = s == Screen::Paused || s == Screen::Inventory
        || (s == Screen::Settings && settingsFrom == Screen::Paused);
    return overMission ? music::MODE_PAUSED : music::MODE_MENU;
}
// Play pauses when the window loses focus or is minimised (#83): alt-tab opens the pause menu and frees the cursor, and
// the game waits there until RESUME, so the player does not come back to a fight that went on without them.
inline bool pausesForFocus(Screen s, bool focused, bool minimized) {
    return s == Screen::Playing && (!focused || minimized);
}
// Settings that change the game's picture (and so need it drawn again behind the menu).
inline bool settingsChangePicture(const settings::Settings& a, const settings::Settings& b) {
    return a.lens != b.lens || a.hud != b.hud || a.colorblind != b.colorblind || a.gore != b.gore || a.flashColor != b.flashColor
        || a.flashStrength != b.flashStrength || a.lightning != b.lightning;
}

// What the main menu asks of the game, the same in both front ends. Each build that takes time is left in `pending`
// so the front end draws a LOADING frame first and runs it next frame (runMenuLoad).
// A map or sky picked on the map tab: a new map waits for browsing to stop; the same map with a new sky is relit.
void menuSelectionChanged(Game& game, int layout, const env::Setting& sky, const loadout::Loadout& kit,
                          BackdropPreview& preview, MenuLoad& pending);
// PLAY: true when the level on screen is played at once; otherwise a Play load is pending.
bool menuPlay(Game& game, int layout, const env::Setting& sky, const loadout::Loadout& kit, BackdropPreview& preview,
              MenuLoad& pending);
// Runs the pending build. True when it was PLAY (the front end goes to the game).
bool runMenuLoad(Game& game, int layout, const env::Setting& sky, const loadout::Loadout& kit, MenuLoad& pending);

// Shared by the native renderers and the web entry point. Scripted runs
// leave the profile and settings paths empty.
struct GameLaunch {
    const char* screenshotPath = nullptr;
    bool fixedStep = false;
    int shadowSplits = 3;   // Metal build: sun shadow splits (0 off, 1 focused, 2-4 PSSM); legacy ignores it (W09)
    int screenshotFrames = 120;
    GameOptions options;
    bool perf = false;
    bool parse(int argc, const char* const* argv);
    Screen initialScreen() const;
    void prepare(Game& game, MainMenu& menu, inv::Bag& bag) const;
    void frameInput(Game& game, int frame) const;
    bool loadingCapture() const { return loadingShot; }   // --loading: draw the LOADING frame over the menu

private:
    double yaw = 0;
    bool hasYaw = false;
    double pitchShot = 0;
    bool hasPitch = false;
    bool crouchShot = false;
    bool flashlightShot = false;   // --flashlight
    bool sprintShot = false;
    double airShot = -1;
    bool blastShot = false;
    bool killShot = false;
    double hurtShot = 0;   // --hurt D: take D damage at the start (F05b)
    bool flashbangShot = false;   // --flashbang: a flashbang goes off ahead at the start (F05d)
    bool heliShot = false;
    bool frameEnemy = false;
    bool surrenderShot = false;   // --surrender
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
    bool compassShot = false, gpsShot = false;   // --compass / --gps: the wrist compass or GPS held up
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
    bool classicHudShot = false;   // --classic-hud: the CLASSIC HUD in a screenshot (not saved)
    int tabShot = 0;
    int timeShot = -2, weatherShot = -2;
    int weaponShot = 0;
    bool fitSuppressor = false;
    bool unlockAll = false;   // --unlock-all: every rank lock open for this session (never saved)
    bool lockedShot = false;  // --locked: rank locks on in a screenshot run
    int debriefShot = -1;     // --debrief / --debrief-dead: open on the debrief, won (1) or dead (0)
    bool loadingShot = false;
    bool pauseShot = false;   // --pause: open on the pause menu over the game
};
} // namespace platform
