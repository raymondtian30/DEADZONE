#pragma once

#include "platform/Platform.h"
#include <SDL2/SDL.h>
#include <set>

namespace platform {

// Borrows the SDL parent. SDL events and cursor capture belong to the main thread.
class SdlInput final : public WindowInput {
public:
    explicit SdlInput(SDL_Window* window);
    ~SdlInput() override;
    bool applyDisplay(const settings::Settings& prefs);
    WindowSize size() const override;
    InputFrame poll(const settings::Settings& bindings) override;
    bool setMouseCapture(bool capture) override;

private:
    SDL_Window* window_;
    Uint32 id_;
    std::set<int> held_;
    SDL_GameController* controller_ = nullptr;
    SDL_JoystickID controllerId_ = -1;
    std::set<int> padHeld_;
    Sint16 moveX_ = 0, moveY_ = 0;
    Sint16 stickX_ = 0, stickY_ = 0;
    Uint64 lastPoll_ = 0;
    void openController();
    bool focused_;
    bool captured_ = false;
    bool discardMotion_ = false;
    float pointerX_, pointerY_;
};
} // namespace platform
