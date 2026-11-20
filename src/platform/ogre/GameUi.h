#pragma once

#include "game/Game.h"
#include "platform/Platform.h"
#include "ui/Menus.h"
#include "ui/InventoryScreen.h"

namespace platform {
class GameUi {
public:
    GameUi(Audio& audio, bool interactive, bool showHud);
    void draw(Canvas& canvas);
    bool update(InputFrame frame, const WindowSize& size);
    bool playing() const { return screen_ == Screen::Playing; }
    const settings::Settings& bindings() const { return game_.settings(); }

private:
    Audio& audio_;
    Game game_;
    MainMenu menu_;
    enum class Screen { Menu, Playing, Paused, Settings, Inventory };
    Screen screen_, settingsFrom_ = Screen::Menu;
    PauseMenu pause_;
    SettingsMenu settings_;
    InventoryScreen inventory_;
    inv::Bag bag_;
    double time_ = 0;
};
} // namespace platform
