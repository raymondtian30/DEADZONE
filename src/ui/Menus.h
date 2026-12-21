#pragma once

#include <algorithm>
#include <string>
#include <vector>

#include "core/Difficulty.h"
#include "core/Environment.h"
#include "core/Profile.h"
#include "core/Rgba.h"
#include "core/Settings.h"
#include "core/UiEase.h"
#include "core/Weapons.h"
#include "world/MapLayout.h"

class Canvas;

// The eased hover state of the menus' buttons, tabs and cards (#115). The frame loop calls frame() with the menu
// clock before drawing; afterwards takeRose() / anyHot() drive the hover and click sounds.
uiease::HoverSet& menuHover();

// "W", "SPACE", "MOUSE 2"... for a binding code from settings::Settings::keys.
std::string keyName(int code);
// The player is on a controller (#874): the last input came from it.
bool padPrompts();
// What a prompt calls `action`: its pad button while the player is on a controller, otherwise its key (keyName, or
// keyShort with `brief`). Movement on a pad is the left stick.
std::string promptName(const settings::Settings& s, int action, bool brief = false);
// A loadout stat bar compared with the equipped gun (#88): base is the bar drawn in the stat's colour (the equipped
// value when comparing), gain / loss the green / red part on top, points the shown value 0..100, delta its difference.
// ref < 0: no comparison.
struct StatCompare {
    double base, gain, loss;
    int points, delta;
};
StatCompare compareStat(double v, double ref);
// keyName, with mouse buttons as LMB / RMB / MMB: for tight hint tables (#63).
std::string keyShort(int code);
// The main menu's footer: Enter deploys only from the map and loadout tabs (#110, #561).
const char* menuFooterHint(int tab);
// HUD text over the live view (#1163): the view can be a white ceiling, so a prompt gets a nearly opaque pill
// (hudPill), and a label with no panel of its own a dark edge under its own colour (hudText).
void hudPill(Canvas& g, double x, double y, double w, double h, double r);
void hudText(Canvas& g, const std::string& s, double x, double y, RGBA colour);
// The gunsmith bar a line of EFFECT OF THE PARTS moves (#1155): a smith::Bar, or -1 when no bar shows it.
int effectBar(const std::string& label);
class Game;

enum class MenuAction {
    None, Play, Quit, Resume, Restart, MainMenu, Loadout, SelectionChanged, ProfileChanged,
    Settings, SettingsChanged, Back, NextMap, NewMap, RetryCheckpoint
};

// One frame of menu input, read from the keyboard and mouse by the menus and filled in by hand in tests.
struct MenuInput {
    bool esc = false, enter = false, left = false, right = false, up = false, down = false, click = false;
    double mx = 0, my = 0;
};

// "Are you sure?" box (#110) over a menu, for actions that throw the session away (quit, leave the mission, restart).
// CANCEL is focused when it opens; Esc cancels; Left / Right / the mouse move the focus; Enter or a click answers.
class ConfirmPrompt {
public:
    enum class Answer { Pending, Confirmed, Cancelled };
    void open(const std::string& title, const std::string& detail) {
        title_ = title;
        detail_ = detail;
        open_ = true;
        focus_ = 1;
    }
    bool isOpen() const { return open_; }
    int focus() const { return focus_; }   // 0 CONFIRM, 1 CANCEL
    const std::string& title() const { return title_; }
    Answer step(const MenuInput& in);
    void draw(Canvas& g) const;
    // Middle of button `i` (0 CONFIRM, 1 CANCEL) on screen, for hit tests.
    static void buttonCentre(int i, double& x, double& y);

private:
    std::string title_, detail_;
    bool open_ = false;
    int focus_ = 1;
};

