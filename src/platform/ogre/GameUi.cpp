#include "GameUi.h"
#include "ui/MenuInput.h"

namespace platform {
namespace {
GameOptions options(bool interactive) {
    GameOptions result;
    if (interactive) {
        result.profilePath = defaultProfilePath();
        result.settingsPath = settings::defaultSettingsPath();
    } else {
        result.seed = 1;
        result.layout = 0;
    }
    return result;
}
}

GameUi::GameUi(Audio& audio, bool interactive, bool showHud)
    : audio_(audio), game_(audio_, "assets", options(interactive)), screen_(showHud ? Screen::Playing : Screen::Menu) {
    if (showHud) {
        auto settings = game_.settings();
        settings.hud = settings::HUD_CLASSIC;
        game_.setSettings(settings);
        for (int i = 0; i < 120; ++i) game_.updateGame(1.0 / 60);
    }
}

void GameUi::draw(Canvas& canvas) {
    if (screen_ == Screen::Menu) menu_.draw(canvas, time_, game_.profile(), game_);
    else {
        if (screen_ != Screen::Settings || settingsFrom_ == Screen::Paused) game_.drawHUD(canvas);
        if (screen_ == Screen::Paused) pause_.draw(canvas, game_.currentMapName());
        if (screen_ == Screen::Inventory) inventory_.draw(canvas, bag_);
        if (screen_ == Screen::Settings) settings_.draw(canvas, game_.settings());
    }
}

bool GameUi::update(InputFrame frame, const WindowSize& size) {
    if (!frame.focused || size.logicalWidth <= 0 || size.logicalHeight <= 0) return true;
    const float sx = float(cfg::WIDTH) / size.logicalWidth;
    const float sy = float(cfg::HEIGHT) / size.logicalHeight;
    frame.pointerX *= sx;
    frame.pointerY *= sy;
    frame.pointerDx *= sx;
    frame.pointerDy *= sy;
    time_ += frame.dt;
    menuInput::setFrame(frame);
    audio_.update();
    const bool backpack = frame.pressed[settings::ACT_INVENTORY];
    MenuAction action = MenuAction::None;
    switch (screen_) {
    case Screen::Menu:
        action = menu_.update(game_.profile());
        break;
    case Screen::Playing:
        if (frame.escapePressed) screen_ = Screen::Paused;
        else if (backpack) {
            bag_ = game_.backpackBag();
            inventory_.reset();
            screen_ = Screen::Inventory;
        } else {
            if (frame.pressed[settings::ACT_FIRE]) game_.pressTrigger();
            if (frame.released[settings::ACT_FIRE]) game_.releaseTrigger();
            if (frame.pressed[settings::ACT_RELOAD]) game_.startReload();
            game_.setInput(frame.held);
            game_.addMouseLook(frame.lookX, frame.lookY);
            game_.updateGame(std::min(.05f, frame.dt));
        }
        return true;
    case Screen::Inventory: {
        auto result = inventory_.update(bag_, backpack);
        if (result != InventoryScreen::Result::None) game_.setBackpackBag(bag_);
        if (result == InventoryScreen::Result::Close) screen_ = Screen::Playing;
        return true;
    }
    case Screen::Paused:
        action = pause_.update();
        break;
    case Screen::Settings: {
        auto edited = game_.settings();
        action = settings_.update(edited);
        if (action == MenuAction::SettingsChanged) {
            game_.setSettings(edited);
            if (!menuInput::IsMouseButtonDown(menuInput::MOUSE_BUTTON_LEFT)) game_.saveSettings();
        } else if (action == MenuAction::Back) {
            game_.saveSettings();
            screen_ = settingsFrom_;
        }
        return true;
    }
    }
    if (action == MenuAction::Settings) {
        settingsFrom_ = screen_;
        screen_ = Screen::Settings;
    }
    if (action == MenuAction::Resume) screen_ = Screen::Playing;
    if (action == MenuAction::Restart) {
        game_.saveProfile();
        game_.regenerateMap();
        screen_ = Screen::Playing;
    }
    if (action == MenuAction::MainMenu || action == MenuAction::Loadout) {
        if (action == MenuAction::MainMenu) {
            game_.saveProfile();
            game_.newLevel(menu_.layout());
        }
        menu_.openTab(action == MenuAction::Loadout ? 1 : 0);
        screen_ = Screen::Menu;
    }
    if (action == MenuAction::Play || action == MenuAction::SelectionChanged) {
        game_.setLoadout(menu_.loadout());
        game_.setEnvChoice(menu_.environment());
        game_.newLevel(menu_.layout());
        if (action == MenuAction::Play) screen_ = Screen::Playing;
    }
    if (action == MenuAction::ProfileChanged) game_.saveProfile();
    return action != MenuAction::Quit;
}
} // namespace platform
