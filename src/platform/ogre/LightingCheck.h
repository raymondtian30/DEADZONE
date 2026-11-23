#pragma once

#include <string>

namespace Ogre {
class Camera;
class CompositorWorkspace;
class Root;
class SceneManager;
class Window;
}
namespace platform {
class OgreWorld;
void checkPaint(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
void checkSoldierPrewarm(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);   // C10b
void checkInstanceLighting(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
// C09f: soldiers on other floors (street below a window, both ways through a stairwell) on a real Game's frame.
void checkOtherFloorSoldiers(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
// W08 doorway, timing and cluster-occupancy checks. shadowSplits is the compositor's sun shadow plan (0 = off), so
// the files and log lines are labelled with what was actually rendered (W12d).
void checkLighting(Ogre::Root& root, Ogre::Window& window, Ogre::SceneManager& scene, Ogre::Camera& camera,
                   Ogre::CompositorWorkspace& workspace, OgreWorld& world, const std::string& directory,
                   int shadowSplits);
}
