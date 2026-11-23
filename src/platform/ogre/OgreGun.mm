#include "OgreCamera.h"
#include "OgreWorld.h"
#include "FirstPerson.h"
#include "gfx/HeldGunMesh.h"
#include "OgreHlmsManager.h"
#include "OgreHlmsUnlit.h"
#include "OgreHlmsUnlitDatablock.h"
#include "OgreItem.h"
#include "OgreMeshManager2.h"
#include "OgreRenderSystem.h"
#include "OgreRoot.h"
#include "OgreSceneManager.h"
#include "OgreSubItem.h"
#include "OgreSubMesh2.h"
#include "Vao/OgreVaoManager.h"
#include "Vao/OgreVertexArrayObject.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace platform {
namespace {
// The held item's datablocks: unlit (the corners carry legacy's lighting, heldgun::shade), back faces culled as the
// legacy rasteriser culls them (heldgun::build winds every triangle from its outward normal). Glass blends over what
// is behind it without writing depth, after the opaque parts (render-queue sub-groups: veil 0, opaque 1, glass 2).
const char* const kOpaque = "viewmodel/held";
const char* const kGlass = "viewmodel/held-glass";

// The frame is sRGB and shading works in linear light, so legacy's (sRGB) colours go up as linear floats; 8-bit
// linear would band in the dark parts of a gun.
struct UploadVert {
    float x, y, z, r, g, b, a;
};
const float* srgbToLinear() {
    static float table[256];
    static bool made = false;
    if (!made) {
        for (int i = 0; i < 256; ++i) {
            const double c = i / 255.0;
            table[i] = float(c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4));
        }
        made = true;
    }
    return table;
}

void ensureHeldDatablock(Ogre::HlmsUnlit* unlit, Ogre::HlmsManager* manager, const char* name, bool glass) {
    if (manager->getDatablockNoDefault(name)) return;
    Ogre::HlmsMacroblock mb;
    mb.mCullMode = Ogre::CULL_CLOCKWISE;
    Ogre::HlmsBlendblock bb;
    if (glass) {
        mb.mDepthWrite = false;
        bb.setBlendType(Ogre::SBT_TRANSPARENT_ALPHA);
    }
    unlit->createDatablock(name, name, mb, bb, Ogre::HlmsParamVec());
}
} // namespace

