#include "WorldSky.h"
#include "OgreWorld.h"
#include "gfx/SoldierOutfit.h"
#include "Animation/OgreBone.h"
#include "Animation/OgreSkeletonInstance.h"
#include "OgreHlmsManager.h"
#include "OgreHlmsPbsDatablock.h"
#include "OgreItem.h"
#include "OgreMeshManager2.h"
#include "OgreOldSkeletonManager.h"
#include "OgreRenderSystem.h"
#include "OgreRoot.h"
#include "OgreSceneManager.h"
#include "OgreSkeleton.h"
#include "OgreSubMesh2.h"
#include "Vao/OgreVaoManager.h"
#include "Vao/OgreVertexArrayObject.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace platform {
// The body for one appearance: the shared bind mesh with this actor's six region colours as vertex colours.
Ogre::MeshPtr OgreWorld::soldierMesh(const std::array<float, 18>& colors, std::string& key, w3d::SkinStyle style) {
    using namespace Ogre;
    uint8_t rgb[18];
    key.assign("world/soldier/");
    for (int i = 0; i < 18; ++i) {
        rgb[i] = uint8_t(std::lround(std::clamp(colors[size_t(i)], 0.0f, 1.0f) * 255));
        static const char* hex = "0123456789abcdef";
        key += hex[rgb[i] >> 4];
        key += hex[rgb[i] & 15];
    }
    key += "/" + std::to_string(style.key());
    if (auto it = soldierMeshes_.find(key); it != soldierMeshes_.end()) return it->second;
    static const auto baseBody = w3d::loadSoldierSkin("assets/models/soldier/body.mhsk");
    const auto body = w3d::dressSoldier(baseBody, style);
    if (body.empty()) throw std::runtime_error("Cannot load soldier bind mesh");
    const String group = ResourceGroupManager::DEFAULT_RESOURCE_GROUP_NAME;
    const String name = "world/soldier";
    ensureDatablock(name);   // what a fading body wears all over
    constexpr int kSurfaces = int(w3d::SoldierSurface::Count);
    auto surfaceName = [&](int s) { return name + "/surface/" + std::to_string(s); };
    for (int s = 0; s < kSurfaces; ++s) {
        ensureDatablock(surfaceName(s));
        static_cast<HlmsPbsDatablock*>(root_.getHlmsManager()->getDatablock(surfaceName(s)))
            ->setRoughness(w3d::kSoldierRoughness[s]);
    }
    auto& rigs = v1::OldSkeletonManager::getSingleton();
    auto rig = rigs.getByName(name, group);
    if (!rig) {
        rig = rigs.create(name, group, true);
        // The source palette already contains each parent's motion and inverse bind.
        // Identity roots let OGRE apply these matrices directly to the bind vertices.
        for (unsigned short i = 0; i < w3d::kSoldierBones; ++i)
            rig->createBone("joint" + std::to_string(i), i);
        rig->setBindingPose();
    }
    MeshPtr mesh = MeshManager::getSingleton().createManual(key, group);
    mesh->_notifySkeleton(rig);
    // The world's uv0 and uv1 (worldgroups::GpuVert) so the world pieces light the body as legacy's main program
    // does: zones, room light, lamps by side and the flashlight are all gated on uv1 (C03 review).
    struct Vertex {
        float pos[3], normal[3];
        uint8_t colour[4];
        float uv0[2], uv1[4];   // uv1: material, glow, texture layer (-1 world), de-tiling (-1 off)
        uint8_t joints[4];
        float weights[4];
    };
    std::vector<Vertex> surfaces[kSurfaces];   // one submesh each; a triangle goes by its first corner
    for (size_t i = 0; i < body.size(); ++i) {
        const auto& v = body[i];
        auto& vertices = surfaces[int(w3d::soldierSurface(body[i - i % 3], style))];
        // Legacy (World3D.cpp, uSkin): the region is the material's 128s, its colour the actor's; alpha stays.
        const int region = std::clamp(int(v.mat + 0.5f) / 128, 0, 5);
        const float material = float(int(v.mat + 0.5f) % 64);   // legacy vMatRaw % 64; no paint receiver bits
        Vertex out{{v.x, v.y, v.z}, {v.nx, v.ny, v.nz}, {rgb[3 * region], rgb[3 * region + 1], rgb[3 * region + 2], v.a},
                   {0, 0}, {material, 0, -1, -1}, {}, {}};
        if (v.mat >= 6*128) {
            out.colour[0] = v.r;
            out.colour[1] = v.g;
            out.colour[2] = v.b;
        } else {   // the bind-space shading: cloth folds, painted skin, baked creases
            out.colour[0] = uint8_t(out.colour[0] * v.r / 255);
            out.colour[1] = uint8_t(out.colour[1] * v.g / 255);
            out.colour[2] = uint8_t(out.colour[2] * v.b / 255);
        }
        std::copy_n(v.bone, 4, out.joints);
        std::copy_n(v.weight, 4, out.weights);
        vertices.push_back(out);
    }
    const VertexElement2Vec layout{
        {VET_FLOAT3, VES_POSITION}, {VET_FLOAT3, VES_NORMAL}, {VET_UBYTE4_NORM, VES_DIFFUSE},
        {VET_FLOAT2, VES_TEXTURE_COORDINATES}, {VET_FLOAT4, VES_TEXTURE_COORDINATES},
        {VET_UBYTE4, VES_BLEND_INDICES}, {VET_FLOAT4, VES_BLEND_WEIGHTS}
    };
    auto* vaos = root_.getRenderSystem()->getVaoManager();
    for (int s = 0; s < kSurfaces; ++s) {
        auto& vertices = surfaces[s];
        if (vertices.empty()) continue;
        auto* sub = mesh->createSubMesh();
        auto* vb = vaos->createVertexBuffer(layout, vertices.size(), BT_IMMUTABLE, vertices.data(), false);
        auto* vao = vaos->createVertexArrayObject({vb}, nullptr, OT_TRIANGLE_LIST);
        sub->mVao[VpNormal].push_back(vao);
        sub->mVao[VpShadow].push_back(vao);
        sub->mMaterialName = surfaceName(s);
        for (int i = 0; i < w3d::kSoldierBones; ++i) sub->mBlendIndexToBoneIndexMap.push_back(i);
    }
    mesh->_setBounds(Aabb(Vector3(0,0,0.8f), Vector3(1,1,1.3f)), false);
    mesh->_setBoundingSphereRadius(2.6f);
    soldierMeshes_[key] = mesh;
    ++soldierMeshBuilds_;
    return mesh;
}

