#pragma once

#include <string>
#include <vector>

#include "world/MapLayout.h"

class Canvas;

enum class MenuAction { None, Play, Quit, Resume, Restart, MainMenu, SelectionChanged };

// Start screen: pick a map (or random) and deploy. Drawn over a live view
// of the selected map. Mouse or keyboard (arrows / Enter / Esc).
class MainMenu {
public:
    MainMenu();
    MenuAction update();
    void draw(Canvas& g, double time) const;
    // -1 = random, otherwise a MapGenerator layout index.
    int layout() const { return selected_ - 1; }

private:
    struct Card {
        std::string name;
        std::vector<std::string> blurb;
        MapLayout preview;  // empty for RANDOM
    };
    int cardAt(double mx, double my) const;
    bool overButton(double mx, double my, int which) const;
    void drawCard(Canvas& g, int i, double x, double y, double time) const;

    std::vector<Card> cards_;
    int selected_ = 0;
    int hover_ = -1;
    int hoverButton_ = -1;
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
