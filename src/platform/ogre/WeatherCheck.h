#pragma once

#include <functional>
#include <string>

namespace Ogre {
class Root;
class Window;
}
namespace lens { struct Params; }
namespace platform {
class OgreWorld;
// F01: the height fog on a ground plane and a far wall, rendered with fog off and on; every sampled pixel of the fogged
// frame must match worldfog::apply of the unfogged one (WorldFog.h, the shader's formula in C++).
void checkFog(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
// F02a: the sky alone (day with the sun in view, night with stars); every sampled pixel against worldsky::colour.
void checkSky(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
// F02c: rain sheets on the level and the sky; none in the air inside a building (the zone grid's indoor flag).
void checkRain(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
// F02d: wet ground at night under a street lamp: darker and glossy outdoors, the lamp mirrored below it; dry indoors.
void checkWet(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
// F02e: a street lamp in the haze in front of a wall: glow round it with View::fogGlow, none without, none for a room
// light, and none where the wall stands in front of the lamp.
void checkGlow(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
// F03: a black pane at an angle over a dark and a bright wall, and a black pool: each pixel's cover and colour (the sky
// mirrored by legacy's Fresnel term), then the same with fog, against the formulas in C++.
void checkGlass(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
// F05a: the lens pass against LensReference.h, and its glare, dirt and grain switched on and off. `lens` is what the
// canvas pass's lens reads each frame (main.mm sets the world up).
// afterFrame: the canvas pass's rethrowPending (Metal or GL).
void checkLens(Ogre::Root&, Ogre::Window&, const std::function<void()>& afterFrame, lens::Params& lens,
               const std::string& directory);
}
