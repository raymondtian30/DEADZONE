#pragma once

#include "gfx/Model3D.h"
#include "gfx/GroundCover.h"
#include "gfx/World3D.h"
#include "gfx/HeldGunMesh.h"
#include "EnvCube.h"
#include "WorldGroups.h"
#include "WorldListener.h"

#include "OgreMesh2.h"

#include <array>
#include <map>
#include <string>
#include <vector>

namespace Ogre {
class Camera;
class HlmsPbs;
class HlmsDatablock;
class HlmsPbsDatablock;
class HlmsUnlit;
class Item;
class Light;
class Root;
class SceneManager;
class SceneNode;
class TextureGpu;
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

    // Places the camera as the legacy renderer would for this view (eye, yaw, pitch, focal, off-centre axis), and
    // lights the world with its sun and sky light (setLighting).
    void setCamera(const w3d::View& view);
    // C05: the first-person meshes (gun and hands later, C06), in m3 view space, drawn through the viewmodel lens in
    // their own pass (FirstPerson.h). An empty mesh removes them. Uploaded only when the bytes change; the pose comes
    // from setCamera, which moves them with the eye.
    void setViewmodel(const w3d::MeshData& viewSpace, const m3::Camera& lens);
    // The model-to-view pose of the meshes setViewmodel holds (identity: they are already in view space). Every
    // frame, without re-uploading them.
    void setViewmodelPose(const m3::Xform& pose);
    // W07: the game's sun direction and colour and the sky's hemisphere light, from the View (time of day, weather).
    void setLighting(const w3d::View& view);
    // C02: retain one bind mesh and update its palette and placement.
    // C02/C03: GPU-skinned soldiers. One shared skeleton; one body mesh per appearance (the six region colours baked
    // into its vertex colours, as legacy's uSkinColor picks them by region); one item per soldier, pooled and hidden
    // when unused. Bones are set by hand from each actor's bind-to-pose palette.
    bool wantsSoldiers() const override { return true; }
    void setSoldiers(const std::vector<w3d::SkinActor>& actors) override;
    void setSoldier(const w3d::SkinActor& actor) { setSoldiers({actor}); }
    // C10b: build each look's body mesh now (level load); soldierMeshBuilds() counts every mesh built, so a fight that
    // only uses prewarmed looks leaves it unchanged.
    void prewarmAppearances(const std::vector<w3d::SkinAppearance>& looks) override;
    void prewarmSoldiers(const std::vector<std::array<float, 18>>& looks) override;
    size_t soldierMeshBuilds() const { return soldierMeshBuilds_; }
    size_t soldierMeshes() const { return soldierMeshes_.size(); }
    size_t soldierItems() const { return soldiers_.size(); }
    // C06: the gun or blade in hand, in C05's first-person pass (queue firstperson::kQueue, its own lens camera). The
    // corners are lit on the CPU with the legacy viewmodel light (heldgun::shade) each frame and written into two
    // reused dynamic buffers (opaque, and blended glass); a buffer is only reallocated when a build outgrows it.
    // `extraGlass` (model space, z mirrored like the mesh) is drawn with the glass this frame only (the aimed muzzle
    // flash). Call at most once per rendered frame.
    void setHeldItem(const heldgun::Mesh& mesh, const m3::Xform& pose, const m3::Camera& lens, const heldgun::Light& light,
                     const std::vector<heldgun::Vert>& extraGlass = {});
    void hideHeldGun();
    // The smoke veil over the view (legacy drawSmokeVeil: one colour, alpha 0..255; 0 hides it), drawn first in the
    // first-person pass so the held item stays in front of it, as legacy paints the gun after the veil.
    void setVeil(int alpha);
    // F05e: legacy's canvas vignette (r0, r1 in units of the half screen, maxAlpha 0..1; 0 hides it), drawn like the
    // veil under the held item. One dynamic buffer, rewritten only when its numbers or the first-person lens change
    // (F07b). Call at most once per rendered frame.
    void setVignette(float r0, float r1, float maxAlpha);
    size_t vignetteBuilds() const { return vignetteBuilds_; }     // buffers made (one)
    size_t vignetteUploads() const { return vignetteUploads_; }   // frame copies written
    size_t heldAllocations() const { return heldAllocations_; }   // dynamic buffers created so far
    // Replaces the static geometry: one OGRE v2 mesh per datablock group (WorldGroups.h), each with its own PBS
    // datablock (W04: photo textures, normal and roughness maps, the game's vertex colour, glow), no culling.
    void setStatic(const w3d::MeshData& mesh) override;
    // Doors, cars and bullet holes, every frame: grouped like the level into pooled dynamic GPU buffers that are only
    // reallocated when a group outgrows them (capacity doubles), so steady frames create no GPU buffers (the CPU
    // grouping still allocates). Call at most once per rendered frame: OGRE multi-buffers BT_DYNAMIC_DEFAULT by
    // frame, and a second map in the same frame would overwrite the region the GPU may be reading (throws).
    void setDynamic(const w3d::MeshData& mesh) override;
    void setVehicles(const w3d::MeshData& mesh) override;   // C08e: the helicopter, in groups of its own
    size_t vehicleGroups() const { return vehicles_.size(); }
    // W10: scanned models as instances: one mesh set per model file (at its own size), shared by every placement,
    // each placement a scene node that scales and moves it. Model meshes no longer placed are released.
    bool wantsWorldSprites() const override { return true; }
    bool wantsGroundCover() const override { return true; }
    void setGroundCover(const std::vector<cover::Placement>& placements) override;
    bool wantsModelInstances() const override { return true; }
    void setModels(const std::vector<w3d::ModelPlacement>& placements) override;
    struct ModelStats {
        size_t placements = 0, models = 0, meshes = 0, items = 0, instancedTriangles = 0;
    };
    ModelStats modelStats() const;
    // W06: floor paint and zones (two stacked grids each), read by the world's PBS pieces through WorldListener.
    void setPaint(const uint32_t* rgba, int w, int h, float cell, int layers = 2) override { grids_.setPaint(rgba, w, h, cell, layers); }
    void setZones(const uint32_t* rgba, int w, int h, float cell) override { grids_.setZones(rgba, w, h, cell); }
    // F02a: legacy's sky behind the level (off until set, like the fog: fixtures keep their plain clear colour).
    void setSky(bool shown);
    void setFog(bool enabled) { grids_.setFog(enabled); }   // F01: the height fog (off until set)
    void setHdr(bool enabled) { grids_.setHdr(enabled); }
    void setGlslNoConst(bool enabled) { grids_.setGlslNoConst(enabled); }   // F06: the macOS GL3Plus harness only
    // F06: the macOS GL3Plus harness only: OGRE's Forward+ light fetch needs texture buffers its GL 4.1 path lacks.
    void disableClusteredLights();

