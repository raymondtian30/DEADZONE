#pragma once

#include <string>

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
    void reset() {
        dragging_ = false;
        notice_.clear();
    }

private:
    bool dragging_ = false;
    inv::Ref drag_;
    std::string notice_;
};
