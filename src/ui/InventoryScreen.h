#pragma once

#include <string>
#include <vector>

#include "core/Inventory.h"

class Canvas;
namespace settings { struct Settings; }

// The backpack screen (G). Shows what is carried per gun (spare magazines, ammo boxes) and the medkits.
// Drag an ammo box onto a magazine to load it; drag anything off the pack (or onto the drop zone, or
// right-click it) to drop it and shed the weight. Rules live in core/Inventory.h.
class InventoryScreen {
public:
    enum class Result { None, Changed, Close };
    // Mouse in window coordinates. `closeKey`: the open/close key was pressed this frame.
    Result update(inv::Bag& bag, bool closeKey);
    // `keys`: the player's bindings, for the key hints (#63).
    void draw(Canvas& g, const inv::Bag& bag, const settings::Settings& keys) const;
    // The layout fits what is carried: each section is as tall as its rows of items, and the panel as tall as its sections.
    struct Rect {
        double x = 0, y = 0, w = 0, h = 0;
        bool has(double mx, double my) const { return mx >= x && mx < x + w && my >= y && my < y + h; }
    };
    static Rect panelRect(const inv::Bag& bag);
    // Where item `r` is drawn and picked; false when it is not shown (past the last row its section can hold).
    static bool itemRect(const inv::Bag& bag, const inv::Ref& r, Rect& out);
    // The hover tooltip: the item's name, then its details (rounds, the gun it is for, weight).
    static std::vector<std::string> tooltip(const inv::Bag& bag, const inv::Ref& r);
    // How many cartridges the magazine icon shows (out of a fixed stack), so a part-empty magazine reads at a glance.
    static int magRoundMarks(int rounds, int magSize);
    static constexpr int kMagMarks = 9;

    void reset() {
        dragging_ = false;
        notice_.clear();
    }

private:
    bool dragging_ = false;
    inv::Ref drag_;
    std::string notice_;
};
