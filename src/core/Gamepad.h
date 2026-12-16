#pragma once

#include <algorithm>
#include <cmath>

#include "core/Balance.h"
#include "core/InputState.h"
#include "core/Settings.h"

// Controller support (#107). main.cpp copies raylib's first connected gamepad into a pad::State once a frame; a
// pad::Reader turns it into the same InputState, action presses and look deltas the keyboard and mouse give, so Game
// never knows which one is in use. Everything here is platform independent (tests drive it headlessly).
//
// Layout (Xbox names; PlayStation: A = cross, B = circle, X = square, Y = triangle):
//   left stick  move              L3  sprint (pressed once while moving: stays on until the stick lets go)
//   right stick look              R3  melee
//   LT aim                        RT  fire
//   LB medkit                     RB  interact (held: quietly / lock pick, as the key)
//   A  jump    B  crouch          X   reload    Y  next weapon (guns, knife and utilities)
//   D-pad up flashlight, down night vision, left / right lean (held)
//   VIEW big map                  MENU pause
// In the menus: D-pad or left stick move the focus (held: repeats), A is ENTER, B and MENU are ESCAPE, RB is TAB.
namespace pad {

// Button and axis numbers follow raylib's GamepadButton and GamepadAxis, so the platform layer copies them by index.
enum Button {
    BTN_NONE = 0, DPAD_UP, DPAD_RIGHT, DPAD_DOWN, DPAD_LEFT, FACE_Y, FACE_B, FACE_A, FACE_X,
    LB, LT_BUTTON, RB, RT_BUTTON, VIEW, GUIDE, MENU, L3, R3, BUTTON_COUNT
};
enum Axis { LEFT_X = 0, LEFT_Y, RIGHT_X, RIGHT_Y, LEFT_TRIGGER, RIGHT_TRIGGER, AXIS_COUNT };

// Codes are a physical button plus a layer. LB and VIEW alone fire on release.
constexpr int kLB = BUTTON_COUNT, kView = 2 * BUTTON_COUNT;
inline bool validCode(int code) {
    if (code < 0 || code >= 3 * BUTTON_COUNT) return false;
    const int b = code % BUTTON_COUNT;
    return b != BTN_NONE && b != GUIDE && b != MENU && (code < BUTTON_COUNT || (b != LB && b != VIEW));
}
inline std::string codeName(int code) {
    static const char* names[BUTTON_COUNT] = {"-", "UP", "RIGHT", "DOWN", "LEFT", "Y", "B", "A", "X",
                                               "LB", "LT", "RB", "RT", "VIEW", "GUIDE", "MENU", "L3", "R3"};
    if (!validCode(code)) return "-";
    return std::string(code >= kView ? "VIEW+" : code >= kLB ? "LB+" : "") + names[code % BUTTON_COUNT];
}
inline int defaultCode(int action) {
    using namespace settings;
    switch (action) {
        case ACT_JUMP: return FACE_A;
        case ACT_CROUCH: return FACE_B;
        case ACT_RELOAD: return FACE_X;
        case ACT_NEXT_WEAPON: return FACE_Y;
        case ACT_MEDKIT: return LB;
        case ACT_INTERACT: return RB;
        case ACT_AIM: return LT_BUTTON;
        case ACT_FIRE: return RT_BUTTON;
        case ACT_MELEE: return R3;
        case ACT_SPRINT: return L3;
        case ACT_FLASHLIGHT: return DPAD_UP;
        case ACT_NVG: return DPAD_DOWN;
        case ACT_LEAN_LEFT: return DPAD_LEFT;
        case ACT_LEAN_RIGHT: return DPAD_RIGHT;
        case ACT_BIG_MAP: return VIEW;
        case ACT_KICK: return kLB + FACE_A;
        case ACT_HOLSTER: return kLB + FACE_B;
        case ACT_CHECK_AMMO: return kLB + FACE_X;
        case ACT_FIRE_MODE: return kLB + FACE_Y;
        case ACT_FIRE_ALT: return kLB + RT_BUTTON;
        case ACT_MAGNIFIER: return kLB + LT_BUTTON;
        case ACT_INVENTORY: return kLB + RB;
        case ACT_PRIMARY: return kLB + DPAD_UP;
        case ACT_SECONDARY: return kLB + DPAD_DOWN;
        case ACT_UTIL1: return kLB + DPAD_RIGHT;
        case ACT_UTIL2: return kLB + DPAD_LEFT;
        case ACT_LASER: return kLB + L3;
        case ACT_PREV_WEAPON: return kLB + R3;
        case ACT_CAMERA: return kView + FACE_Y;
        case ACT_INSPECT: return kView + FACE_X;
        case ACT_LOAD_MAGS: return kView + FACE_A;
        case ACT_COMPASS: return kView + FACE_B;
        case ACT_MIRROR: return kView + LT_BUTTON;
        case ACT_ORBIT: return kView + R3;
        case ACT_AIM_TOGGLE: return kView + L3;
        case ACT_RADIO: return kView + RB;
        case ACT_SHOUT: return kView + RT_BUTTON;
        default: return BTN_NONE;
    }
}

struct State {
    bool connected = false;
    float axis[AXIS_COUNT] = {0, 0, 0, 0, -1, -1};   // sticks -1..1 (y down is +); triggers -1 released .. 1 full
    bool button[BUTTON_COUNT] = {};
};

struct Vec2 {
    double x = 0, y = 0;
};

// A stick with a radial dead zone: nothing inside `dead`, then the rest of the throw rescaled to 0..1 and raised to
// `curve` (1 linear, 2 square: slow near the centre for fine aim). The direction is kept.
inline Vec2 shapeStick(double x, double y, double dead, double curve) {
    const double mag = std::sqrt(x * x + y * y);
    if (!(mag > dead) || dead >= 1) {
        return {};
    }
    const double m = std::pow(std::min(1.0, (mag - dead) / (1 - dead)), curve);
    return {x / mag * m, y / mag * m};
}

// raylib keyboard codes the menus read (ui/Menus.cpp); a controller presses them too.
constexpr int kKeyEscape = 256, kKeyEnter = 257, kKeyTab = 258, kKeyRight = 262, kKeyLeft = 263, kKeyDown = 264,
              kKeyUp = 265;
enum MenuKey { MK_UP = 1, MK_DOWN = 2, MK_LEFT = 4, MK_RIGHT = 8, MK_ENTER = 16, MK_ESCAPE = 32, MK_TAB = 64 };

class Reader {
public:
    // One frame: the controller as it is now.
    void next(const State& s, double dt, const int* bindings = nullptr) {
        prev_ = cur_;
        cur_ = s;
        if (!s.connected) {
            cur_ = State();
        }
        for (int t = 0; t < 2; t++) {
            if (cur_.axis[LEFT_TRIGGER + t] < -0.5f) {
                triggerRest_[t] = true;   // some drivers read 0 until a trigger is first touched: trust it once seen at rest
            }
            prevTrigger_[t] = trigger_[t];
            const double pull = triggerRest_[t] ? (cur_.axis[LEFT_TRIGGER + t] + 1) / 2 : 0;
            trigger_[t] = cur_.button[t == 0 ? LT_BUTTON : RT_BUTTON] || pull > bal::PAD_TRIGGER_ON;
        }
        readActions(bindings);
        const Vec2 mv = move();
        if (mv.x == 0 && mv.y == 0) {
            sprintLatch_ = false;
        } else if (actionPressed(settings::ACT_SPRINT)) {
            sprintLatch_ = true;
        }
        stepMenu(dt);
        bool any = pressed(FACE_A) || pressed(FACE_B) || pressed(FACE_X) || pressed(FACE_Y) || trigger_[0] || trigger_[1] ||
                   mv.x != 0 || mv.y != 0 || look().x != 0 || look().y != 0;
        for (int b = 1; b < BUTTON_COUNT; b++) any = any || pressed(static_cast<Button>(b));
        if (any) {
            lastWasPad_ = true;
        }
    }
    // The keyboard or mouse was used: prompts can go back to keys.
    void keyboardMouseUsed() { lastWasPad_ = false; }
    bool lastInputWasGamepad() const { return lastWasPad_; }
    bool connected() const { return cur_.connected; }

