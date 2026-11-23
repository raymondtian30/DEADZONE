#pragma once

#include <string>

namespace Ogre {
class Root;
class Window;
}
namespace platform {
class OgreWorld;
// F01: the height fog on a ground plane and a far wall, rendered with fog off and on; every sampled pixel of the fogged
// frame must match worldfog::apply of the unfogged one (WorldFog.h, the shader's formula in C++).
void checkFog(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
// F02a: the sky alone (day with the sun in view, night with stars); every sampled pixel against worldsky::colour.
void checkSky(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
}
