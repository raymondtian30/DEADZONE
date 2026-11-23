#pragma once

// V08: the offline review tools on OGRE. `fpsgame-ogre --gunview DIR [options] [ids]` and
// `fpsgame-ogre --soldierview [OUT.png [YAW]]` write the same pictures as build/gunview and build/soldierview (the
// CPU raster), from the shots in gfx/GunViews.h and game/SoldierSheet.h. (`--lensview` runs the game; main.mm.)

#include <string>
#include <vector>

namespace Ogre {
class Root;
class Window;
} // namespace Ogre

namespace platform {
class OgreWorld;
// args: the viewer's own arguments, as after the tool's name on its command line.
void gunView(Ogre::Root& root, Ogre::Window& window, OgreWorld& world, std::vector<std::string> args);
void soldierView(Ogre::Root& root, Ogre::Window& window, OgreWorld& world, const std::vector<std::string>& args);
} // namespace platform