// Start screen with two tabs: pick a map (or random), and build a loadout
// (primary, secondary, two utilities). Drawn over a live view of the
// selected map. Mouse or keyboard (Tab / arrows / Enter / Esc).
class MainMenu {
public:
    MainMenu();
    MenuAction update(Profile& profile);
    void draw(Canvas& g, double time, const Profile& profile, const Game& game) const;
    // -1 = random, otherwise a MapGenerator layout index.
    int difficultyLevel() const { return difficultySel_; }
    int layout() const { return selected_ - 1; }
    void previewMap(int layout, const env::Setting& sky);
    std::vector<std::string> briefingLines(bool freeRoam = false) const;
    const std::string& selectedMapName() const;
    const loadout::Loadout& loadout() const { return kit_; }
    // -1 fields mean random.
    env::Setting environment() const {
        return {timeSel_ >= env::TIME_COUNT ? -1 : timeSel_, weatherSel_ >= env::WEATHER_COUNT ? -1 : weatherSel_};
    }
    int tab() const { return tab_; }
    void openTab(int tab) {
        if (tab != tab_) {
            cancelHeld();   // an open gunsmith menu or question does not follow you to another tab
        }
        tab_ = tab;
    }
    // Screenshots: show the gunsmith with a gun on the bench and one rail menu open.
    void previewRailMenu(int weapon, int spot) {
        smithWeapon_ = weapon;
        railMenu_ = spot;
        railMenuX_ = 560;
        railMenuY_ = 60;
        railFirst_ = 0;
    }
    // Tests: one gunsmith frame (gun `weapon` on the bench) with the mouse at (mx, my) and the left button pressed
    // this frame / held, the handles placed where drawGunsmithTab puts them. The real mouse is not read.
    MenuAction gunsmithFrameForTest(const Game& game, Profile& profile, int weapon, double mx, double my, bool pressed,
                                    bool down, bool rightPressed = false);
    const std::string& smithNotice() const { return notice_; }
    // Quit asks first (#110): Esc or QUIT opens the prompt; a frame of input while it is open answers it. Confirm gives
    // MenuAction::Quit, anything else None. With no prompt open, `in.esc` opens it.
    void askQuit();
    MenuAction quitStep(const MenuInput& in);
    const ConfirmPrompt& quitPrompt() const { return quitPrompt_; }
    // The scrolling gun lists (0 primaries, 1 secondaries, 2 gunsmith): scroll by rows, bring a row into view, and where
    // row `idx` is drawn (false when scrolled out of view).
    void scrollGunList(int list, double rows, int count);
    static bool kitStripCoversGunList();   // the loadout tab's kit summary lies over a gun list (tests)
    void drawGunListBar(Canvas& g, int list, int count, double x) const;
    void showGunRow(int list, int idx, int count);
    void keepKitInView();   // the loadout's picked primary and secondary rows scrolled into view
    void setKitForTest(const loadout::Loadout& k) { kit_ = k; kitLoaded_ = true; }
    bool gunRowShown(int list, int idx, double& y) const;
    bool smithSpot(int spot, double& x, double& y) const;   // a dot on the gun (0 top rail .. 5 magazine), if shown
    int smithDragMount() const { return dragMount_; }   // 0 none, 1 optic, 2 laser, 3 foregrip, 4 flashlight, 5 magnifier
    int smithRailMenu() const { return railMenu_; }
    // Where the gunsmith shows a part's drag handle (1 optic .. 5 magnifier), from the last frame; false if none.
    bool smithHandle(int mount, double& x, double& y) const;
    // The open dropdown: one code per row (attachment id, 0 take off, 1000 + finish), and where row i is (its middle).
    std::vector<int> smithMenuIds() const;
    bool smithMenuEntry(size_t i, double& x, double& y) const;
    // A purchase waiting for BUY / CANCEL: the attachment (0 none) and, for a finish, which one (-1: the part itself).
    int smithConfirming() const { return confirmId_; }
    int smithConfirmSkin() const { return confirmSkin_; }
    bool smithConfirmButton(bool buy, double& x, double& y) const;

private:
    // The gunsmith's left button: the real mouse, or the test's.
    bool lmbPressed() const;
    bool lmbDown() const;
    template <class Handles>
    void takeSmithHandles(const Handles& hd, const attach::Fit& fit) const;
    bool rmbPressed() const;
    bool testMouse_ = false, testPressed_ = false, testDown_ = false, testRight_ = false;
    struct Card {
        std::string name;
        std::string blurb;   // wrapped to the card when drawn
        MapLayout preview;  // empty for RANDOM
        mutable double hoverLift = 0;  // last drawn offset, in logical pixels
    };
    int cardAt(double mx, double my) const;
    bool overButton(double mx, double my, int which) const;
    void drawCard(Canvas& g, int i, double x, double y, double time, const Profile& profile, int level, bool freeRoam) const;
    void drawMapTab(Canvas& g, double time, const Game& game, const Profile& profile, int level) const;
    void drawLoadoutTab(Canvas& g, double time, const Profile& profile, const Game& game) const;
    void drawCharacterTab(Canvas& g, double time, const Profile& profile, const Game& game) const;
    void drawGunsmithTab(Canvas& g, double time, const Profile& profile, const Game& game) const;
    MenuAction updateMapTab(double mx, double my);
    MenuAction updateLoadoutTab(double mx, double my, Profile& profile);
    bool kitLoaded_ = false;     // kit_ was taken from the profile
    int hoverPack_ = -1;         // 0..2 backpack, 10/11 mags -/+ (+2 per slot), 20+ boxes, 30+ medkit rows
    MenuAction updateCharacterTab(double mx, double my, Profile& profile);
    MenuAction updateGunsmithTab(double mx, double my, Profile& profile);
    MenuAction updateFrame(Profile& profile);   // update() without the held-part cleanup
    void randomizeLoadout(const Profile& profile);   // only what the rank has unlocked
    void lockedNotice(int kind, int id);             // "UNLOCKS AT RANK N" in the notice line

