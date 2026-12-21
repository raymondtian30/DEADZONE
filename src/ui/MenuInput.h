#pragma once

#include "core/Gamepad.h"
#ifndef DEADZONE_METAL_CANVAS
#include "raylib.h"
// A controller drives the menus too (#107): the key presses main.cpp worked out from it this frame (D-pad or left
// stick as the arrow keys, A as ENTER, B and MENU as ESCAPE, RB as TAB) count as the keys themselves here.
inline bool menuKeyPressed(int key) { return IsKeyPressed(key) || pad::reader().menuKeyPressed(key); }
#define IsKeyPressed(key) menuKeyPressed(key)

namespace menuInput {
inline Rectangle pointerViewport{};
inline Vector2 pointerUnits{1, 1};
inline void setPointerViewport(Rectangle viewport, Vector2 units) {
    pointerViewport = viewport;
    pointerUnits = units;
}
inline Vector2 pointerPosition() {
    const Vector2 mouse = GetMousePosition();
    return {(mouse.x - pointerViewport.x) * pointerUnits.x,
            (mouse.y - pointerViewport.y) * pointerUnits.y};
}
} // namespace menuInput
#else
#include "platform/Platform.h"
#include <algorithm>
#include <chrono>

namespace menuInput {
// Codes match the existing settings file and SdlInput translation.
constexpr int KEY_A = 65;
constexpr int KEY_APOSTROPHE = 39;
constexpr int KEY_BACKSLASH = 92;
constexpr int KEY_BACKSPACE = 259;
constexpr int KEY_COMMA = 44;
constexpr int KEY_D = 68;
constexpr int KEY_DELETE = 261;
constexpr int KEY_DOWN = 264;
constexpr int KEY_ENTER = 257;
constexpr int KEY_EQUAL = 61;
constexpr int KEY_ESCAPE = 256;
constexpr int KEY_F1 = 290;
constexpr int KEY_F12 = 301;
constexpr int KEY_FOUR = 52;
constexpr int KEY_GRAVE = 96;
constexpr int KEY_LEFT = 263;
constexpr int KEY_LEFT_ALT = 342;
constexpr int KEY_LEFT_BRACKET = 91;
constexpr int KEY_LEFT_CONTROL = 341;
constexpr int KEY_LEFT_SHIFT = 340;
constexpr int KEY_MINUS = 45;
constexpr int KEY_ONE = 49;
constexpr int KEY_PERIOD = 46;
constexpr int KEY_R = 82;
constexpr int KEY_RIGHT = 262;
constexpr int KEY_RIGHT_ALT = 346;
constexpr int KEY_RIGHT_BRACKET = 93;
constexpr int KEY_RIGHT_CONTROL = 345;
constexpr int KEY_RIGHT_SHIFT = 344;
constexpr int KEY_S = 83;
constexpr int KEY_SEMICOLON = 59;
constexpr int KEY_SLASH = 47;
constexpr int KEY_SPACE = 32;
constexpr int KEY_TAB = 258;
constexpr int KEY_THREE = 51;
constexpr int KEY_TWO = 50;
constexpr int KEY_UP = 265;
constexpr int KEY_W = 87;
constexpr int MOUSE_BUTTON_LEFT = 0;
constexpr int MOUSE_BUTTON_MIDDLE = 2;
constexpr int MOUSE_BUTTON_RIGHT = 1;
struct Vector2 { float x, y; };
inline platform::InputFrame frame;
inline size_t nextKey = 0;
inline void setFrame(platform::InputFrame input) {
    frame = std::move(input);
    nextKey = 0;
}
inline double GetTime() {
    using Clock = std::chrono::steady_clock;
    static const auto start = Clock::now();
    return std::chrono::duration<double>(Clock::now() - start).count();
}
inline float GetFrameTime() { return frame.dt; }
inline Vector2 pointerPosition() { return {frame.pointerX, frame.pointerY}; }
inline Vector2 GetMouseDelta() { return {frame.pointerDx, frame.pointerDy}; }
inline float GetMouseWheelMove() { return frame.wheel; }
inline bool IsKeyDown(int key) { return frame.down.count(key); }
// A controller is moving a pointer over the menu (GameUi, #873): A clicks where it is instead of pressing ENTER,
// and only the D-pad moves the focus (the left stick moves the pointer).
inline bool padPointer = false;
inline bool padMenuKey(int key) {
    if (padPointer) {
        const pad::Reader& r = pad::reader();
        if (key == KEY_ENTER) return false;
        if ((key == KEY_UP && !r.down(pad::DPAD_UP)) || (key == KEY_DOWN && !r.down(pad::DPAD_DOWN)) ||
            (key == KEY_LEFT && !r.down(pad::DPAD_LEFT)) || (key == KEY_RIGHT && !r.down(pad::DPAD_RIGHT))) {
            return false;
        }
    }
    return pad::reader().menuKeyPressed(key);
}
inline bool IsKeyPressed(int key) {
    return padMenuKey(key) || std::find(frame.pressedCodes.begin(), frame.pressedCodes.end(), key) != frame.pressedCodes.end();
}
inline int GetKeyPressed() {
    while (nextKey < frame.pressedCodes.size()) {
        int key = frame.pressedCodes[nextKey++];
        if (key < settings::kMouseBase) return key;
    }
    return 0;
}
inline bool IsMouseButtonDown(int button) { return IsKeyDown(settings::kMouseBase + button); }
inline bool IsMouseButtonPressed(int button) { return IsKeyPressed(settings::kMouseBase + button); }
inline bool IsMouseButtonReleased(int button) { return frame.releasedCodes.count(settings::kMouseBase + button); }
} // namespace menuInput
#endif
