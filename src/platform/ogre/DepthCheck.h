#pragma once
#include <string>

namespace Ogre { class Root; class Window; }
namespace platform {
class OgreWorld;
void checkGrenade(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
void checkHeli(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
void checkMelee(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
void checkHeldGun(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
void checkSoldier(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
void checkGroundMarks(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
void checkEffects(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
void checkFloorSprites(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
void checkTransparency(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
void checkSoldierPoses(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
void checkRagdoll(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
void checkViewmodel(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
void checkBillboardDepth(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
}
