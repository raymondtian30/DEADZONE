#pragma once

#include "gfx/World3D.h"

#include "OgreMesh2.h"

#include <string>
#include <vector>

namespace Ogre {
class Camera;
class HlmsUnlit;
class Item;
class Root;
class SceneManager;
class SceneNode;
} // namespace Ogre

namespace platform {
// The game world inside OGRE's scene. Game space becomes OGRE space by the W01 rules in OgreSpace.h.
class OgreWorld final : public w3d::WorldMeshSink {
public:
    // mediaDir is the OGRE-Next Samples/Media folder holding the Hlms shader templates.
    OgreWorld(Ogre::Root& root, Ogre::SceneManager& scene, Ogre::Camera& camera, const std::string& mediaDir);
    ~OgreWorld();
    OgreWorld(const OgreWorld&) = delete;
    OgreWorld& operator=(const OgreWorld&) = delete;

    // Places the camera as the legacy renderer would for this view (eye, yaw, pitch, focal, off-centre axis).
    void setCamera(const w3d::View& view);
    // Replaces the static geometry: one OGRE v2 mesh per datablock group (WorldGroups.h). Placeholder look until
    // W04: each group's datablock is unlit vertex colour, no culling.
    void setStatic(const w3d::MeshData& mesh) override;
    void setDynamic(const w3d::MeshData&) override {}   // doors, cars and bullet holes: W03

    struct Stats {
        size_t triangles = 0, flipped = 0, degenerate = 0, mixedMaterial = 0;
    };
    // What is uploaded now, read back from OGRE's own objects (for checks).
    struct Piece {
        std::string datablock;
        size_t vertices, indices;
        float lo[3], hi[3];
    };
    std::vector<Piece> uploaded() const;
    const Stats& stats() const { return stats_; }

private:
    void clearStatic();
    struct Group {
        Ogre::MeshPtr mesh;
        Ogre::Item* item;
        std::string datablock;
    };
    Ogre::Root& root_;
    Ogre::SceneManager& scene_;
    Ogre::Camera& camera_;
    Ogre::HlmsUnlit* unlit_ = nullptr;
    Ogre::SceneNode* node_ = nullptr;
    std::vector<Group> static_;
    size_t meshSerial_ = 0;
    Stats stats_;
};
} // namespace platform
