#include "WorldListener.h"

#include "CommandBuffer/OgreCbTexture.h"
#include "CommandBuffer/OgreCommandBuffer.h"
#include "OgreHlms.h"
#include "OgreHlmsManager.h"
#include "OgreHlmsPbs.h"
#include "OgreImage2.h"
#include "OgreRenderSystem.h"
#include "OgreRoot.h"
#include "OgreTextureGpu.h"
#include "OgreTextureGpuManager.h"

#include <algorithm>
#include <cstring>

namespace platform {
namespace {
const Ogre::IdString kGrids("dz_grids");
} // namespace

WorldListener::WorldListener(Ogre::Root& root) : root_(root) {
    Ogre::HlmsSamplerblock nearest;   // legacy: GL_NEAREST, one texel per cell
    nearest.setFiltering(Ogre::TFO_NONE);
    nearest.setAddressingMode(Ogre::TAM_CLAMP);
    nearest_ = root_.getHlmsManager()->getSamplerblock(nearest);
    const uint32_t none[2] = {0, 0}, outdoors[2] = {0xFFFFFF00u, 0xFFFFFF00u};   // as legacy's empty grids
    setPaint(none, 1, 2, 1);
    setZones(outdoors, 1, 2, 1);
    uploads_ = 0;
}

WorldListener::~WorldListener() {
    auto* textures = root_.getRenderSystem()->getTextureGpuManager();
    for (Grid* g : {&paint_, &zones_})
        if (g->texture) textures->destroyTexture(g->texture);
    root_.getHlmsManager()->destroySamplerblock(nearest_);
}

void WorldListener::upload(Grid& grid, const char* name, const uint32_t* rgba, int w, int h, float cell) {
    auto* textures = root_.getRenderSystem()->getTextureGpuManager();
    if (grid.texture && (grid.w != w || grid.h != h)) {
        textures->destroyTexture(grid.texture);
        grid.texture = nullptr;
    }
    if (!grid.texture) {
        grid.texture = textures->createTexture(name, Ogre::GpuPageOutStrategy::Discard,
                                               Ogre::TextureFlags::ManualTexture, Ogre::TextureTypes::Type2D);
        grid.texture->setResolution(uint32_t(w), uint32_t(h));
        grid.texture->setPixelFormat(Ogre::PFG_RGBA8_UNORM);   // data, not colour: no sRGB conversion
        grid.texture->setNumMipmaps(1u);
        grid.texture->scheduleTransitionTo(Ogre::GpuResidency::Resident);
    }
    // 0xAABBGGRR words are R, G, B, A bytes in memory.
    const size_t bytes = size_t(w) * h * 4;
    auto* data = static_cast<uint8_t*>(OGRE_MALLOC_SIMD(bytes, Ogre::MEMCATEGORY_RESOURCE));
    std::memcpy(data, rgba, bytes);
    Ogre::Image2 image;
    image.loadDynamicImage(data, uint32_t(w), uint32_t(h), 1u, Ogre::TextureTypes::Type2D, Ogre::PFG_RGBA8_UNORM, true);
    image.uploadTo(grid.texture, 0, 0);
    grid.w = w, grid.h = h, grid.cell = cell;
    ++uploads_;
}

void WorldListener::setView(const w3d::View& view) {
    storey_ = view.storey;
    torch_ = view.flashlight;
    std::copy_n(view.ambIn, 3, ambIn_);
    std::copy_n(view.fog, 3, fog_);
    fog_[3] = view.fogPerUnit;
    fogMax_ = view.fogMax;
    sunShadow_ = view.sunShadow;   // W09: 0 no cast shadows .. 1 hard
}

void WorldListener::setPaint(const uint32_t* rgba, int w, int h, float cell, int layers) {
    upload(paint_, "world/paint", rgba, w, h, cell);
    paintLayers_ = layers;
}
void WorldListener::setZones(const uint32_t* rgba, int w, int h, float cell) { upload(zones_, "world/zones", rgba, w, h, cell); }

uint16_t WorldListener::getNumExtraPassTextures(const Ogre::HlmsPropertyVec& properties, bool casterPass) const {
    return !casterPass && Ogre::Hlms::getProperty(properties, kGrids) ? 2u : 0u;
}

void WorldListener::propertiesMergedPreGenerationStep(Ogre::Hlms* hlms, const Ogre::HlmsCache&,
                                                      const Ogre::HlmsPropertyVec&,
                                                      const Ogre::PiecesMap[Ogre::NumShaderTypes],
                                                      const Ogre::HlmsPropertyVec&, const Ogre::QueuedRenderable&) {
    if (hlms->_getProperty(Ogre::HlmsBaseProp::ShadowCaster) == 0 && hlms->_getProperty(kGrids) != 0) {
        // The two extra pass textures sit at the end of set 0, bound in this order by hlmsTypeChanged.
        const int32_t end = hlms->_getProperty(Ogre::PbsProperty::Set0TextureSlotEnd);
        hlms->_setTextureReg(Ogre::PixelShader, "dzPaint", end - 2);
        hlms->_setTextureReg(Ogre::PixelShader, "dzZones", end - 1);
    }
}

void WorldListener::preparePassHash(const Ogre::CompositorShadowNode*, bool casterPass, bool, Ogre::SceneManager*,
                                    Ogre::Hlms* hlms) {
    if (!casterPass) {
        hlms->_setProperty(kGrids, 1);
        hlms->_setProperty("dz_fixture_fog", fixtureFog_);
    }
    // W10: instanced scanned models are scaled non-uniformly; OGRE's adjugate normal matrix keeps their normals
    // exact (legacy scales each normal by the inverse of the fit).
    hlms->_setProperty("accurate_non_uniform_scaled_normals", 1);
}

uint32_t WorldListener::getPassBufferSize(const Ogre::CompositorShadowNode*, bool casterPass, bool,
                                          Ogre::SceneManager*) const {
    return casterPass ? 0u : 64u;
}

float* WorldListener::preparePassBuffer(const Ogre::CompositorShadowNode*, bool casterPass, bool, Ogre::SceneManager*,
                                        float* p) {
    if (casterPass) return p;
    // World extent of one paint/zone plane, followed by storey, fog limit, shadow strength and paint plane count.
    *p++ = paint_.w * paint_.cell;
    *p++ = float(std::max(1, paint_.h / paintLayers_)) * paint_.cell;
    *p++ = zones_.w * zones_.cell;
    *p++ = float(std::max(1, zones_.h / 2)) * zones_.cell;
    *p++ = storey_;
    *p++ = fogMax_;
    *p++ = sunShadow_;   // dzGrid1.z (W09)
    *p++ = float(paintLayers_);
    p = std::copy_n(ambIn_, 3, p);
    *p++ = torch_;
    return std::copy_n(fog_, 4, p);
}

void WorldListener::hlmsTypeChanged(bool casterPass, Ogre::CommandBuffer* commandBuffer, const Ogre::HlmsDatablock*,
                                    size_t texUnit) {
    if (casterPass) return;
    *commandBuffer->addCommand<Ogre::CbTexture>() = Ogre::CbTexture(uint16_t(texUnit++), paint_.texture, nearest_);
    *commandBuffer->addCommand<Ogre::CbTexture>() = Ogre::CbTexture(uint16_t(texUnit), zones_.texture, nearest_);
}
} // namespace platform
