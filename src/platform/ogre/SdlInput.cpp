#include "SdlInput.h"
#include "core/HeldInput.h"

namespace platform {
namespace {
int keyCode(SDL_Keycode key) {
    if (key >= SDLK_a && key <= SDLK_z) return 'A' + int(key - SDLK_a);
    if (key >= 32 && key <= 126) return int(key);
    switch (key) {
    case SDLK_LSHIFT: return 340;
    case SDLK_RSHIFT: return 344;
    default: return settings::kKeyNone;
    }
}

int buttonCode(Uint8 button) {
    switch (button) {
    case SDL_BUTTON_LEFT: return settings::kMouseBase;
    case SDL_BUTTON_RIGHT: return settings::kMouseBase + 1;
    case SDL_BUTTON_MIDDLE: return settings::kMouseBase + 2;
    case SDL_BUTTON_X1: return settings::kMouseBase + 3;
    case SDL_BUTTON_X2: return settings::kMouseBase + 4;
    default: return settings::kKeyNone;
    }
}
} // namespace

SdlInput::SdlInput(SDL_Window* window)
    : window_(window), id_(SDL_GetWindowID(window)),
      focused_((SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) != 0) {
    int x, y;
    SDL_GetMouseState(&x, &y);
    pointerX_ = x;
    pointerY_ = y;
}

SdlInput::~SdlInput() { setMouseCapture(false); }

WindowSize SdlInput::size() const {
    WindowSize result{};
    SDL_GetWindowSize(window_, &result.logicalWidth, &result.logicalHeight);
    SDL_GetWindowSizeInPixels(window_, &result.drawableWidth, &result.drawableHeight);
    return result;
}

bool SdlInput::setMouseCapture(bool capture) {
    if (capture && !focused_) return false;
    if (captured_ == capture) return true;
    if (SDL_SetRelativeMouseMode(capture ? SDL_TRUE : SDL_FALSE) < 0) return false;
    captured_ = capture;
    discardMotion_ = capture;
    return true;
}

InputFrame SdlInput::poll(const settings::Settings& bindings) {
    InputFrame frame;
    auto down = [&](int code) {
        return held_.count(code) || (code == 340 && held_.count(344));
    };
    std::array<bool, settings::ACTION_COUNT> active{};
    for (int a = 0; a < settings::ACTION_COUNT; ++a) active[a] = down(bindings.keys[a]);
    auto change = [&](int code, bool held) {
        if (code == settings::kKeyNone) return;
        if (held) held_.insert(code);
        else held_.erase(code);
        for (int a = 0; a < settings::ACTION_COUNT; ++a) {
            const bool now = down(bindings.keys[a]);
            frame.pressed[a] |= now && !active[a];
            frame.released[a] |= !now && active[a];
            active[a] = now;
        }
    };

    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_QUIT) frame.closeRequested = true;
        if (event.type == SDL_WINDOWEVENT && event.window.windowID == id_) {
            switch (event.window.event) {
            case SDL_WINDOWEVENT_CLOSE: frame.closeRequested = true; break;
            case SDL_WINDOWEVENT_FOCUS_GAINED: focused_ = true; break;
            case SDL_WINDOWEVENT_FOCUS_LOST:
                focused_ = false;
                setMouseCapture(false);
                for (int a = 0; a < settings::ACTION_COUNT; ++a)
                    frame.released[a] |= down(bindings.keys[a]);
                active.fill(false);
                held_.clear();
                frame.pressed.fill(false);
                frame.escapePressed = false;
                frame.lookX = frame.lookY = frame.wheel = 0;
                break;
            }
        }
        if (!focused_) continue;
        switch (event.type) {
        case SDL_KEYDOWN:
        case SDL_KEYUP:
            if (event.key.windowID != id_ || event.key.repeat) break;
            if (event.key.keysym.sym == SDLK_ESCAPE && event.type == SDL_KEYDOWN) frame.escapePressed = true;
            change(keyCode(event.key.keysym.sym), event.type == SDL_KEYDOWN);
            break;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
            if (event.button.windowID != id_) break;
            pointerX_ = event.button.x;
            pointerY_ = event.button.y;
            change(buttonCode(event.button.button), event.type == SDL_MOUSEBUTTONDOWN);
            break;
        case SDL_MOUSEMOTION:
            if (event.motion.windowID != id_) break;
            pointerX_ = event.motion.x;
            pointerY_ = event.motion.y;
            if (captured_ && !discardMotion_) {
                frame.lookX += event.motion.xrel;
                frame.lookY += event.motion.yrel;
            }
            discardMotion_ = false;
            break;
        case SDL_MOUSEWHEEL:
            if (event.wheel.windowID == id_)
                frame.wheel += event.wheel.preciseY * (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1);
            break;
        }
    }
    frame.held = heldInput(bindings, down);
    frame.focused = focused_;
    frame.pointerX = pointerX_;
    frame.pointerY = pointerY_;
    return frame;
}
} // namespace platform
