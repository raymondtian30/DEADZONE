#include "platform/ogre/SdlInput.h"
#include "GameTest.h"

#include <cstdio>
#include <stdexcept>

static void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

int main() {
    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) return 1;
    auto* window = SDL_CreateWindow("SDL input check", 80, 80, 360, 240, SDL_WINDOW_ALLOW_HIGHDPI);
    if (!window) {
        std::fprintf(stderr, "%s\n", SDL_GetError());
        SDL_Quit();
        return 2;
    }
    int result = 0;
    try {
        platform::SdlInput input(window);
        settings::Settings bindings;
        Uint32 id = SDL_GetWindowID(window);
        auto send = [](SDL_Event event) { check(SDL_PushEvent(&event) == 1, SDL_GetError()); };
        auto focus = [&](Uint8 kind) {
            SDL_Event e{}; e.type = SDL_WINDOWEVENT; e.window.windowID = id; e.window.event = kind; send(e);
        };
        auto key = [&](SDL_Keycode code, Uint32 type) {
            SDL_Event e{}; e.type = type; e.key.windowID = id; e.key.keysym.sym = code; send(e);
        };
        auto button = [&](Uint8 code, Uint32 type) {
            SDL_Event e{}; e.type = type; e.button.windowID = id; e.button.button = code; send(e);
        };
        auto motion = [&](int x, int y) {
            SDL_Event e{}; e.type = SDL_MOUSEMOTION; e.motion.windowID = id;
            e.motion.xrel = x; e.motion.yrel = y; send(e);
        };
        input.poll(bindings);
        focus(SDL_WINDOWEVENT_FOCUS_GAINED);
        key(SDLK_w, SDL_KEYDOWN);
        key(SDLK_RSHIFT, SDL_KEYDOWN);
        button(SDL_BUTTON_RIGHT, SDL_MOUSEBUTTONDOWN);
        auto frame = input.poll(bindings);
        check(frame.held.forward && frame.held.sprint && frame.held.aimHeld, "movement, shift and aim");
        check(frame.pressed[settings::ACT_FORWARD], "movement press edge");

        GameTest game(0, 1);
        game.setMap({});
        game.placePlayer(500, 500, 0);
        game.run(.4, frame.held);
        check(game.player().x > 510, "SDL forward did not move the player");
        std::printf("Player moved from x=500 to %.1f\n", game.player().x);

        check(input.setMouseCapture(true) && SDL_GetRelativeMouseMode(), "relative capture");
        motion(100, 100);
        motion(7, -3);
        motion(2, 1);
        frame = input.poll(bindings);
        check(frame.lookX == 9 && frame.lookY == -2, "recapture jump or relative motion");
        key(SDLK_LSHIFT, SDL_KEYDOWN);
        key(SDLK_RSHIFT, SDL_KEYUP);
        frame = input.poll(bindings);
        check(frame.held.sprint && !frame.released[settings::ACT_SPRINT], "second shift still held");

        motion(4, 6);
        focus(SDL_WINDOWEVENT_FOCUS_LOST);
        key(SDLK_a, SDL_KEYDOWN);
        frame = input.poll(bindings);
        check(!frame.focused && !frame.held.forward && !frame.held.left && !frame.held.sprint &&
              !frame.held.aimHeld && frame.released[settings::ACT_FORWARD], "focus loss held state");
        check(!SDL_GetRelativeMouseMode() && !input.setMouseCapture(true), "capture on focus loss");
        check(!frame.lookX && !frame.lookY, "motion survived focus loss");
        focus(SDL_WINDOWEVENT_FOCUS_GAINED);
        frame = input.poll(bindings);
        check(frame.focused && !frame.held.forward && !SDL_GetRelativeMouseMode(), "focus regain");
        button(SDL_BUTTON_LEFT, SDL_MOUSEBUTTONDOWN);
        button(SDL_BUTTON_LEFT, SDL_MOUSEBUTTONUP);
        key(SDLK_ESCAPE, SDL_KEYDOWN);
        frame = input.poll(bindings);
        check(frame.pressed[settings::ACT_FIRE] && frame.released[settings::ACT_FIRE] &&
              !frame.held.fireHeld && frame.escapePressed, "short click and Escape");
        for (auto binding : {std::pair<SDL_Keycode,int>{SDLK_F12, 301}, {SDLK_KP_9, 329},
                             {SDLK_UP, 265}, {SDLK_RCTRL, 345}, {SDLK_TAB, 258}}) {
            bindings.rebind(settings::ACT_FORWARD, binding.second);
            key(binding.first, SDL_KEYDOWN);
            check(input.poll(bindings).held.forward, "custom key down");
            key(binding.first, SDL_KEYUP);
            check(input.poll(bindings).released[settings::ACT_FORWARD], "custom key up");
        }
        bindings.rebind(settings::ACT_FORWARD, settings::kMouseBase + 6);
        button(7, SDL_MOUSEBUTTONDOWN);
        check(input.poll(bindings).held.forward, "mouse button 7");
        button(7, SDL_MOUSEBUTTONUP);
        input.poll(bindings);
        bindings.resetKeys();

        const int index = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,
            SDL_CONTROLLER_AXIS_MAX, SDL_CONTROLLER_BUTTON_MAX, 0);
        check(index >= 0, "attach virtual gamepad");
        auto* pad = SDL_JoystickOpen(index);
        check(pad, "open virtual gamepad");
        input.poll(bindings);
        SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_LEFTY, -24000);
        SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_RIGHTX, 20000);
        SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 32767);
        SDL_JoystickSetVirtualButton(pad, SDL_CONTROLLER_BUTTON_B, 1);
        frame = input.poll(bindings);
        check(frame.held.forward && frame.held.crouch && frame.pressed[settings::ACT_FIRE] &&
              frame.lookX > 0, "virtual pad movement, button, trigger and look");
        key(SDLK_w, SDL_KEYDOWN);
        input.poll(bindings);
        check(SDL_JoystickDetachVirtual(index) == 0, "detach virtual gamepad");
        frame = input.poll(bindings);
        check(frame.held.forward && !frame.released[settings::ACT_FORWARD] &&
              frame.released[settings::ACT_CROUCH] && frame.released[settings::ACT_FIRE] &&
              frame.lookX == 0, "disconnect clears only gamepad state");
        SDL_JoystickClose(pad);
        std::puts("Saved-key vocabulary, mouse 7, virtual gamepad and disconnect passed");
        std::puts("Mouse capture, delta, buttons, shift overlap and focus reset passed");
    } catch (const std::exception& ex) {
        std::fprintf(stderr, "%s\n", ex.what());
        result = 1;
    }
    SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}