void OgreWorld::setHeldItem(const heldgun::Mesh& mesh, const m3::Xform& pose, const m3::Camera& lens,
                            const heldgun::Light& light, const std::vector<heldgun::Vert>& extraGlass) {
    using namespace Ogre;
    VaoManager* vaos = root_.getRenderSystem()->getVaoManager();
    if (vaos->getFrameCount() == lastHeldFrame_)
        throw std::logic_error("OgreWorld::setHeldItem called twice in one frame");
    lastHeldFrame_ = vaos->getFrameCount();
    if (!heldNode_) heldNode_ = viewNode_->createChildSceneNode();
    lens_ = lens;
    placeViewmodel();

    // The pose as the node's transform (FirstPerson.h: camera-local space is the mirrored model space).
    double m[9], t[3];
    firstperson::poseToNode(pose, m, t);
    Matrix3 rotation;
    Vector3 scale, shear;
    Matrix3(Real(m[0]), Real(m[1]), Real(m[2]), Real(m[3]), Real(m[4]), Real(m[5]), Real(m[6]), Real(m[7]), Real(m[8]))
        .QDUDecomposition(rotation, scale, shear);
    heldNode_->setOrientation(Quaternion(rotation));
    heldNode_->setScale(scale);
    heldNode_->setPosition(Real(t[0]), Real(t[1]), Real(t[2]));
    heldNode_->setVisible(true);   // (cascades to both items: write() then hides an empty one)

    auto write = [&](HeldBuffer& buf, const std::vector<heldgun::Vert>& verts, const char* name, bool glass) {
        if (verts.empty()) {
            if (buf.item) buf.item->setVisible(false);
            return;
        }
        if (verts.size() > buf.capacity) {
            if (buf.item) {
                heldNode_->detachObject(buf.item);
                scene_.destroyItem(buf.item);
                MeshManager::getSingleton().remove(buf.mesh);
                buf.item = nullptr;
                buf.capacity = 0;
            }
            ensureHeldDatablock(unlit_, root_.getHlmsManager(), name, glass);
            buf.capacity = std::max<size_t>(1024, verts.size() * 3 / 2);
            const VertexElement2Vec layout{{VET_FLOAT3, VES_POSITION}, {VET_FLOAT4, VES_DIFFUSE}};
            auto* vb = vaos->createVertexBuffer(layout, buf.capacity, BT_DYNAMIC_DEFAULT, nullptr, false);
            auto* vao = vaos->createVertexArrayObject({vb}, nullptr, OT_TRIANGLE_LIST);
            buf.mesh = MeshManager::getSingleton().createManual(std::string(name) + "/" + std::to_string(++meshSerial_),
                                                                ResourceGroupManager::DEFAULT_RESOURCE_GROUP_NAME);
            SubMesh* sub = buf.mesh->createSubMesh();
            sub->mVao[VpNormal].push_back(vao);
            sub->mVao[VpShadow].push_back(vao);
            sub->mMaterialName = name;
            buf.mesh->_setBounds(Aabb::BOX_INFINITE, false);
            buf.item = scene_.createItem(buf.mesh);
            buf.item->setRenderQueueGroup(firstperson::kQueue);
            buf.item->setCastShadows(false);   // legacy: the held items are not in the world's shadow pass
            buf.item->getSubItem(0)->setRenderQueueSubGroup(glass ? firstperson::kHeldGlassSubGroup : firstperson::kHeldSubGroup);
            heldNode_->attachObject(buf.item);
            ++heldAllocations_;
        }
        heldgun::shade(verts, pose, light, heldScratch_);
        VertexArrayObject* vao = buf.mesh->getSubMesh(0)->mVao[VpNormal][0];
        auto* vb = vao->getVertexBuffers()[0];
        const float* lin = srgbToLinear();
        auto* dst = static_cast<UploadVert*>(vb->map(0, heldScratch_.size()));
        for (const heldgun::GpuVert& v : heldScratch_)
            *dst++ = UploadVert{v.x, v.y, v.z, lin[v.r], lin[v.g], lin[v.b], v.a / 255.0f};
        vb->unmap(UO_UNMAP_ALL);
        vao->setPrimitiveRange(0, uint32_t(heldScratch_.size()));
        Vector3 lo(1e30f), hi(-1e30f);
        for (const auto& v : verts) {
            lo.makeFloor(Vector3(v.x, v.y, v.z));
            hi.makeCeil(Vector3(v.x, v.y, v.z));
        }
        buf.item->setLocalAabb(Aabb::newFromExtents(lo, hi));
        buf.item->setVisible(true);
    };
    write(heldOpaque_, mesh.v, kOpaque, false);
    if (extraGlass.empty()) {
        write(heldGlass_, mesh.glass, kGlass, true);
    } else {
        // The flash first, then the sight glass over it: legacy paints the aimed flash before the gun.
        glassScratch_ = extraGlass;
        glassScratch_.insert(glassScratch_.end(), mesh.glass.begin(), mesh.glass.end());
        write(heldGlass_, glassScratch_, kGlass, true);
    }
}

