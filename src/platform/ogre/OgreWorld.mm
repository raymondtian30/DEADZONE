#include "OgreWorld.h"

#include "OgreSpace.h"
#include "WorldGroups.h"

#include "OgreArchiveManager.h"
#include "OgreCamera.h"
#include "OgreHlmsManager.h"
#include "OgreHlmsUnlit.h"
#include "OgreHlmsUnlitDatablock.h"
#include "OgreItem.h"
#include "OgreMesh2.h"
#include "OgreMeshManager2.h"
#include "OgreRoot.h"
#include "OgreSceneManager.h"
#include "OgreSubItem.h"
#include "OgreSubMesh2.h"
#include "Vao/OgreIndexBufferPacked.h"
#include "Vao/OgreVaoManager.h"
#include "Vao/OgreVertexArrayObject.h"
#include "Vao/OgreVertexBufferPacked.h"

#include <stdexcept>

namespace platform {
namespace {
Ogre::Vector3 vec(const ogrespace::V3& v) {
    return {Ogre::Real(v.x), Ogre::Real(v.y), Ogre::Real(v.z)};
}

// Matches worldgroups::GpuVert.
const Ogre::VertexElement2Vec& layout() {
    static const Ogre::VertexElement2Vec elements{
        {Ogre::VET_FLOAT3, Ogre::VES_POSITION}, {Ogre::VET_FLOAT3, Ogre::VES_NORMAL},
        {Ogre::VET_UBYTE4_NORM, Ogre::VES_DIFFUSE}, {Ogre::VET_FLOAT2, Ogre::VES_TEXTURE_COORDINATES},
        {Ogre::VET_FLOAT4, Ogre::VES_TEXTURE_COORDINATES}};
    return elements;
}

// The legacy renderer never culls (glDisable(GL_CULL_FACE)), and some builders leave one-sided faces
// that are seen from behind. Keep that until a block shows culling hides nothing.
Ogre::HlmsMacroblock noCull() {
    Ogre::HlmsMacroblock macro;
    macro.mCullMode = Ogre::CULL_NONE;
    return macro;
}
} // namespace

OgreWorld::OgreWorld(Ogre::Root& root, Ogre::SceneManager& scene, Ogre::Camera& camera, const std::string& mediaDir)
    : root_(root), scene_(scene), camera_(camera) {
    auto* hlms = root.getHlmsManager();
    unlit_ = static_cast<Ogre::HlmsUnlit*>(hlms->getHlms(Ogre::HLMS_UNLIT));
    if (!unlit_) {
        Ogre::String folder;
        Ogre::StringVector paths;
        Ogre::HlmsUnlit::getDefaultPaths(folder, paths);
        auto& archives = Ogre::ArchiveManager::getSingleton();
        Ogre::ArchiveVec libraries;
        for (const auto& path : paths) libraries.push_back(archives.load(mediaDir + "/" + path, "FileSystem", true));
        unlit_ = OGRE_NEW Ogre::HlmsUnlit(archives.load(mediaDir + "/" + folder, "FileSystem", true), &libraries);
        hlms->registerHlms(unlit_);   // HlmsManager deletes it with Root
    }
    node_ = scene_.getRootSceneNode()->createChildSceneNode();
}

OgreWorld::~OgreWorld() {
    clearStatic();
    scene_.destroySceneNode(node_);
}

void OgreWorld::setCamera(const w3d::View& view) {
    const ogrespace::Basis b = ogrespace::cameraBasis(view);
    camera_.setPosition(vec(ogrespace::toOgre(view.ex, view.ey, view.ez)));
    camera_.setOrientation(Ogre::Quaternion(vec(b.right), vec(b.up), vec(b.back)));
    const ogrespace::Extents e = ogrespace::extents(view);
    camera_.setNearClipDistance(Ogre::Real(view.nearZ));
    camera_.setFarClipDistance(Ogre::Real(view.farZ));
    camera_.setFrustumExtents(Ogre::Real(e.left), Ogre::Real(e.right), Ogre::Real(e.top), Ogre::Real(e.bottom),
                              Ogre::FET_TAN_HALF_ANGLES);
}

void OgreWorld::clearStatic() {
    for (Group& g : static_) {
        node_->detachObject(g.item);
        scene_.destroyItem(g.item);
        Ogre::MeshManager::getSingleton().remove(g.mesh);   // its SubMesh destroys the VAO and both buffers
    }
    static_.clear();
}

void OgreWorld::setStatic(const w3d::MeshData& mesh) {
    clearStatic();
    worldgroups::Stats split;
    const auto groups = worldgroups::split(mesh, split);
    stats_ = {split.triangles, split.flipped, split.degenerate, split.mixedMaterial};
    Ogre::VaoManager* vaos = root_.getRenderSystem()->getVaoManager();
    for (const auto& [name, group] : groups) {
        // Placeholder look until W04: each group already has its own datablock, under its final name.
        if (!unlit_->getDatablock(name)) unlit_->createDatablock(name, name, noCull(), Ogre::HlmsBlendblock(), {});
        // keepAsShadow false: OGRE copies the data and the vectors stay ours.
        auto* vb = vaos->createVertexBuffer(layout(), group.verts.size(), Ogre::BT_IMMUTABLE,
                                            const_cast<worldgroups::GpuVert*>(group.verts.data()), false);
        auto* ib = vaos->createIndexBuffer(Ogre::IndexBufferPacked::IT_32BIT, group.idx.size(), Ogre::BT_IMMUTABLE,
                                           const_cast<uint32_t*>(group.idx.data()), false);
        auto* vao = vaos->createVertexArrayObject({vb}, ib, Ogre::OT_TRIANGLE_LIST);
        Ogre::MeshPtr meshPtr = Ogre::MeshManager::getSingleton().createManual(
            "world/static/" + std::to_string(++meshSerial_), Ogre::ResourceGroupManager::DEFAULT_RESOURCE_GROUP_NAME);
        Ogre::SubMesh* sub = meshPtr->createSubMesh();
        sub->mVao[Ogre::VpNormal].push_back(vao);
        sub->mVao[Ogre::VpShadow].push_back(vao);
        const Ogre::Vector3 lo(group.lo[0], group.lo[1], group.lo[2]), hi(group.hi[0], group.hi[1], group.hi[2]);
        meshPtr->_setBounds(Ogre::Aabb::newFromExtents(lo, hi), false);
        // The radius is measured from the mesh origin (the world origin here), so take the farthest corner.
        meshPtr->_setBoundingSphereRadius(Ogre::Vector3(std::max(std::abs(lo.x), std::abs(hi.x)),
                                                        std::max(std::abs(lo.y), std::abs(hi.y)),
                                                        std::max(std::abs(lo.z), std::abs(hi.z))).length());
        // Name the datablock on the submesh: with none, the Item would ask the default Hlms (PBS, not registered
        // until W04) for its default datablock.
        sub->mMaterialName = name;
        Ogre::Item* item = scene_.createItem(meshPtr);
        node_->attachObject(item);
        static_.push_back({meshPtr, item, name});
    }
}

std::vector<OgreWorld::Piece> OgreWorld::uploaded() const {
    std::vector<Piece> out;
    for (const Group& g : static_) {
        const Ogre::VertexArrayObject* vao = g.mesh->getSubMesh(0)->mVao[Ogre::VpNormal][0];
        const Ogre::Aabb box = g.mesh->getAabb();
        const Ogre::Vector3 lo = box.getMinimum(), hi = box.getMaximum();
        const bool bound = g.item->getSubItem(0)->getDatablock() == unlit_->getDatablock(g.datablock);
        out.push_back({bound ? g.datablock : "unbound:" + g.datablock,
                       vao->getVertexBuffers()[0]->getNumElements(), vao->getIndexBuffer()->getNumElements(),
                       {lo.x, lo.y, lo.z}, {hi.x, hi.y, hi.z}});
    }
    return out;
}
} // namespace platform
