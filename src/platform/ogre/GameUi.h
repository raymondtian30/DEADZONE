#pragma once

#include "platform/GameLaunch.h"
#include "platform/Platform.h"
#include "ui/Menus.h"
#include "ui/InventoryScreen.h"

namespace platform {
class GameUi {
public:
    GameUi(Audio& audio, Game& game, const GameLaunch& launch);
    // Every way out of the Metal loop (window close, menu quit, renderer failure) ends here, before the
    // game is destroyed: points scored since the last save count as experience, as in the legacy loop.
    ~GameUi();
    GameUi(const GameUi&) = delete;
    GameUi& operator=(const GameUi&) = delete;
    void advanceCapture(const GameLaunch& launch, int frame, double dt);
    void draw(Canvas& canvas);
    bool update(InputFrame frame, const WindowSize& size);
    bool playing() const { return screen_ == Screen::Playing; }
    // The game view is on screen with its HUD (draw() calls drawHUD): the first-person items are drawn (C06a).
    bool showsGameView() const {
        return screen_ != Screen::Menu && (screen_ != Screen::Settings || settingsFrom_ == Screen::Paused);
    }
    // #1147: the world cannot change under these, except as sceneRevision() counts (FrozenScene.h).
    bool sceneFreezable() const { return screen_ == Screen::Paused || screen_ == Screen::Inventory; }
    int screenId() const { return static_cast<int>(screen_); }
    uint64_t sceneRevision() const { return sceneRevision_; }
    const settings::Settings& bindings() const { return game_.settings(); }

private:
    bool updateScreens(InputFrame frame, const WindowSize& size);
    int windowMode_ = settings::DISPLAY_WINDOWED;
    Audio& audio_;
    Game& game_;
    MainMenu menu_;
    settings::VolumePreview volumePreview_;
    Screen screen_, settingsFrom_ = Screen::Menu;
    PauseMenu pause_;
    DebriefMenu debrief_;
    void drivePadPointer(InputFrame& frame);
    float pointerX_ = 0, pointerY_ = 0;   // the controller's menu pointer (#873)
    BackdropPreview preview_;                    // a change of map waits until browsing stops (#202)
    MenuLoad pendingLoad_ = MenuLoad::None;      // built next frame, after a LOADING frame
    bool loadingShot_ = false;                   // --loading capture
    SettingsMenu settings_;
    InventoryScreen inventory_;
    inv::Bag bag_;
    double time_ = 0;
    uint64_t sceneRevision_ = 0;   // bumped when a screen changes what the world shows
};
} // namespace platform
