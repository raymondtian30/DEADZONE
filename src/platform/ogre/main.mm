#include "OgreAbiUtils.h"
#include "OgreRoot.h"

#include <iostream>

int main() {
    try {
        const auto abi = Ogre::generateAbiCookie();
        Ogre::Root root(&abi, "", "", "");
        root.loadPlugin("RenderSystem_Metal", false, nullptr);
        if (!root.getRenderSystemByName("Metal Rendering Subsystem")) return 1;
        std::cout << "OGRE-Next " << OGRE_VERSION_NAME << " loaded Metal\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
