#pragma once

#include <string>
#include <vector>

#include "core/Profile.h"
#include "core/Weapons.h"
#include "world/MapLayout.h"

class Canvas;
class Game;

enum class MenuAction { None, Play, Quit, Resume, Restart, MainMenu, Loadout, SelectionChanged, ProfileChanged };

// Start screen with two tabs: pick a map (or random), and build a loadout
// (primary, secondary, two utilities). Drawn over a live view of the
// selected map. Mouse or keyboard (Tab / arrows / Enter / Esc).
class MainMenu {
public:
    MainMenu();
    MenuAction update(Profile& profile);
    void draw(Canvas& g, double time, const Profile& profile, const Game& game) const;
    // -1 = random, otherwise a MapGenerator layout index.
    int layout() const { return selected_ - 1; }
    const loadout::Loadout& loadout() const { return kit_; }
    void openTab(int tab) { tab_ = tab; }

private:
    struct Card {
        std::string name;
        std::vector<std::string> blurb;
        MapLayout preview;  // empty for RANDOM
    };
    int cardAt(double mx, double my) const;
    bool overButton(double mx, double my, int which) const;
    void drawCard(Canvas& g, int i, double x, double y, double time) const;
    void drawMapTab(Canvas& g, double time) const;
    void drawLoadoutTab(Canvas& g, double time) const;
    void drawCharacterTab(Canvas& g, double time, const Profile& profile, const Game& game) const;
    MenuAction updateMapTab(double mx, double my);
    MenuAction updateLoadoutTab(double mx, double my);
    MenuAction updateCharacterTab(double mx, double my, Profile& profile);
    void randomizeLoadout();

    std::vector<Card> cards_;
    int selected_ = 0;
    int hover_ = -1;
    int hoverButton_ = -1;
    int tab_ = 0;
    int hoverTab_ = -1;

    loadout::Loadout kit_;
    int hoverWeapon_ = -1;   // weapon id under the mouse
    int hoverUtil_ = -1;
    int hoverRandom_ = 0;
    int hoverCosmetic_ = -1;      // 0..5 uniform, 100+ helmet, 200+ nvg
    std::string notice_;
    double noticeT_ = 0;
};

// In-game pause overlay (Esc).
class PauseMenu {
public:
    MenuAction update();
    void draw(Canvas& g, const std::string& mapName) const;

private:
    int itemAt(double mx, double my) const;
    int hover_ = 0;
};
