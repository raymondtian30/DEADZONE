#include "GameUi.h"
#include "gfx/Canvas.h"
#include "core/Config.h"
#include <algorithm>
#include <cmath>
#include "game/ActionKeys.h"
#include "core/WheelSteps.h"
#include "core/PerfStats.h"
#include "ui/MenuInput.h"
#include "world/MapGenerator.h"

namespace platform {
GameUi::GameUi(Audio& audio, Game& game, const GameLaunch& launch)
    : audio_(audio), game_(game), screen_(launch.initialScreen()) {
    launch.prepare(game_, menu_, bag_);
    loadingShot_ = launch.loadingCapture();
    if (screen_ == Screen::Debrief) debrief_.open(true, false, !game_.debrief().won);   // a capture of the report: the bar already full
}

GameUi::~GameUi() {
    try {
        game_.saveProfile();
    } catch (...) {
        // A destructor must not throw; a failed save leaves the previous profile file in place.
    }
}

void GameUi::advanceCapture(const GameLaunch& launch, int frame, double dt) {
    time_ += dt;
    if (playing()) {
        launch.frameInput(game_, frame);
        PERF_SCOPE("updateGame");
        game_.updateGame(dt);
    }
}

void GameUi::draw(Canvas& canvas) {
    if (screen_ == Screen::Menu) {
        menu_.draw(canvas, time_, game_.profile(), game_);
        if (pendingLoad_ != MenuLoad::None || loadingShot_) drawLoadingOverlay(canvas, menu_.selectedMapName());
    } else {
        if (screen_ != Screen::Settings || settingsFrom_ == Screen::Paused) game_.drawHUD(canvas, true);
        // The pause menu's footer: the conditions and the key bindings, as in the legacy loop (#127).
        if (screen_ == Screen::Paused) pause_.draw(canvas, game_.currentMapName(), {game_.conditionsText(), game_.keyHintText()}, &game_.settings());
        if (screen_ == Screen::Debrief) debrief_.draw(canvas, game_);
        if (screen_ == Screen::Inventory) inventory_.draw(canvas, bag_, game_.settings());
        if (screen_ == Screen::Settings) settings_.draw(canvas, game_.settings());
    }
    if (menuInput::padPointer && (screen_ == Screen::Menu || screen_ == Screen::Inventory)) {
        canvas.setColor(RGBA(0, 0, 0, 200));
        canvas.fillOval(pointerX_ - 9, pointerY_ - 9, 18, 18);
        canvas.setColor(RGBA(255, 196, 60));
        canvas.fillOval(pointerX_ - 6, pointerY_ - 6, 12, 12);
    }
}

// The loadout, character and gunsmith tabs and the backpack are built for a mouse (#873): on a controller the left
// stick moves the pointer, A / X / Y are its left / right / middle buttons and the right stick is the wheel.
void GameUi::drivePadPointer(InputFrame& frame) {
    const pad::Reader& r = pad::reader();
    menuInput::padPointer = r.connected() && r.lastInputWasGamepad() && pendingLoad_ == MenuLoad::None &&
                            ((screen_ == Screen::Menu && menu_.tab() > 0) || screen_ == Screen::Inventory);
    if (!menuInput::padPointer) {
        pointerX_ = frame.pointerX;
        pointerY_ = frame.pointerY;
        return;
    }
    const pad::Vec2 stick = r.move();
    const float speed = 900.f * static_cast<float>(std::hypot(stick.x, stick.y)) * frame.dt;
    const float x = std::clamp(pointerX_ + static_cast<float>(stick.x) * speed, 0.f, float(cfg::WIDTH - 1));
    const float y = std::clamp(pointerY_ + static_cast<float>(stick.y) * speed, 0.f, float(cfg::HEIGHT - 1));
    frame.pointerDx = x - pointerX_;
    frame.pointerDy = y - pointerY_;
    frame.pointerX = pointerX_ = x;
    frame.pointerY = pointerY_ = y;
    frame.wheel -= static_cast<float>(r.look().y) * 12.f * frame.dt;
    const std::pair<pad::Button, int> buttons[] = {{pad::FACE_A, menuInput::MOUSE_BUTTON_LEFT},
                                                   {pad::FACE_X, menuInput::MOUSE_BUTTON_RIGHT},
                                                   {pad::FACE_Y, menuInput::MOUSE_BUTTON_MIDDLE}};
    for (const auto& [button, mouse] : buttons) {
        const int code = settings::kMouseBase + mouse;
        if (r.pressed(button)) frame.pressedCodes.push_back(code);
        if (r.down(button)) frame.down.insert(code);
        if (r.released(button)) frame.releasedCodes.insert(code);
    }
}

bool GameUi::update(InputFrame frame, const WindowSize& size) {
    const bool keepGoing = updateScreens(frame, size);
    game_.applyMusic(musicModeFor(screen_, settingsFrom_));   // (captures run advanceCapture, not this: they stay silent)
    game_.flushProfile();   // what this frame's screens changed, written once (#510)
    return keepGoing;
}

bool GameUi::updateScreens(InputFrame frame, const WindowSize& size) {
    // Keep voices reaped and the synthesized rain rescheduled while the window is in the background.
    if (!playing()) game_.flushProfile();  // no simulation tick on menu screens
    audio_.update();
    if (!frame.focused) {
        // Focus loss reports every held action as released: finish a held utility throw and drop held input.
        if (playing()) {
            if (frame.released[settings::ACT_FIRE]) game_.releaseTrigger();
            game_.setInput({});
            screen_ = Screen::Paused;   // wait on the pause menu until RESUME (#83)
        }
        return true;
    }
    if (size.logicalWidth <= 0 || size.logicalHeight <= 0) return true;
    if ((frame.down.count(menuInput::KEY_LEFT_ALT) || frame.down.count(menuInput::KEY_RIGHT_ALT)) &&
        std::find(frame.pressedCodes.begin(), frame.pressedCodes.end(), menuInput::KEY_ENTER) != frame.pressedCodes.end()) {
        auto prefs = game_.settings();
        if (prefs.displayMode == settings::DISPLAY_FULLSCREEN) {
            prefs.displayMode = windowMode_;
        } else {
            windowMode_ = prefs.displayMode;
            prefs.displayMode = settings::DISPLAY_FULLSCREEN;
        }
        game_.setSettings(prefs);
        ++sceneRevision_;
        game_.saveSettings();
        return true;  // consume Enter before deployment or a menu selection
    }
    const float sx = float(cfg::WIDTH) / size.logicalWidth;
    const float sy = float(cfg::HEIGHT) / size.logicalHeight;
    frame.pointerX *= sx;
    frame.pointerY *= sy;
    frame.pointerDx *= sx;
    frame.pointerDy *= sy;
    time_ += frame.dt;
    drivePadPointer(frame);
    menuInput::setFrame(frame);
    if (screen_ == Screen::Playing || screen_ == Screen::Inventory) {
        // The wheel: a scope's power while aiming a variable scope, otherwise a bindable press (#114). Resolved before
        // the backpack test, so a wheel-bound backpack opens and closes like a key (#559).
        static WheelSteps wheel;   // (one game UI at a time)
        const int step = wheel.step(frame.wheel, frame.dt);
        if (step != 0 && screen_ == Screen::Playing && game_.wheelZoomsNow()) {
            game_.adjustScopeZoom(step);
        } else if (step != 0) {
            const int code = step > 0 ? settings::kWheelUp : settings::kWheelDown;
            for (int a = 0; a < settings::ACTION_COUNT; ++a) {
                if (game_.settings().keys[a] == code) frame.pressed[a] = true;
            }
        }
    }
    const bool backpack = frame.pressed[settings::ACT_INVENTORY];
    MenuAction action = MenuAction::None;
    switch (screen_) {
    case Screen::Menu:
        if (pendingLoad_ != MenuLoad::None) {
            // The LOADING frame is on screen: build now.
            if (runMenuLoad(game_, menu_.layout(), menu_.environment(), menu_.loadout(), pendingLoad_)) screen_ = Screen::Playing;
            return true;
        }
        action = menu_.update(game_.profile());
        break;
    case Screen::Playing:
        if (frame.escapePressed) screen_ = Screen::Paused;
        else if (backpack) {
            bag_ = game_.backpackBag();
            inventory_.reset();
            screen_ = Screen::Inventory;
        } else {
            game_.setInput(frame.held);
            handleActionKeys(game_, [&](settings::Action a) { return frame.pressed[a]; },
                             frame.released[settings::ACT_FIRE]);
            {
                // Third person: the orbit binding (or aim with empty hands) drags the camera round, as in the legacy
                // loop, instead of turning the player (#557).
                const auto& keys = game_.settings().keys;
                const bool orbit = game_.orbitAllowed()
                    && (pad::reader().actionDown(settings::ACT_ORBIT)
                        || frame.down.count(keys[settings::ACT_ORBIT]) > 0
                        || (game_.unarmed() && (frame.held.aimHeld || frame.down.count(keys[settings::ACT_AIM]) > 0)));
                if (orbit) {
                    game_.addOrbit(frame.lookX, frame.lookY);
                } else {
                    game_.addMouseLook(frame.lookX, frame.lookY);
                }
            }
            game_.advance(frame.dt);   // sub-stepped: a low frame rate keeps real time (#198)
            if (game_.debriefReady()) {
                game_.requestProfileSave();
                debrief_.open(false, game_.canRetryCheckpoint(), !game_.debrief().won);   // (#556, #843)
                screen_ = Screen::Debrief;
            }
        }
        return true;
    case Screen::Debrief: {
        const MenuAction a = debrief_.update(frame.dt);
        if (a == MenuAction::MainMenu) {
            game_.requestProfileSave();
            pendingLoad_ = MenuLoad::Backdrop;   // built behind a LOADING frame
            menu_.openTab(0);
            screen_ = Screen::Menu;
        } else if (a == MenuAction::RetryCheckpoint && game_.retryFromCheckpoint()) {
            game_.saveProfile();   // (the K.I.A. payout taken back: the mission goes on)
            screen_ = Screen::Playing;
        } else if (a == MenuAction::Restart || a == MenuAction::NextMap) {
            game_.requestProfileSave();
            const int n = MapGenerator::kLayoutCount;
            if (a == MenuAction::Restart) {
                game_.restartMap();   // RETRY: the same map again (#76)
            } else {
                game_.replayLayout((game_.playedLayout() + 1) % n);
            }
            screen_ = Screen::Playing;
        }
        return true;
    }
    case Screen::Inventory: {
        auto result = inventory_.update(bag_, backpack);
        if (result != InventoryScreen::Result::None) {
            game_.setBackpackBag(bag_);
            ++sceneRevision_;   // the gear in hand may have changed
        }
        if (result == InventoryScreen::Result::Close) screen_ = Screen::Playing;
        return true;
    }
    case Screen::Paused:
        action = pause_.update();
        break;
    case Screen::Settings: {
        auto edited = game_.settings();
        action = settings_.update(edited, &game_.profile());
        if (action == MenuAction::ProfileChanged) {
            game_.requestProfileSave();
        } else if (action == MenuAction::SettingsChanged) {
            const bool display = game_.settings().displayMode != edited.displayMode ||
                                 game_.settings().windowResolution != edited.windowResolution;
            volumePreview_.observe(game_.settings(), edited);
            game_.setSettings(edited);
            ++sceneRevision_;
            if (display || !menuInput::IsMouseButtonDown(menuInput::MOUSE_BUTTON_LEFT)) game_.saveSettings();
        } else if (action == MenuAction::Back) {
            game_.saveSettings();
            screen_ = settingsFrom_;
            volumePreview_ = {};
        }
        if (volumePreview_.channel >= 0 && !menuInput::IsMouseButtonDown(menuInput::MOUSE_BUTTON_LEFT)) {
            game_.previewChannel(volumePreview_);
            volumePreview_ = {};
        }
        return true;
    }
    }
    if (action == MenuAction::Settings) {
        settingsFrom_ = screen_;
        screen_ = Screen::Settings;
    }
    if (action == MenuAction::Resume) screen_ = Screen::Playing;
    if (action == MenuAction::Restart || action == MenuAction::NewMap) {
        game_.requestProfileSave();
        if (action == MenuAction::Restart) {
            game_.restartMap();
        } else {
            game_.regenerateMap();
        }
        screen_ = Screen::Playing;
    }
    if (action == MenuAction::MainMenu || action == MenuAction::Loadout) {
        if (action == MenuAction::MainMenu) {
            game_.requestProfileSave();
            pendingLoad_ = MenuLoad::Backdrop;   // built behind a LOADING frame
        }
        menu_.openTab(action == MenuAction::Loadout ? 1 : 0);
        screen_ = Screen::Menu;
    }
    if (action == MenuAction::SelectionChanged) {
        menuSelectionChanged(game_, menu_.layout(), menu_.environment(), menu_.loadout(), preview_, pendingLoad_);
    }
    if (action == MenuAction::Play) {
        game_.setDifficulty(menu_.difficultyLevel());
        if (menuPlay(game_, menu_.layout(), menu_.environment(), menu_.loadout(), preview_, pendingLoad_)) {
            screen_ = Screen::Playing;
        }
    }
    // (After the actions: a PLAY on the frame the wait runs out has already cancelled it.)
    if (screen_ == Screen::Menu && preview_.due(frame.dt) && pendingLoad_ == MenuLoad::None) pendingLoad_ = MenuLoad::Backdrop;
    if (action == MenuAction::ProfileChanged) game_.requestProfileSave();
    return action != MenuAction::Quit;
}
} // namespace platform
