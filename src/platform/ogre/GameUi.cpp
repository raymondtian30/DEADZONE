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

GameUi::GameUi(bool interactive, bool showHud)
    : game_(audio_, "assets", options(interactive)), playing_(showHud) {
    if (showHud) {
        auto settings = game_.settings();
        settings.hud = settings::HUD_CLASSIC;
        game_.setSettings(settings);
        for (int i = 0; i < 120; ++i) game_.updateGame(1.0 / 60);
    }
}

void GameUi::draw(Canvas& canvas) {
    if (playing_) game_.drawHUD(canvas);
    else menu_.draw(canvas, time_, game_.profile(), game_);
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
    if (playing_) {
        if (frame.escapePressed) playing_ = false;
        else {
            game_.setInput(frame.held);
            game_.addMouseLook(frame.lookX, frame.lookY);
            game_.updateGame(std::min(.05f, frame.dt));
        }
        return true;
    }
    const auto action = menu_.update(game_.profile());
    if (action == MenuAction::Play || action == MenuAction::SelectionChanged) {
        game_.setLoadout(menu_.loadout());
        game_.setEnvChoice(menu_.environment());
        game_.newLevel(menu_.layout());
        playing_ = action == MenuAction::Play;
    }
    if (action == MenuAction::ProfileChanged) game_.saveProfile();
    return action != MenuAction::Quit;
}
} // namespace platform