void OgreWorld::prewarmAppearances(const std::vector<w3d::SkinAppearance>& looks) {
    std::string key;
    for (const auto& look : looks) soldierMesh(look.colors, key, look.style);
}

void OgreWorld::prewarmSoldiers(const std::vector<std::array<float, 18>>& looks) {
    std::string key;
    for (const auto& colors : looks) soldierMesh(colors, key);
}

// One pooled item per soldier this frame; an item keeps its appearance, so a soldier takes a free item of its look.
void OgreWorld::setSoldiers(const std::vector<w3d::SkinActor>& actors) {
    using namespace Ogre;
    std::vector<bool> used(soldiers_.size(), false);
    const Quaternion modelToOgre(Vector3::UNIT_Z, Vector3::UNIT_X, Vector3::UNIT_Y);
    std::string key;
    for (const w3d::SkinActor& actor : actors) {
        MeshPtr mesh = soldierMesh(actor.colors, key, actor.style);
        size_t slot = 0;
        while (slot < soldiers_.size() && (used[slot] || soldiers_[slot].look != key)) ++slot;
        if (slot == soldiers_.size()) {
            SoldierSlot made;
            made.item = scene_.createItem(mesh);
            made.node = node_->createChildSceneNode();
            made.node->attachObject(made.item);
            made.look = key;
            auto* instance = made.item->getSkeletonInstance();
            for (int i = 0; i < w3d::kSoldierBones; ++i) instance->setManualBone(instance->getBone(size_t(i)), true);
            soldiers_.push_back(made);
            used.push_back(false);
        }
        used[slot] = true;
        SoldierSlot& s = soldiers_[slot];
        s.item->setVisible(true);
        s.node->setOrientation(Quaternion(Radian(-actor.facing), Vector3::UNIT_Y) * modelToOgre);
        s.node->setPosition(actor.x, actor.z, actor.y);
        s.node->setScale(actor.height, actor.height, actor.height);
        // C09b: a body in its last seconds fades out (legacy pose.alpha) through the slot's own copy of the soldier
        // datablock; it stops casting its shadow while it fades. Back to the shared one when the slot is reused.
        // In 1/64 steps: each new value re-sets the datablock's transparency (and flushes its renderables).
        const float alpha = std::round(std::clamp(actor.alpha, 0.0f, 1.0f) * 64) / 64;
        if (alpha != s.alpha) {
            if (alpha < 1) {
                if (!s.fade) s.fade = root_.getHlmsManager()->getDatablock("world/soldier")->clone(
                        "world/soldier/fade/" + std::to_string(slot));
                static_cast<HlmsPbsDatablock*>(s.fade)->setTransparency(alpha, HlmsPbsDatablock::Fade);
                if (s.alpha >= 1) s.item->setDatablock(s.fade);
            } else {
                for (unsigned k = 0; k < mesh->getNumSubMeshes(); ++k)   // back to one datablock per surface
                    s.item->getSubItem(k)->setDatablock(mesh->getSubMesh(k)->mMaterialName);
            }
            s.item->setCastShadows(alpha >= 1);
            s.item->setRenderQueueGroup(alpha >= 1 ? worldsky::kLevelQueue : worldsky::kBlendQueue);   // F07e: fades over the sky
            s.alpha = alpha;
        }
        auto* instance = s.item->getSkeletonInstance();
        for (int i = 0; i < w3d::kSoldierBones; ++i) {
            const float* m = actor.bones.data() + 16*i;
            auto* bone = instance->getBone(size_t(i));
            bone->setOrientation(Quaternion(Vector3(m[0],m[1],m[2]), Vector3(m[4],m[5],m[6]), Vector3(m[8],m[9],m[10])));
            bone->setPosition(Vector3(m[12], m[13], m[14]));
        }
    }
    for (size_t i = 0; i < soldiers_.size(); ++i)
        if (!used[i]) soldiers_[i].item->setVisible(false);
}
} // namespace platform