    bool down(Button b) const { return b == LT_BUTTON ? trigger_[0] : b == RT_BUTTON ? trigger_[1] : cur_.button[b]; }
    bool pressed(Button b) const {
        return b == LT_BUTTON ? trigger_[0] && !prevTrigger_[0] : b == RT_BUTTON ? trigger_[1] && !prevTrigger_[1]
                                                                 : cur_.button[b] && !prev_.button[b];
    }
    bool released(Button b) const {
        return b == LT_BUTTON ? !trigger_[0] && prevTrigger_[0] : b == RT_BUTTON ? !trigger_[1] && prevTrigger_[1]
                                                                 : !cur_.button[b] && prev_.button[b];
    }

    void configureSticks(const settings::Settings& s) {
        moveDead_ = s.padMoveDeadzone;
        lookDead_ = s.padDeadzone;
        curve_ = s.padCurve;
    }

    Vec2 move() const { return shapeStick(cur_.axis[LEFT_X], cur_.axis[LEFT_Y], moveDead_, 1); }
    Vec2 look() const { return shapeStick(cur_.axis[RIGHT_X], cur_.axis[RIGHT_Y], lookDead_, curve_); }

    // The look of this frame in mouse counts, for Game::addMouseLook. The game scales mouse counts by MOUSE
    // SENSITIVITY; dividing it out leaves CONTROLLER LOOK SPEED in charge (aim slowdown, vertical speed and invert Y
    // still apply, as for the mouse).
    Vec2 lookCounts(const settings::Settings& s, double dt) const {
        const Vec2 l = look();
        const double k = bal::PAD_LOOK_SPEED * s.padSens / std::max(1e-6, s.mouseSens) * dt;
        // Game applies mouse inversion after combining both inputs.
        return {l.x * k, l.y * k * (s.invertY == s.padInvertY ? 1 : -1)};
    }

