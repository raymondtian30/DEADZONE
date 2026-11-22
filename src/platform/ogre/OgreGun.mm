#include "OgreWorld.h"
#include "gfx/HeldGunMesh.h"
#include "OgreItem.h"
#include "OgreHlmsDatablock.h"
#include "OgreHlmsManager.h"
#include "OgreMeshManager2.h"
#include "OgreRenderSystem.h"
#include "OgreRoot.h"
#include "OgreSceneManager.h"
#include "OgreSubMesh2.h"
#include "Vao/OgreVaoManager.h"
#include "Vao/OgreVertexArrayObject.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace platform {
// C06: the gun in hand. Each distinct build (its content hash) is uploaded once into an immutable buffer and kept in a
// small cache, so the few builds a firing or reload cycle steps through are not uploaded again; only the node moves.
void OgreWorld::setHeldGun(const heldgun::Mesh& mesh, const heldgun::NodePose& pose) {
    using namespace Ogre;
    if (mesh.v.empty()) {
        hideHeldGun();
        return;
    }
    if (!gunNode_) gunNode_ = node_->createChildSceneNode();
    auto hit = std::find_if(gunCache_.begin(), gunCache_.end(), [&](const HeldGun& g) { return g.key == mesh.key; });
    if (hit == gunCache_.end()) {
        if (gunCache_.size() >= kGunCacheSize) {   // drop the least recently shown build
            HeldGun& old = gunCache_.front();
            if (old.item->isAttached()) gunNode_->detachObject(old.item);
            scene_.destroyItem(old.item);
            MeshManager::getSingleton().remove(old.mesh);
            gunCache_.erase(gunCache_.begin());
        }
        const String name = "world/gun";
        if (!root_.getHlmsManager()->getDatablockNoDefault(name)) {
            ensureDatablock(name);
            // Unlike the world's meshes, the gun's triangles are wound from their outward normals (heldgun::build):
            // cull back faces as the legacy viewmodel rasteriser does (aimed, the eye can sit inside the stock).
            auto* db = root_.getHlmsManager()->getDatablock(name);
            HlmsMacroblock mb = *db->getMacroblock();
            mb.mCullMode = CULL_CLOCKWISE;
            db->setMacroblock(mb);
        }
        HeldGun g;
        g.key = mesh.key;
        g.mesh = MeshManager::getSingleton().createManual("world/gun/" + std::to_string(meshSerial_++),
                                                          ResourceGroupManager::DEFAULT_RESOURCE_GROUP_NAME);
        auto* sub = g.mesh->createSubMesh();
        const VertexElement2Vec layout{{VET_FLOAT3, VES_POSITION}, {VET_FLOAT3, VES_NORMAL}, {VET_UBYTE4_NORM, VES_DIFFUSE}};
        static_assert(sizeof(heldgun::Vert) == 28, "held gun vertex layout changed");
        auto* vaos = root_.getRenderSystem()->getVaoManager();
        auto* vb = vaos->createVertexBuffer(layout, mesh.v.size(), BT_IMMUTABLE, const_cast<heldgun::Vert*>(mesh.v.data()),
                                            false);
        auto* vao = vaos->createVertexArrayObject({vb}, nullptr, OT_TRIANGLE_LIST);
        sub->mVao[VpNormal].push_back(vao);
        sub->mVao[VpShadow].push_back(vao);
        sub->mMaterialName = name;
        Vector3 lo(1e30f), hi(-1e30f);
        for (const auto& v : mesh.v) {
            lo.makeFloor(Vector3(v.x, v.y, v.z));
            hi.makeCeil(Vector3(v.x, v.y, v.z));
        }
        g.mesh->_setBounds(Aabb::newFromExtents(lo, hi), false);
        // OGRE measures the radius from the mesh origin (as makeMesh in OgreWorld.mm): the farthest corner.
        g.mesh->_setBoundingSphereRadius(Vector3(std::max(std::abs(lo.x), std::abs(hi.x)), std::max(std::abs(lo.y), std::abs(hi.y)),
                                                 std::max(std::abs(lo.z), std::abs(hi.z))).length());
        g.item = scene_.createItem(g.mesh);
        g.item->setCastShadows(false);   // the legacy viewmodel casts nothing into the world
        gunCache_.push_back(g);
        ++gunUploads_;
        hit = gunCache_.end() - 1;
    } else {
        std::rotate(hit, hit + 1, gunCache_.end());   // most recently shown last
        hit = gunCache_.end() - 1;
    }
    for (auto& g : gunCache_)
        if (&g != &*hit && g.item->isAttached()) gunNode_->detachObject(g.item);
    if (!hit->item->isAttached()) gunNode_->attachObject(hit->item);
    const double* r = pose.rot;
    gunNode_->setOrientation(Quaternion(Matrix3(Real(r[0]), Real(r[1]), Real(r[2]), Real(r[3]), Real(r[4]), Real(r[5]),
                                                Real(r[6]), Real(r[7]), Real(r[8]))));
    gunNode_->setPosition(Real(pose.pos[0]), Real(pose.pos[1]), Real(pose.pos[2]));
    gunNode_->setScale(Real(pose.scale), Real(pose.scale), Real(pose.scale));
    gunNode_->setVisible(true);
}

void OgreWorld::hideHeldGun() {
    if (gunNode_) gunNode_->setVisible(false);
}

void OgreWorld::destroyHeldGun() {
    if (!gunNode_) return;
    gunNode_->detachAllObjects();
    for (auto& g : gunCache_) {
        scene_.destroyItem(g.item);
        Ogre::MeshManager::getSingleton().remove(g.mesh);
    }
    gunCache_.clear();
    scene_.destroySceneNode(gunNode_);
    gunNode_ = nullptr;
}
} // namespace platform
