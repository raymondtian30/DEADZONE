#include "SdlInput.h"
#include "core/Balance.h"
#include "core/Gamepad.h"
#include "core/HeldInput.h"

#include <algorithm>
#include <cmath>

namespace platform {
bool SdlInput::applyDisplay(const settings::Settings& prefs) {
    if (prefs.displayMode != settings::DISPLAY_WINDOWED) {
        const Uint32 flags = prefs.displayMode == settings::DISPLAY_BORDERLESS
                                 ? SDL_WINDOW_FULLSCREEN_DESKTOP : SDL_WINDOW_FULLSCREEN;
        return SDL_SetWindowFullscreen(window_, flags) == 0;
    }
    const int screen = SDL_GetWindowDisplayIndex(window_);
    SDL_Rect bounds{};
    if (screen < 0 || SDL_GetDisplayUsableBounds(screen, &bounds) != 0 ||
        SDL_SetWindowFullscreen(window_, 0) != 0) return false;
    const auto res = settings::kWindowResolutions[prefs.windowResolution];
    const double scale = std::min({1.0, double(bounds.w) / res.width, double(std::max(1, bounds.h - 40)) / res.height});
    SDL_SetWindowSize(window_, int(res.width * scale), int(res.height * scale));
    SDL_SetWindowPosition(window_, SDL_WINDOWPOS_CENTERED_DISPLAY(screen), SDL_WINDOWPOS_CENTERED_DISPLAY(screen));
    return true;
}

namespace {
int keyCode(SDL_Keycode key) {
    if (key >= SDLK_a && key <= SDLK_z) return 'A' + int(key - SDLK_a);
    if (key >= 32 && key <= 126) return int(key);
    if (key >= SDLK_F1 && key <= SDLK_F12) return 290 + int(key - SDLK_F1);
    if (key >= SDLK_KP_1 && key <= SDLK_KP_9) return 321 + int(key - SDLK_KP_1);
    switch (key) {
    case SDLK_ESCAPE: return 256;
    case SDLK_RETURN: return 257;
    case SDLK_TAB: return 258;
    case SDLK_BACKSPACE: return 259;
    case SDLK_INSERT: return 260;
    case SDLK_DELETE: return 261;
    case SDLK_RIGHT: return 262;
    case SDLK_LEFT: return 263;
    case SDLK_DOWN: return 264;
    case SDLK_UP: return 265;
    case SDLK_PAGEUP: return 266;
    case SDLK_PAGEDOWN: return 267;
    case SDLK_HOME: return 268;
    case SDLK_END: return 269;
    case SDLK_CAPSLOCK: return 280;
    case SDLK_SCROLLLOCK: return 281;
    case SDLK_NUMLOCKCLEAR: return 282;
    case SDLK_PRINTSCREEN: return 283;
    case SDLK_PAUSE: return 284;
    case SDLK_KP_0: return 320;
    case SDLK_KP_PERIOD: return 330;
    case SDLK_KP_DIVIDE: return 331;
    case SDLK_KP_MULTIPLY: return 332;
    case SDLK_KP_MINUS: return 333;
    case SDLK_KP_PLUS: return 334;
    case SDLK_KP_ENTER: return 335;
    case SDLK_KP_EQUALS: return 336;
    case SDLK_LCTRL: return 341;
    case SDLK_LALT: return 342;
    case SDLK_LGUI: return 343;
    case SDLK_RCTRL: return 345;
    case SDLK_RALT: return 346;
    case SDLK_RGUI: return 347;
    case SDLK_APPLICATION: return 348;
    case SDLK_MENU: return 348;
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
    case 6: return settings::kMouseBase + 5;
    case 7: return settings::kMouseBase + 6;
    default: return settings::kKeyNone;
    }
}

pad::Button padButton(Uint8 button) {
    switch (button) {
    case SDL_CONTROLLER_BUTTON_A: return pad::FACE_A;
    case SDL_CONTROLLER_BUTTON_B: return pad::FACE_B;
    case SDL_CONTROLLER_BUTTON_X: return pad::FACE_X;
    case SDL_CONTROLLER_BUTTON_Y: return pad::FACE_Y;
    case SDL_CONTROLLER_BUTTON_LEFTSTICK: return pad::L3;
    case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return pad::R3;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return pad::LB;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return pad::RB;
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return pad::DPAD_UP;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return pad::DPAD_DOWN;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return pad::DPAD_LEFT;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return pad::DPAD_RIGHT;
    case SDL_CONTROLLER_BUTTON_START: return pad::MENU;
    case SDL_CONTROLLER_BUTTON_BACK: return pad::VIEW;
    default: return pad::BTN_NONE;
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
    openController();
    lastPoll_ = SDL_GetPerformanceCounter();
}

void SdlInput::openController() {
    for (int i = 0; !controller_ && i < SDL_NumJoysticks(); ++i) {
        if (SDL_IsGameController(i)) controller_ = SDL_GameControllerOpen(i);
    }
    if (controller_) controllerId_ = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller_));
}

SdlInput::~SdlInput() {
    setMouseCapture(false);
    if (controller_) SDL_GameControllerClose(controller_);
}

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
        if (held != (held_.count(code) != 0)) {
            if (held) frame.pressedCodes.push_back(code);
            else frame.releasedCodes.insert(code);
        }
        if (held) held_.insert(code);
        else held_.erase(code);
        for (int a = 0; a < settings::ACTION_COUNT; ++a) {
            const bool now = down(bindings.keys[a]);
            frame.pressed[a] |= now && !active[a];
            frame.released[a] |= !now && active[a];
            active[a] = now;
        }
    };

    bool desk = false;   // the keyboard or mouse was used this frame: prompts go back to keys (#874)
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
                frame.pressedCodes.clear();
                frame.releasedCodes.clear();
                frame.pointerDx = frame.pointerDy = 0;
                held_.clear();
                controllerState_ = {};
                frame.pressed.fill(false);
                frame.escapePressed = false;
                frame.lookX = frame.lookY = frame.wheel = 0;
                break;
            }
        }
        if (event.type == SDL_CONTROLLERDEVICEADDED && !controller_) openController();
        if (event.type == SDL_CONTROLLERDEVICEREMOVED && event.cdevice.which == controllerId_) {
            controllerState_ = {};
            SDL_GameControllerClose(controller_);
            controller_ = nullptr;
            controllerId_ = -1;
            openController();
        }
        if (!focused_) continue;
        switch (event.type) {
        case SDL_CONTROLLERBUTTONDOWN:
        case SDL_CONTROLLERBUTTONUP:
            if (controller_ && event.cbutton.which == controllerId_)
                controllerState_.button[padButton(event.cbutton.button)] = event.type == SDL_CONTROLLERBUTTONDOWN;
            break;
        case SDL_CONTROLLERAXISMOTION: {
            if (!controller_ || event.caxis.which != controllerId_) break;
            const float v = event.caxis.value / 32768.f;
            switch (event.caxis.axis) {
            case SDL_CONTROLLER_AXIS_LEFTX: controllerState_.axis[pad::LEFT_X] = v; break;
            case SDL_CONTROLLER_AXIS_LEFTY: controllerState_.axis[pad::LEFT_Y] = v; break;
            case SDL_CONTROLLER_AXIS_RIGHTX: controllerState_.axis[pad::RIGHT_X] = v; break;
            case SDL_CONTROLLER_AXIS_RIGHTY: controllerState_.axis[pad::RIGHT_Y] = v; break;
            case SDL_CONTROLLER_AXIS_TRIGGERLEFT: controllerState_.button[pad::LT_BUTTON] = v > bal::PAD_TRIGGER_ON; break;
            case SDL_CONTROLLER_AXIS_TRIGGERRIGHT: controllerState_.button[pad::RT_BUTTON] = v > bal::PAD_TRIGGER_ON; break;
            }
            break;
        }
        case SDL_KEYDOWN:
        case SDL_KEYUP:
            if (event.key.windowID != id_ || event.key.repeat) break;
            if (event.key.keysym.sym == SDLK_ESCAPE && event.type == SDL_KEYDOWN) frame.escapePressed = true;
            desk = true;
            change(keyCode(event.key.keysym.sym), event.type == SDL_KEYDOWN);
            break;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
            if (event.button.windowID != id_) break;
            pointerX_ = event.button.x;
            pointerY_ = event.button.y;
            desk = true;
            change(buttonCode(event.button.button), event.type == SDL_MOUSEBUTTONDOWN);
            break;
        case SDL_MOUSEMOTION:
            if (event.motion.windowID != id_) break;
            frame.pointerDx += event.motion.xrel;
            frame.pointerDy += event.motion.yrel;
            pointerX_ = event.motion.x;
            pointerY_ = event.motion.y;
            if (captured_ && !discardMotion_) {
                frame.lookX += event.motion.xrel;
                frame.lookY += event.motion.yrel;
            }
            desk = desk || (!discardMotion_ && (event.motion.xrel != 0 || event.motion.yrel != 0));
            discardMotion_ = false;
            break;
        case SDL_MOUSEWHEEL:
            if (event.wheel.windowID == id_)
                frame.wheel += event.wheel.preciseY * (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1);
            break;
        }
    }
    const Uint64 now = SDL_GetPerformanceCounter();
    const float dt = std::min(float(bal::MAX_FRAME_TIME), float(now - lastPoll_) / SDL_GetPerformanceFrequency());
    lastPoll_ = now;
    controllerState_.connected = controller_ && focused_;
    auto& reader = pad::reader();
    reader.configureSticks(bindings);
    reader.next(controllerState_, dt, bindings.padKeys);
    if (desk) reader.keyboardMouseUsed();
    for (int a = 0; a < settings::ACTION_COUNT; ++a) {
        frame.pressed[a] |= reader.actionPressed(a);
        frame.released[a] |= reader.actionReleased(a);
    }
    frame.escapePressed |= reader.pausePressed();
    const auto look = reader.lookCounts(bindings, dt);
    frame.lookX += look.x;
    frame.lookY += look.y;
    frame.dt = dt;
    frame.down = held_;
    frame.held = heldInput(bindings, down);
    reader.addHeld(frame.held, bindings);
    frame.focused = focused_;
    frame.pointerX = pointerX_;
    frame.pointerY = pointerY_;
    return frame;
}
} // namespace platform