    struct Stats {
        size_t triangles = 0, flipped = 0, degenerate = 0, mixedMaterial = 0;
        double clearMs = 0, splitMs = 0, uploadMs = 0;   // the last setStatic: release, CPU grouping, GPU upload
        size_t groupsKept = 0, groupsUploaded = 0;       // groups byte-identical to the last level kept their meshes
    };
    // What is uploaded now, read back from OGRE's own objects (for checks).
    struct Piece {
        std::string datablock;
        size_t vertices, indices;
        float lo[3], hi[3];
    };
    std::vector<Piece> uploaded() const;
    // W03b: each static group's vertex and index buffers read back from the GPU and summed (worldgroups::checksum).
    std::map<std::string, worldgroups::Checksum> readBackChecksums() const;
    size_t dynamicAllocations() const { return dynamicAllocations_; }   // buffer pairs created so far
    size_t dynamicGroups() const { return dynamic_.size(); }
    size_t dynamicBufferBytes() const;   // what the pooled dynamic buffers reserve, all frame copies included
    const Stats& stats() const { return stats_; }

private:
    void clearStatic();
    // The sky cube metal reflects (EnvCube.h): remade when the sky changes, at most every kSkyCubeFrames frames.
    void updateSkyCube(const w3d::View& view);
    static constexpr uint32_t kSkyCubeFrames = 30;
    Ogre::TextureGpu* skyCube_ = nullptr;
    envcube::Key skyCubeKey_{};
    uint32_t skyCubeFrame_ = 0;
    bool skyCubeFilled_ = false;
    std::vector<Ogre::HlmsPbsDatablock*> reflective_;   // the datablocks that sample skyCube_
    // F02a: the sky box round the eye (WorldSky.h), made once; setCamera moves it with the eye.
    void makeSky();
    Ogre::MeshPtr skyMesh_;
    Ogre::Item* skyItem_ = nullptr;
    Ogre::SceneNode* skyNode_ = nullptr;
    // W04: the PBS datablock for a group, made on first use from its name (WorldGroups.h key()).
    void ensureDatablock(const std::string& name);
    std::string paintedPhoto(const std::string& material);   // writes the grey version once; returns its file name
    void destroy(Ogre::MeshPtr& mesh, Ogre::Item* item);
    struct Group {
        Ogre::MeshPtr mesh;
        Ogre::Item* item;
        std::string datablock;
        worldgroups::Group cpu;   // what was uploaded, so an unchanged group is not uploaded again (W03a)
    };
    struct HeldBuffer {
        Ogre::MeshPtr mesh;
        Ogre::Item* item = nullptr;
        size_t capacity = 0;
    };
    HeldBuffer heldOpaque_, heldGlass_;
    Ogre::MeshPtr veilMesh_;
    Ogre::Item* veilItem_ = nullptr;
    Ogre::SceneNode* heldNode_ = nullptr;   // under viewNode_: the item's pose
    size_t heldAllocations_ = 0;
    uint64_t lastHeldFrame_ = UINT64_MAX;
    std::vector<heldgun::GpuVert> heldScratch_;
    std::vector<heldgun::Vert> glassScratch_;
    void destroyHeldGun();
    void destroyVeil();
    void destroyVignette();
    Ogre::MeshPtr vignetteMesh_;
    Ogre::Item* vignetteItem_ = nullptr;
    float vignetteKey_[7]{};
    size_t vignetteBuilds_ = 0, vignetteUploads_ = 0;
    int vignetteWrites_ = 0;
    uint64_t lastVignetteFrame_ = UINT64_MAX;   // frame copies of the dynamic buffer still to write after a change
    std::vector<float> vignetteScratch_;
    Ogre::MeshPtr soldierMesh(const std::array<float, 18>& colors, std::string& key, w3d::SkinStyle style = {});
    size_t soldierMeshBuilds_ = 0;
    std::map<std::string, Ogre::MeshPtr> soldierMeshes_;   // by region colours and equipment
    struct SoldierSlot {
        Ogre::Item* item = nullptr;
        Ogre::SceneNode* node = nullptr;
        std::string look;
        float alpha = 1;                          // C09b: the body's fade (1: the shared world/soldier datablock)
        Ogre::HlmsDatablock* fade = nullptr;      // this slot's own fading copy of world/soldier, made when first needed
    };
    std::vector<SoldierSlot> soldiers_;
    Ogre::Root& root_;
    Ogre::SceneManager& scene_;
    Ogre::Camera& camera_;
    Ogre::HlmsUnlit* unlit_ = nullptr;
    Ogre::HlmsPbs* pbs_ = nullptr;
    WorldListener grids_;
    std::vector<Ogre::Light*> lamps_;
    Ogre::Light* sun_ = nullptr;   // the game's sun (W07)
    Ogre::SceneNode* sunNode_ = nullptr;
    Ogre::SceneNode* node_ = nullptr;
    std::vector<Group> static_;
    std::vector<Group> viewmodel_;   // render queue firstperson::kQueue, under viewNode_
    Ogre::Camera* viewCamera_ = nullptr;   // firstperson::kCamera; null when the workspace has no first-person pass
    Ogre::SceneNode* viewNode_ = nullptr;   // follows the eye
    Ogre::SceneNode* posedNode_ = nullptr;   // under viewNode_: the pose (setViewmodelPose)
    m3::Camera lens_;
    w3d::View lastView_;
    void placeViewmodel();
    Ogre::MeshPtr makeMesh(const std::string& prefix, const std::string& datablock, const worldgroups::Group& group);
    struct ModelPart {
        std::array<Ogre::MeshPtr, 3> levels;
        std::array<size_t, 3> triangles{};
    };
    struct ModelMeshes {
        std::vector<ModelPart> parts;
        float size[3] = {1, 1, 1};
    };
    std::map<std::string, ModelMeshes> models_;
    struct Instance {
        w3d::ModelPlacement placement;
        ModelMeshes* model = nullptr;
        Ogre::SceneNode* node = nullptr;
        std::vector<Ogre::Item*> items;
        int band = -1;
    };
    std::vector<Instance> instances_;
    void updateDetail(Instance& in, const w3d::View& view);
    struct CoverPool {
        Ogre::MeshPtr mesh;
        struct Slot { Ogre::SceneNode* node; Ogre::Item* item; };
        std::vector<Slot> slots;
        size_t active = 0;
    };
    std::array<CoverPool, cover::Count> coverPools_;
    struct DynamicGroup {
        Ogre::MeshPtr mesh;
        Ogre::Item* item = nullptr;
        size_t vertexCapacity = 0, indexCapacity = 0;
    };
    std::map<std::string, DynamicGroup> dynamic_;
    std::map<std::string, DynamicGroup> vehicles_;   // C08e: the helicopter's own groups
    uint64_t lastVehicleFrame_ = UINT64_MAX;
    void writeGroups(const w3d::MeshData& mesh, std::map<std::string, DynamicGroup>& pool, const char* prefix);
    size_t dynamicAllocations_ = 0;
    uint64_t lastDynamicFrame_ = UINT64_MAX;
    size_t meshSerial_ = 0;
    Stats stats_;
};
} // namespace platform