    ConfirmPrompt quitPrompt_;
    std::vector<Card> cards_;
    int selected_ = 0;
    double mapScroll_ = 0;        // horizontal scroll of the map strip, in pixels
    bool hoverBar_ = false, draggingBar_ = false;
    double barGrab_ = 0;          // where on the thumb the drag started
    int hover_ = -1;
    int hoverButton_ = -1;
    int tab_ = 0;
    mutable int drawnTab_ = -1;      // the tab the last frame showed, and when it came up (its content fades in)
    mutable double tabSince_ = -1e9;
    int hoverTab_ = -1;

    loadout::Loadout kit_;
    int hoverWeapon_ = -1;   // weapon id under the mouse
    int hoverUtil_ = -1;
    int hoverRandom_ = 0;
    int hoverMelee_ = -1;
    int hoverMedkit_ = -1;
    int timeSel_ = env::TIME_COUNT;          // last entry = random
    int difficultySel_ = difficulty::REGULAR;
    int weatherSel_ = env::WEATHER_COUNT;
    int hoverPill_ = -1;                      // 0..3 time, 10..14 weather
    int hoverCosmetic_ = -1;      // 0..5 uniform, 100+ helmet, 200+ nvg, 300+ look options
    double charYaw_ = 0, charZoom_ = 1, charPanX_ = 0, charPanY_ = 0;
    bool charTurning_ = false, charPanning_ = false;
    int charPage_ = 0;            // 0 gear (uniform, helmet, night vision), 1 look (skin, face, vest, gloves, pack)
    int hoverCharTab_ = -1;
    double listScroll_[3] = {0, 0, 0};   // pixels each gun list is scrolled down
    int shownPrimary_ = -1, shownSecondary_ = -1;   // the kit guns last scrolled into view
    int smithWeapon_ = 0;         // gunsmith: the gun on the bench
    int hoverSmithWeapon_ = -1;
    // Gunsmith rails: where the draggable handles were drawn last frame, and what is being dragged.
    // The gunsmith's view of the gun: right-drag turns it, middle-drag moves it, the wheel zooms.
    double smithYaw_ = 0, smithPitch_ = 0, smithZoom_ = 1, smithPanX_ = 0, smithPanY_ = 0;
    bool hoverViewReset_ = false;
    mutable bool hasOpticHandle_ = false, hasLaserHandle_ = false, hasGripHandle_ = false, hasLightHandle_ = false;
    mutable bool hasMagHandle_ = false;
    mutable bool laserFar_ = false, lightFar_ = false;   // the part is on the side turned away: its handle is drawn faint
    mutable double magHx_ = 0, magHy_ = 0;
    mutable double opticHx_ = 0, opticHy_ = 0, laserHx_ = 0, laserHy_ = 0, gripHx_ = 0, gripHy_ = 0, pxPerCm_ = 1;
    mutable double lightHx_ = 0, lightHy_ = 0;
    // Each part's length on screen (index 1 optic .. 4 flashlight): a press anywhere along it picks the part up.
    mutable double partAx_[6] = {}, partAy_[6] = {}, partBx_[6] = {}, partBy_[6] = {};
    double partDist(int mount, double mx, double my) const;   // pixels from the mouse to the part (1e9 when none)
    int dragMount_ = 0;           // 0 none, 1 optic, 2 laser, 3 foregrip, 4 flashlight, 5 magnifier
    double dragStartX_ = 0, dragStartY_ = 0;
    double dragStartSlide_ = 0;
    bool hoverStrip_ = false;
    // Gunsmith rail menu: click a rail on the gun and pick what goes on it.
    size_t railFirst_ = 0;       // first visible dropdown entry
    int railMenu_ = -1;           // which spot's menu is open (0..3 rails, 4 muzzle, 5 magazine), or -1
    double railMenuX_ = 0, railMenuY_ = 0;
    int hoverRailEntry_ = -1;
    int hoverSpot_ = -1;
    int hoverEffect_ = -1;         // the line of EFFECT OF THE PARTS under the pointer (#1155), -1 none
    mutable bool hasSpots_ = false;
    mutable double spotX_[6] = {0, 0, 0, 0, 0, 0}, spotY_[6] = {0, 0, 0, 0, 0, 0};
    mutable bool spotShown_[6] = {false, false, false, false, false, false};   // a spot is only there if something fits it
    std::string notice_;
    double noticeT_ = 0;
    void cancelHeld();   // shut the dropdown and any purchase question
    MenuAction fitPart(Profile& profile, int spot, int id);   // fit (buying if needed); sets notice_ when it cannot
    // A purchase question: BUY <part> FOR $X? (or a finish for a part). Nothing is paid until BUY.
    int confirmId_ = 0;           // attachment id waiting, 0 none
    int confirmSkin_ = -1;        // >= 0: buying this finish for the part in confirmSlot_
    int confirmSlot_ = -1;
    int confirmSpot_ = -1;        // the dot it was picked from (where it goes)
    int hoverConfirm_ = 0;        // 1 BUY, 2 CANCEL under the mouse
    mutable attach::Fit menuFit_;   // the bench gun's fit as the last frame saw it (the dropdown's rows come from it)
};