    static Button buttonOf(int action) {
        const int code = defaultCode(action);
        return code < BUTTON_COUNT ? static_cast<Button>(code) : BTN_NONE;
    }
    bool actionPressed(int action) const { return held_[action] && !wasHeld_[action]; }
    bool actionReleased(int action) const { return !held_[action] && wasHeld_[action]; }
    bool actionDown(int action) const { return held_[action]; }
    int captureCode() const { return capture_; }
    bool pausePressed() const { return pressed(MENU); }

    // Adds the controller's held state to `in` (the keyboard's): either one holding something holds it.
    void addHeld(InputState& in, const settings::Settings& s) const {
        const Vec2 mv = move();
        const double mag = std::sqrt(mv.x * mv.x + mv.y * mv.y);
        if (mag > 0) {
            // Eight ways: a direction counts once the stick points within about 67 degrees of it.
            const double kSide = 0.38;
            in.forward = in.forward || mv.y / mag < -kSide;
            in.back = in.back || mv.y / mag > kSide;
            in.left = in.left || mv.x / mag < -kSide;
            in.right = in.right || mv.x / mag > kSide;
        }
        in.forward |= actionDown(settings::ACT_FORWARD);
        in.back |= actionDown(settings::ACT_BACK);
        in.left |= actionDown(settings::ACT_LEFT);
        in.right |= actionDown(settings::ACT_RIGHT);
        in.spaceHeld |= actionDown(settings::ACT_FIRE_ALT);
        in.mirror |= actionDown(settings::ACT_MIRROR);
        in.crouch = in.crouch || actionDown(settings::ACT_CROUCH);
        // Sprint on HOLD: L3 latches it until the stick lets go (nobody holds a stick in). On TOGGLE the game latches it.
        in.sprint = in.sprint || (s.sprintMode == settings::MODE_TOGGLE ? actionDown(settings::ACT_SPRINT) : sprintLatch_);
        in.leanLeft = in.leanLeft || actionDown(settings::ACT_LEAN_LEFT);
        in.leanRight = in.leanRight || actionDown(settings::ACT_LEAN_RIGHT);
        in.interact = in.interact || actionDown(settings::ACT_INTERACT);
        in.fireHeld = in.fireHeld || actionDown(settings::ACT_FIRE);
        in.aimHeld = in.aimHeld || actionDown(settings::ACT_AIM);
    }

