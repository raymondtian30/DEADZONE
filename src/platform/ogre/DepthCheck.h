#pragma once
#include <string>

namespace Ogre { class Root; class Window; }
namespace platform {
class OgreWorld;
void checkFloorSprites(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
void checkBillboardDepth(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
}