// In-game pause overlay (Esc).
class PauseMenu {
public:
    MenuAction update();
    // One frame of input. Restart, Loadout, Main Menu and Quit ask first (#110): they open a prompt and the action is
    // only returned once it is confirmed. While the prompt is open Esc cancels it instead of resuming.
    MenuAction step(const MenuInput& in);
    const ConfirmPrompt& prompt() const { return prompt_; }
    // `footer`: lines under the panel (the conditions and the key bindings, #127). `bindings`: what CONTROLS lists.
    void draw(Canvas& g, const std::string& mapName, const std::vector<std::string>& footer = {},
              const settings::Settings* bindings = nullptr) const;
    bool controlsOpen() const { return controls_; }   // the CONTROLS reference (#879)
    static void itemCentre(int i, double& x, double& y);   // for hit tests

private:
    int itemAt(double mx, double my) const;
    int hover_ = 0;
    bool controls_ = false;
    void drawControls(Canvas& g, const settings::Settings& s) const;
    ConfirmPrompt prompt_;
    MenuAction pending_ = MenuAction::None;
};

// "LOADING <MAP>" over whatever is on screen, drawn the frame before a level is built (#202).
void drawLoadingOverlay(Canvas& g, const std::string& mapName);

// After-action report: opens when a mission is won or the player dies (Game::debriefReady). Shows the result, the
// mission's numbers, money by source, experience and the rank bar (with what a rank up unlocked). MAIN MENU goes
// to the main menu (MainMenu), RETRY plays the map again (Restart), NEXT MAP the next layout (NextMap). Killed with a
// checkpoint to go back to (#77), it offers CHECKPOINT (RetryCheckpoint, picked by default) and RESTART as well.
// After a loss no single key leaves the run (#843): RETRY / CHECKPOINT has the focus and Esc / pad B do nothing.
class DebriefMenu {
public:
    // `instant`: the experience bar starts full and input is taken at once (a capture opening on the debrief).
    // `checkpoint`: there is a checkpoint to retry from. `lost`: the mission was not completed.
    void open(bool instant = false, bool checkpoint = false, bool lost = false) {
        checkpoint_ = checkpoint;
        lost_ = lost || checkpoint;
        hover_ = lost_ ? 1 : 0;
        pointerSeen_ = pointerMoved_ = false;
        t_ = instant ? kBarTime : 0;
    }
    MenuAction update(double dt);
    int focus() const { return hover_; }
    double barFraction() const { return std::min(1.0, t_ / kBarTime); }
    static constexpr double kBarTime = 1.6;    // seconds for the experience bar to fill
    static constexpr double kInputGrace = 0.4; // a key still held from the fight does not skip the report
    void draw(Canvas& g, const Game& game) const;
    static constexpr int kItems = 3;
    int items() const { return checkpoint_ ? kItems + 1 : kItems; }
    MenuAction actionAt(int i) const;         // what button i does; public for tests
    int itemAt(double mx, double my) const;   // button under the mouse (-1 none); public for tests

private:
    bool checkpoint_ = false;
    bool lost_ = false;
    // The pointer takes the focus only once it moves, and after a loss clicks only then: a fire click with the pointer
    // left lying on a button does nothing.
    bool pointerSeen_ = false, pointerMoved_ = false;
    double lastMx_ = 0, lastMy_ = 0;
    int hover_ = 0;
    double t_ = 0;   // seconds open: the experience bar fills over the first moments
};

