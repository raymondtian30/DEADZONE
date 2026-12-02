#pragma once

// Held-state input for one frame, filled by the platform layer.
struct InputState {
    bool forward = false;
    bool back = false;
    bool left = false;
    bool right = false;
    bool crouch = false;
    bool sprint = false;
    bool leanLeft = false;
    bool leanRight = false;
    bool fireHeld = false;
    bool aimHeld = false;
    bool spaceHeld = false;
    bool interact = false;  // X held: open door quietly / pick lock
    bool mirror = false;    // Z held, crouched at a closed door: slide a mirror under it
};
