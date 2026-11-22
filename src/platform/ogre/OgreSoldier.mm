#include "OgreWorld.h"
#include "gfx/SoldierSkin.h"
#include "Animation/OgreBone.h"
#include "Animation/OgreSkeletonInstance.h"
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

namespace platform {
void OgreWorld::setSoldier(const w3d::SkinActor& actor) {
    using namespace Ogre;
    if (!soldierItem_) {
        const auto body = w3d::loadSoldierSkin("assets/models/soldier/body.mhsk");
        if (body.empty()) throw std::runtime_error("Cannot load soldier bind mesh");
        const String group = ResourceGroupManager::DEFAULT_RESOURCE_GROUP_NAME;
        const String name = "world/soldier";
        ensureDatablock(name);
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
        soldierMesh_ = MeshManager::getSingleton().createManual(name, group);
        soldierMesh_->_notifySkeleton(rig);
        auto* sub = soldierMesh_->createSubMesh();
        struct Vertex {
            float pos[3], normal[3];
            uint8_t colour[4], joints[4];
            float weights[4];
        };
        std::vector<Vertex> vertices;
        vertices.reserve(body.size());
        for (const auto& v : body) {
            Vertex out{{v.x, v.y, v.z}, {v.nx, v.ny, v.nz}, {v.r, v.g, v.b, v.a}, {}, {}};
            std::copy_n(v.bone, 4, out.joints);
            std::copy_n(v.weight, 4, out.weights);
            vertices.push_back(out);
        }
        const VertexElement2Vec layout{
            {VET_FLOAT3, VES_POSITION}, {VET_FLOAT3, VES_NORMAL}, {VET_UBYTE4_NORM, VES_DIFFUSE},
            {VET_UBYTE4, VES_BLEND_INDICES}, {VET_FLOAT4, VES_BLEND_WEIGHTS}
        };
        auto* vaos = root_.getRenderSystem()->getVaoManager();
        auto* vb = vaos->createVertexBuffer(layout, vertices.size(), BT_IMMUTABLE, vertices.data(), false);
        auto* vao = vaos->createVertexArrayObject({vb}, nullptr, OT_TRIANGLE_LIST);
        sub->mVao[VpNormal].push_back(vao);
        sub->mVao[VpShadow].push_back(vao);
        sub->mMaterialName = name;
        for (int i = 0; i < w3d::kSoldierBones; ++i) sub->mBlendIndexToBoneIndexMap.push_back(i);
        soldierMesh_->_setBounds(Aabb(Vector3(0,0,0.8f), Vector3(1,1,1.3f)), false);
        soldierMesh_->_setBoundingSphereRadius(2.6f);
        soldierItem_ = scene_.createItem(soldierMesh_);
        soldierNode_ = node_->createChildSceneNode();
        soldierNode_->attachObject(soldierItem_);
        for (int i = 0; i < w3d::kSoldierBones; ++i) {
            auto* instance = soldierItem_->getSkeletonInstance();
            instance->setManualBone(instance->getBone(size_t(i)), true);
        }
    }
    const Quaternion modelToOgre(Vector3::UNIT_Z, Vector3::UNIT_X, Vector3::UNIT_Y);
    soldierNode_->setOrientation(Quaternion(Radian(-actor.facing), Vector3::UNIT_Y) * modelToOgre);
    soldierNode_->setPosition(actor.x, actor.z, actor.y);
    soldierNode_->setScale(actor.height, actor.height, actor.height);
    for (int i = 0; i < w3d::kSoldierBones; ++i) {
        const float* m = actor.bones.data() + 16*i;
        auto* bone = soldierItem_->getSkeletonInstance()->getBone(size_t(i));
        bone->setOrientation(Quaternion(Vector3(m[0],m[1],m[2]), Vector3(m[4],m[5],m[6]), Vector3(m[8],m[9],m[10])));
        bone->setPosition(Vector3(m[12], m[13], m[14]));
    }
}
} // namespace platform
