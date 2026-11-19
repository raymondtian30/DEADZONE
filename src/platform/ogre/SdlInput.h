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
    WindowSize size() const override;
    InputFrame poll(const settings::Settings& bindings) override;
    bool setMouseCapture(bool capture) override;

private:
    SDL_Window* window_;
    Uint32 id_;
    std::set<int> held_;
    bool focused_;
    bool captured_ = false;
    bool discardMotion_ = false;
    float pointerX_, pointerY_;
};
} // namespace platform
