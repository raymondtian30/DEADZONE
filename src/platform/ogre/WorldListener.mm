#include "WorldListener.h"
#include "core/Balance.h"

#include "CommandBuffer/OgreCbTexture.h"
#include "CommandBuffer/OgreCommandBuffer.h"
#include "OgreHlms.h"
#include "OgreHlmsManager.h"
#include "OgreHlmsPbs.h"
#include "OgreImage2.h"
#include "OgreRenderSystem.h"
#include "OgreCamera.h"
#include "OgreRoot.h"
#include "OgreSceneManager.h"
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
}

void WorldListener::setView(const w3d::View& view) {
    exposure_ = view.exposure;
    storey_ = view.storey;
    torch_ = view.flashlight;
    std::copy_n(view.ambIn, 3, ambIn_);
    fog_ = worldfog::fromView(view);
    sky_ = worldsky::fromView(view);
    eye_[0] = float(view.ex), eye_[1] = float(view.ey), eye_[2] = float(view.ez);
    worldwet::pack(view, wet_);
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
    if (glslNoConst_) hlms->_setProperty("dz_glsl_no_const", 1);
    if (!casterPass) {
        hlms->_setProperty(kGrids, 1);
    }
    // W10: instanced scanned models are scaled non-uniformly; OGRE's adjugate normal matrix keeps their normals
    // exact (legacy scales each normal by the inverse of the fit).
    hlms->_setProperty("accurate_non_uniform_scaled_normals", 1);
}

uint32_t WorldListener::getPassBufferSize(const Ogre::CompositorShadowNode*, bool casterPass, bool,
                                          Ogre::SceneManager*) const {
    return casterPass ? 0u : uint32_t((12 + worldfog::kFloats + 12 + worldsky::kFloats + worldwet::kFloats + 4) * sizeof(float));
}

float* WorldListener::preparePassBuffer(const Ogre::CompositorShadowNode*, bool casterPass, bool,
                                        Ogre::SceneManager* sceneManager, float* p) {
    if (casterPass) return p;
    // World extent of one paint/zone plane, followed by storey, fog limit, shadow strength and paint plane count.
    *p++ = paint_.w * paint_.cell;
    *p++ = float(std::max(1, paint_.h / paintLayers_)) * paint_.cell;
    *p++ = zones_.w * zones_.cell;
    *p++ = float(std::max(1, zones_.h / 2)) * zones_.cell;
    *p++ = storey_;
    *p++ = fog_.max;
    *p++ = sunShadow_;   // dzGrid1.z (W09)
    *p++ = float(paintLayers_);
    p = std::copy_n(ambIn_, 3, p);
    *p++ = torch_;
    p = worldfog::pack(fog_, fogOn_, p);   // dzFog, dzSun, dzSunCol (F01)
    // The rendering camera's axes in world space (right, up, back), so the pieces can turn a view-space position
    // into a world-space ray. The first-person pass shares the world camera's axes (C05).
    Ogre::Quaternion axes = Ogre::Quaternion::IDENTITY;
    if (const Ogre::Camera* camera = sceneManager ? sceneManager->getCamerasInProgress().renderingCamera : nullptr)
        axes = camera->getDerivedOrientation();
    // Their w: the eye in game space (F02c's rain sheets hang in the world).
    int i = 0;
    for (const Ogre::Vector3& axis : {axes.xAxis(), axes.yAxis(), axes.zAxis()}) {
        *p++ = axis.x, *p++ = axis.y, *p++ = axis.z;
        *p++ = eye_[i++];
    }
    p = worldsky::pack(sky_, p);   // dzSkyTop, dzSkyHorizon, dzSkyMisc (F02a)
    p = std::copy_n(wet_, worldwet::kFloats, p);   // dzWet, dzLampPos, dzLampCol (F02d/e)
    *p++ = exposure_;   // dzLook.xy, same curve as core/ToneMap.h
    *p++ = float(bal::TONE_KNEE);
    *p++ = hdr_ ? 1.0f : 0.0f, *p++ = 0;   // dzLook.z
    return p;
}

void WorldListener::hlmsTypeChanged(bool casterPass, Ogre::CommandBuffer* commandBuffer, const Ogre::HlmsDatablock*,
                                    size_t texUnit) {
    if (casterPass) return;
    *commandBuffer->addCommand<Ogre::CbTexture>() = Ogre::CbTexture(uint16_t(texUnit++), paint_.texture, nearest_);
    *commandBuffer->addCommand<Ogre::CbTexture>() = Ogre::CbTexture(uint16_t(texUnit), zones_.texture, nearest_);
}
} // namespace platform
