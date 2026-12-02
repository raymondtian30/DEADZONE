#pragma once

#include "core/InputState.h"
#include "core/Settings.h"

template<class IsDown>
InputState heldInput(const settings::Settings& s, IsDown down) {
    using namespace settings;
    InputState in;
    in.forward = down(s.keys[ACT_FORWARD]);
    in.back = down(s.keys[ACT_BACK]);
    in.left = down(s.keys[ACT_LEFT]);
    in.right = down(s.keys[ACT_RIGHT]);
    in.crouch = down(s.keys[ACT_CROUCH]);
    in.sprint = down(s.keys[ACT_SPRINT]);
    in.leanLeft = down(s.keys[ACT_LEAN_LEFT]);
    in.leanRight = down(s.keys[ACT_LEAN_RIGHT]);
    in.spaceHeld = down(s.keys[ACT_FIRE_ALT]);
    in.interact = down(s.keys[ACT_INTERACT]);
    in.mirror = down(s.keys[ACT_MIRROR]);
    in.fireHeld = down(s.keys[ACT_FIRE]);
    in.aimHeld = down(s.keys[ACT_AIM]);
    return in;
}