void OgreWorld::setVeil(int alpha) {
    using namespace Ogre;
    if (!veilItem_) {
        if (alpha <= 0) return;
        const char* name = "viewmodel/veil";
        auto* manager = root_.getHlmsManager();
        if (!manager->getDatablockNoDefault(name)) {
            HlmsMacroblock mb;
            mb.mCullMode = CULL_NONE;
            mb.mDepthCheck = false;
            mb.mDepthWrite = false;
            HlmsBlendblock bb;
            bb.setBlendType(SBT_TRANSPARENT_ALPHA);
            auto* db = static_cast<HlmsUnlitDatablock*>(unlit_->createDatablock(name, name, mb, bb, HlmsParamVec()));
            db->setUseColour(true);
        }
        // A quad well inside the first-person camera's range that covers its whole frustum, in camera-local space.
        const float d = 1.0f, h = 100.0f;
        const float quad[] = {-h, -h, -d, h, -h, -d, h, h, -d, -h, -h, -d, h, h, -d, -h, h, -d};
        auto* vaos = root_.getRenderSystem()->getVaoManager();
        auto* vb = vaos->createVertexBuffer({{VET_FLOAT3, VES_POSITION}}, 6, BT_IMMUTABLE, const_cast<float*>(quad), false);
        auto* vao = vaos->createVertexArrayObject({vb}, nullptr, OT_TRIANGLE_LIST);
        veilMesh_ = MeshManager::getSingleton().createManual(std::string(name) + "/" + std::to_string(++meshSerial_),
                                                            ResourceGroupManager::DEFAULT_RESOURCE_GROUP_NAME);
        SubMesh* sub = veilMesh_->createSubMesh();
        sub->mVao[VpNormal].push_back(vao);
        sub->mVao[VpShadow].push_back(vao);
        sub->mMaterialName = name;
        veilMesh_->_setBounds(Aabb::BOX_INFINITE, false);
        veilItem_ = scene_.createItem(veilMesh_);
        veilItem_->setRenderQueueGroup(firstperson::kQueue);
        veilItem_->getSubItem(0)->setRenderQueueSubGroup(firstperson::kVeilSubGroup);
        veilItem_->setCastShadows(false);
        viewNode_->attachObject(veilItem_);
    }
    veilItem_->setVisible(alpha > 0);
    if (alpha <= 0) return;
    // The frame is sRGB and blends in linear light: the colour goes up linear (legacy RGB 156, 159, 164).
    const float* lin = srgbToLinear();
    auto* db = static_cast<HlmsUnlitDatablock*>(veilItem_->getSubItem(0)->getDatablock());
    db->setColour(ColourValue(lin[156], lin[159], lin[164], std::min(255, alpha) / 255.0f));
}

void OgreWorld::hideHeldGun() {
    if (heldNode_) heldNode_->setVisible(false);
}

void OgreWorld::destroyHeldGun() {
    destroyVeil();
    destroyVignette();
    if (!heldNode_) return;
    for (HeldBuffer* buf : {&heldOpaque_, &heldGlass_}) {
        if (!buf->item) continue;
        heldNode_->detachObject(buf->item);
        scene_.destroyItem(buf->item);
        Ogre::MeshManager::getSingleton().remove(buf->mesh);
        buf->item = nullptr;
    }
    scene_.destroySceneNode(heldNode_);
    heldNode_ = nullptr;
}

void OgreWorld::destroyVeil() {
    if (!veilItem_) return;
    viewNode_->detachObject(veilItem_);
    scene_.destroyItem(veilItem_);
    Ogre::MeshManager::getSingleton().remove(veilMesh_);
    veilItem_ = nullptr;
}
} // namespace platform

