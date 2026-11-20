#pragma once

#include "game/Game.h"
#include "platform/Platform.h"
#include "ui/Menus.h"

namespace platform {
class GameUi {
public:
    GameUi(bool interactive, bool showHud);
    void draw(Canvas& canvas);
    bool update(InputFrame frame, const WindowSize& size);
    bool playing() const { return playing_; }
    const settings::Settings& bindings() const { return game_.settings(); }

private:
    Audio audio_;
    Game game_;
    MainMenu menu_;
    bool playing_;
    double time_ = 0;
};
} // namespace platform
