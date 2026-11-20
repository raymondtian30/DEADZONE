#pragma once

#include "gfx/World3D.h"

#include <string>

namespace Ogre {
class Camera;
class HlmsUnlit;
class ManualObject;
class Root;
class SceneManager;
class SceneNode;
} // namespace Ogre

namespace platform {
// The game world inside OGRE's scene. Game space becomes OGRE space by the W01 rules in OgreSpace.h.
class OgreWorld {
public:
    // mediaDir is the OGRE-Next Samples/Media folder holding the Hlms shader templates.
    OgreWorld(Ogre::Root& root, Ogre::SceneManager& scene, Ogre::Camera& camera, const std::string& mediaDir);
    ~OgreWorld();
    OgreWorld(const OgreWorld&) = delete;
    OgreWorld& operator=(const OgreWorld&) = delete;

    // Places the camera as the legacy renderer would for this view (eye, yaw, pitch, focal, off-centre axis).
    void setCamera(const w3d::View& view);
    // Replaces the static geometry. Placeholder look: unlit vertex colour, no culling.
    void setStatic(const w3d::MeshData& mesh);

    struct Stats {
        size_t triangles = 0, flipped = 0, degenerate = 0;
    };
    const Stats& stats() const { return stats_; }

private:
    void clearStatic();
    Ogre::SceneManager& scene_;
    Ogre::Camera& camera_;
    Ogre::HlmsUnlit* unlit_ = nullptr;
    Ogre::SceneNode* node_ = nullptr;
    Ogre::ManualObject* static_ = nullptr;
    Stats stats_;
};
} // namespace platform
