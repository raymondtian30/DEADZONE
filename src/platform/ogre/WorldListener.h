#pragma once

// W06: the world's extra inputs for PBS. OGRE-Next's PBS has no slot for the game's floor paint and zone grids, so
// this listener (as OGRE's own Terra sample does for its shadows) binds them as two extra pass textures and adds
// their sizes and the storey height to the pass buffer; assets/ogre/hlms reads them.

#include "OgreHlmsListener.h"
#include "gfx/World3D.h"
#include "WorldFog.h"
#include "WorldSky.h"
#include "WorldWet.h"

#include <cstdint>
#include <vector>

namespace Ogre {
class HlmsSamplerblock;
class Root;
class TextureGpu;
} // namespace Ogre

namespace platform {
class WorldListener final : public Ogre::HlmsListener {
public:
    explicit WorldListener(Ogre::Root& root);
    ~WorldListener();
    WorldListener(const WorldListener&) = delete;
    WorldListener& operator=(const WorldListener&) = delete;

    // As w3d::WorldMeshSink: two stacked grids (this floor, then the other floor), `cell` map units per texel.
    void setPaint(const uint32_t* rgba, int w, int h, float cell, int layers = 2);
    void setZones(const uint32_t* rgba, int w, int h, float cell);
    void setView(const w3d::View& view);
    // F01: the game's height fog. Off unless set: fixtures that compare colours were recorded without it; the game
    // (main.mm) turns it on, and W08 times frames both ways.
    void setFog(bool enabled) { fogOn_ = enabled; }
    // F04a: sum legacy's light terms before linearising them (docs/ogre/F04-colour.md). Off unless set, like the fog.
    void setLegacyLightSum(bool enabled) { lightSum_ = enabled; }
    // F06: the macOS GL3Plus harness only (GLSL 3.30 there): strip `const` (dz_glsl_no_const).
    void setGlslNoConst(bool enabled) { glslNoConst_ = enabled; }
    size_t uploads() const { return uploads_; }

    uint16_t getNumExtraPassTextures(const Ogre::HlmsPropertyVec& properties, bool casterPass) const override;
    void propertiesMergedPreGenerationStep(Ogre::Hlms* hlms, const Ogre::HlmsCache& passCache,
                                           const Ogre::HlmsPropertyVec& renderableCacheProperties,
                                           const Ogre::PiecesMap renderableCachePieces[Ogre::NumShaderTypes],
                                           const Ogre::HlmsPropertyVec& properties,
                                           const Ogre::QueuedRenderable& queuedRenderable) override;
    void preparePassHash(const Ogre::CompositorShadowNode* shadowNode, bool casterPass, bool dualParaboloid,
                         Ogre::SceneManager* sceneManager, Ogre::Hlms* hlms) override;
    uint32_t getPassBufferSize(const Ogre::CompositorShadowNode* shadowNode, bool casterPass, bool dualParaboloid,
                               Ogre::SceneManager* sceneManager) const override;
    float* preparePassBuffer(const Ogre::CompositorShadowNode* shadowNode, bool casterPass, bool dualParaboloid,
                             Ogre::SceneManager* sceneManager, float* passBufferPtr) override;
    void hlmsTypeChanged(bool casterPass, Ogre::CommandBuffer* commandBuffer, const Ogre::HlmsDatablock* datablock,
                         size_t texUnit) override;

private:
    struct Grid {
        Ogre::TextureGpu* texture = nullptr;
        int w = 0, h = 0;
        float cell = 1;
    };
    void upload(Grid& grid, const char* name, const uint32_t* rgba, int w, int h, float cell);
    Ogre::Root& root_;
    Grid paint_, zones_;
    int paintLayers_ = 2;
    float storey_ = 0, torch_ = 0, ambIn_[3]{}, sunShadow_ = 1;
    worldfog::Params fog_{};
    worldsky::Params sky_{};
    float eye_[3]{};   // game space (F02c)
    float wet_[worldwet::kFloats]{};   // F02d/e
    bool fogOn_ = false, lightSum_ = false, glslNoConst_ = false;
    const Ogre::HlmsSamplerblock* nearest_ = nullptr;
    size_t uploads_ = 0;
};
} // namespace platform
