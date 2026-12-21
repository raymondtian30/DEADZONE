#pragma once

#include "core/ShotSpace.h"
#include "game/SoundKinds.h"

// The first reflection a room gives back to the player's own footstep (#10): hard rooms answer, soft floors do not.
// Tight and Room spaces have no tail to speak of; Hall, Canyon and hard open ground return a faint one a moment later.
namespace shotspace {

struct StepEcho {
    double delay = 0;   // seconds after the footfall
    double level = 0;   // share of the footfall's volume
};

inline StepEcho stepEcho(Space s, Surface surface) {
    if (surface == Surface::Carpet || surface == Surface::Grass) {
        return {};   // soft ground swallows the reflection
    }
    switch (s) {
        case Space::Hall: return {0.05, tail(Space::Hall).volume * 0.5};
        case Space::Canyon: return {0.085, tail(Space::Canyon).volume * 0.5};
        case Space::Open:
            // Open ground only answers off hard flooring; gravel, wood and puddles do not.
            if (surface == Surface::Concrete || surface == Surface::Tile || surface == Surface::Metal) {
                return {0.07, tail(Space::Open).volume * 0.5};
            }
            return {};
        case Space::Tight:
        case Space::Room:
            break;
    }
    return {};
}

}  // namespace shotspace