    // This frame's menu key presses (MenuKey bits).
    int menuKeys() const { return menuKeys_; }
    // Whether the controller pressed raylib key `key` in a menu this frame.
    bool menuKeyPressed(int key) const {
        const int bit = key == kKeyUp ? MK_UP : key == kKeyDown ? MK_DOWN : key == kKeyLeft ? MK_LEFT : key == kKeyRight ? MK_RIGHT
                      : key == kKeyEnter ? MK_ENTER : key == kKeyEscape ? MK_ESCAPE : key == kKeyTab ? MK_TAB : 0;
        return (menuKeys_ & bit) != 0;
    }

private:
    int codes_[BUTTON_COUNT] = {};
    bool used_[BUTTON_COUNT] = {};
    bool held_[settings::ACTION_COUNT] = {}, wasHeld_[settings::ACTION_COUNT] = {};
    int capture_ = 0;

    void readActions(const int* bindings) {
        capture_ = 0;
        // Latch the layer on button down. Releasing a modifier first must
        // never start a second action while the button is still held.
        for (int i = 1; i < BUTTON_COUNT; ++i) {
            const Button b = static_cast<Button>(i);
            if (b == LB || b == VIEW || !validCode(i)) continue;
            if (!down(b)) codes_[i] = 0;
            if (!pressed(b)) continue;
            const int layer = down(LB) ? kLB : down(VIEW) ? kView : 0;
            if (down(LB)) used_[LB] = true;
            if (down(VIEW)) used_[VIEW] = true;
            capture_ = codes_[i] = layer + i;
        }
        for (Button b : {LB, VIEW}) {
            codes_[b] = 0;
            if (connected() && released(b) && !used_[b]) capture_ = codes_[b] = b;
            if (!down(b)) used_[b] = false;
        }
        for (int a = 0; a < settings::ACTION_COUNT; ++a) {
            wasHeld_[a] = held_[a];
            const int code = bindings ? bindings[a] : defaultCode(a);
            held_[a] = validCode(code) && codes_[code % BUTTON_COUNT] == code;
        }
    }

    void stepMenu(double dt) {
        menuKeys_ = 0;
        if (pressed(FACE_A)) menuKeys_ |= MK_ENTER;
        if (pressed(FACE_B) || pressed(MENU)) menuKeys_ |= MK_ESCAPE;
        if (pressed(RB)) menuKeys_ |= MK_TAB;
        // One direction at a time, the D-pad before the stick; a new direction presses at once, a held one repeats.
        int dir = cur_.button[DPAD_UP] ? MK_UP : cur_.button[DPAD_DOWN] ? MK_DOWN : cur_.button[DPAD_LEFT] ? MK_LEFT
                : cur_.button[DPAD_RIGHT] ? MK_RIGHT : 0;
        if (dir == 0) {
            const double x = cur_.axis[LEFT_X], y = cur_.axis[LEFT_Y];
            if (std::max(std::fabs(x), std::fabs(y)) > bal::PAD_MENU_STICK) {
                dir = std::fabs(y) >= std::fabs(x) ? (y < 0 ? MK_UP : MK_DOWN) : (x < 0 ? MK_LEFT : MK_RIGHT);
            }
        }
        if (dir != heldDir_) {
            heldDir_ = dir;
            repeatIn_ = bal::PAD_MENU_REPEAT_DELAY;
            menuKeys_ |= dir;
        } else if (dir != 0) {
            repeatIn_ -= dt;
            if (repeatIn_ <= 0) {
                repeatIn_ += bal::PAD_MENU_REPEAT;
                menuKeys_ |= dir;
            }
        }
    }

    double moveDead_ = bal::PAD_MOVE_DEAD, lookDead_ = bal::PAD_LOOK_DEAD, curve_ = bal::PAD_LOOK_CURVE;
    State cur_, prev_;
    bool trigger_[2] = {}, prevTrigger_[2] = {}, triggerRest_[2] = {};
    bool sprintLatch_ = false;
    bool lastWasPad_ = false;
    int heldDir_ = 0;
    double repeatIn_ = 0;
    int menuKeys_ = 0;
};

// The controller of this frame, for the menus (ui/MenuInput.h reads its menu keys). Filled by main.cpp.
inline Reader& reader() {
    static Reader r;
    return r;
}

} // namespace pad