namespace platform {
// F05e: legacy's canvas vignette (GameOverlays.cpp applyVignette) under the held item, in the first-person pass: the
// same rings (24 from r0 out past the corners, 128 segments, smoothstep cover from r0 to r1), placed on the
// first-person camera's screen. The frame blends in linear light, so each corner's cover is raised to what darkens a
// display value as legacy's blend does: 1 - (1 - a)^2.2.
void OgreWorld::setVignette(float r0, float r1, float maxAlpha) {
    using namespace Ogre;
    const bool show = maxAlpha > 0 && viewCamera_;
    if (vignetteItem_) vignetteItem_->setVisible(show);
    if (!show) return;
    Real left, right, top, bottom;
    viewCamera_->getFrustumExtents(left, right, top, bottom, FET_TAN_HALF_ANGLES);
    const float key[7] = {r0, r1, maxAlpha, float(left), float(right), float(top), float(bottom)};
    const bool changed = !vignetteItem_ || !std::equal(key, key + 7, vignetteKey_);
    std::copy(key, key + 7, vignetteKey_);
    constexpr int kRings = 24, kSegments = 128;
    constexpr size_t kVerts = size_t(kRings) * kSegments * 6;
    auto* vaos = root_.getRenderSystem()->getVaoManager();
    if (!vignetteItem_) {
        // F07b: one dynamic buffer, made once; aiming in and out rewrites it instead of rebuilding the mesh.
        const char* name = "viewmodel/vignette";
        auto* manager = root_.getHlmsManager();
        if (!manager->getDatablockNoDefault(name)) {
            HlmsMacroblock mb;
            mb.mCullMode = CULL_NONE;
            mb.mDepthCheck = false;
            mb.mDepthWrite = false;
            HlmsBlendblock bb;
            bb.setBlendType(SBT_TRANSPARENT_ALPHA);
            unlit_->createDatablock(name, name, mb, bb, HlmsParamVec());
        }
        const VertexElement2Vec layout{{VET_FLOAT3, VES_POSITION}, {VET_FLOAT4, VES_DIFFUSE}};
        auto* vb = vaos->createVertexBuffer(layout, kVerts, BT_DYNAMIC_DEFAULT, nullptr, false);
        auto* vao = vaos->createVertexArrayObject({vb}, nullptr, OT_TRIANGLE_LIST);
        vignetteMesh_ = MeshManager::getSingleton().createManual(std::string(name) + "/" + std::to_string(++meshSerial_),
                                                                ResourceGroupManager::DEFAULT_RESOURCE_GROUP_NAME);
        SubMesh* sub = vignetteMesh_->createSubMesh();
        sub->mVao[VpNormal].push_back(vao);
        sub->mVao[VpShadow].push_back(vao);
        sub->mMaterialName = name;
        vignetteMesh_->_setBounds(Aabb::BOX_INFINITE, false);
        vignetteItem_ = scene_.createItem(vignetteMesh_);
        vignetteItem_->setRenderQueueGroup(firstperson::kQueue);
        vignetteItem_->getSubItem(0)->setRenderQueueSubGroup(firstperson::kVignetteSubGroup);   // over the veil, under the item
        vignetteItem_->setCastShadows(false);
        viewNode_->attachObject(vignetteItem_);
        ++vignetteBuilds_;
    }
    if (changed) {
        constexpr double kMax = 1.45, kPi = 3.14159265358979;
        auto cover = [&](double r) {
            double t = std::clamp((r - r0) / (r1 - r0), 0.0, 1.0);
            t = t * t * (3 - 2 * t);
            const double a = t * maxAlpha;
            return float(1 - std::pow(1 - a, 2.2));
        };
        // A point at screen position (nx, ny), -1..1 each (x right, y down as the canvas), 1 unit before the camera.
        auto at = [&](double nx, double ny, float a) {
            const double u = (nx + 1) / 2, v = (ny + 1) / 2;
            vignetteScratch_.insert(vignetteScratch_.end(),
                                    {float(left + u * (right - left)), float(top + v * (bottom - top)), -1.0f, 0, 0, 0, a});
        };
        vignetteScratch_.clear();
        for (int i = 0; i < kRings; ++i) {
            const double ra = r0 + (kMax - r0) * i / kRings, rb = r0 + (kMax - r0) * (i + 1) / kRings;
            const float ca = cover(ra), cb = cover(rb);
            for (int s = 0; s < kSegments; ++s) {
                const double t0 = kPi * 2 * s / kSegments, t1 = kPi * 2 * (s + 1) / kSegments;
                at(std::cos(t0) * ra, std::sin(t0) * ra, ca);
                at(std::cos(t0) * rb, std::sin(t0) * rb, cb);
                at(std::cos(t1) * rb, std::sin(t1) * rb, cb);
                at(std::cos(t0) * ra, std::sin(t0) * ra, ca);
                at(std::cos(t1) * rb, std::sin(t1) * rb, cb);
                at(std::cos(t1) * ra, std::sin(t1) * ra, ca);
            }
        }
        // OGRE keeps one copy of a dynamic buffer per frame in flight: write each of them once.
        vignetteWrites_ = int(vaos->getDynamicBufferMultiplier());
    }
    if (vignetteWrites_ > 0) {
        // A dynamic buffer may be mapped once a frame (as setHeldItem).
        if (vaos->getFrameCount() == lastVignetteFrame_)
            throw std::logic_error("OgreWorld::setVignette called twice in one frame");
        lastVignetteFrame_ = vaos->getFrameCount();
        --vignetteWrites_;
        auto* vb = vignetteMesh_->getSubMesh(0)->mVao[VpNormal][0]->getVertexBuffers()[0];
        std::memcpy(vb->map(0, kVerts), vignetteScratch_.data(), vignetteScratch_.size() * sizeof(float));
        vb->unmap(UO_UNMAP_ALL);
        ++vignetteUploads_;
    }
}

void OgreWorld::destroyVignette() {
    using namespace Ogre;
    if (!vignetteItem_) return;
    viewNode_->detachObject(vignetteItem_);
    scene_.destroyItem(vignetteItem_);
    MeshManager::getSingleton().remove(vignetteMesh_);
    vignetteItem_ = nullptr;
}
} // namespace platform
