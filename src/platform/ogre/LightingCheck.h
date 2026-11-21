#pragma once

#include <string>

namespace Ogre {
class Camera;
class Root;
class SceneManager;
class Window;
}
namespace platform {
class OgreWorld;
void checkPaint(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
void checkInstanceLighting(Ogre::Root&, Ogre::Window&, OgreWorld&, const std::string& directory);
void checkLighting(Ogre::Root& root, Ogre::Window& window, Ogre::SceneManager& scene, Ogre::Camera& camera,
                   OgreWorld& world, const std::string& directory, bool shadows);
}
