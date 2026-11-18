#pragma once
// The reinforcement helicopter's model: hull, wreck and rotors, with the rotor hubs and fast-rope points. Loaded once
// from assets/models/vehicles/heli (boxes when the files are missing). Used by the flight (rope points, GameHeli.cpp)
// and by the drawing (GameHeliRender.cpp).
#include <string>

#include "gfx/Model3D.h"

namespace helimodel {

struct HeliModel {
    m3::Model body, wreck, rotor, tail;
    // From align.txt (millimetres in the file, metres here): the rotor hubs and the fast-rope points, in the model's
    // frame (+x forward, +y left, +z up, the origin under the mast at wheel height).
    double rotorX = 0, rotorZ = 3.45;
    double tailX = -9.65, tailY = -0.33, tailZ = 3.15;
    double ropeX = -0.25, ropeY = 1.7, ropeZ = 2.25;
};

const HeliModel& get(const std::string& assetsDir);

} // namespace helimodel