// Settings screen, opened from the start menu and from the pause menu.
// Mouse (click / drag sliders) or keyboard (Up / Down pick a row, Left /
// Right change it, Esc / Enter go back). update() edits `s` in place and
// reports SettingsChanged while it moves, Back when the player leaves.
class SettingsMenu {
public:
    MenuAction update(settings::Settings& s, Profile* profile = nullptr);
    void draw(Canvas& g, const settings::Settings& s) const;
    static bool keyLayoutFits();
    static int pageCount();        // the settings come on pages picked by tabs (#98)
    static int pageOfRow(int row);
    static int rowCount();
    int page() const { return page_; }
    void openPage(int page);
    static bool rowsFit();         // every settings row and the note under them sit above the buttons (tests)   // every action's row sits inside the keybinds panel (tests)

private:
    int rowAt(double mx, double my) const;
    MenuAction updateKeys(settings::Settings& s);
    void drawKeys(Canvas& g, const settings::Settings& s) const;
    bool padPage_ = false;
    bool keysPage_ = false;  // the KEYBINDS page instead of the sliders
    int listening_ = -1;     // action waiting for its next key press
    int keyFocus_ = 0;
    bool keyFocusHot_ = false;   // the keybinds row's highlight shows: the pointer is on it, or the keyboard last moved the focus (#1157)
    int hoverButton_ = -1;   // 0 back, 1 reset, 2 keybinds, 3 + n the tab of page n
    int page_ = 0;
    int focus_ = 0;
    int drag_ = -1;          // slider being dragged
    double lastMx_ = 0, lastMy_ = 0;
};
