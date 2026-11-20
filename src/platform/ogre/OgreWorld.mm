#include "OgreWorld.h"

#include "OgreSpace.h"

#include "OgreArchiveManager.h"
#include "OgreCamera.h"
#include "OgreHlmsManager.h"
#include "OgreHlmsUnlit.h"
#include "OgreHlmsUnlitDatablock.h"
#include "OgreManualObject2.h"
#include "OgreRoot.h"
#include "OgreSceneManager.h"

#include <stdexcept>

namespace platform {
namespace {
const char* const kStaticBlock = "world/unlit-vertex-colour";

Ogre::Vector3 vec(const ogrespace::V3& v) {
    return {Ogre::Real(v.x), Ogre::Real(v.y), Ogre::Real(v.z)};
}
} // namespace

OgreWorld::OgreWorld(Ogre::Root& root, Ogre::SceneManager& scene, Ogre::Camera& camera, const std::string& mediaDir)
    : scene_(scene), camera_(camera) {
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
    // The legacy renderer never culls (glDisable(GL_CULL_FACE)), and some builders leave one-sided faces
    // that are seen from behind. Keep that until a block shows culling hides nothing.
    Ogre::HlmsMacroblock macro;
    macro.mCullMode = Ogre::CULL_NONE;
    if (!unlit_->getDatablock(kStaticBlock))
        unlit_->createDatablock(kStaticBlock, kStaticBlock, macro, Ogre::HlmsBlendblock(), Ogre::HlmsParamVec());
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
    if (!static_) return;
    node_->detachObject(static_);
    scene_.destroyManualObject(static_);
    static_ = nullptr;
}

void OgreWorld::setStatic(const w3d::MeshData& mesh) {
    clearStatic();
    stats_ = {};
    ogrespace::OrientStats orient;
    const std::vector<uint32_t> idx = ogrespace::orient(mesh, orient);
    stats_.flipped = orient.flipped;
    stats_.degenerate = orient.degenerate;
    stats_.triangles = idx.size() / 3;
    if (idx.empty()) return;
    static_ = scene_.createManualObject();
    static_->estimateVertexCount(mesh.v.size());
    static_->estimateIndexCount(idx.size());
    static_->begin(kStaticBlock, Ogre::OT_TRIANGLE_LIST);
    for (const w3d::Vert& v : mesh.v) {
        static_->position(vec(ogrespace::toOgre(v.x, v.y, v.z)));
        static_->normal(vec(ogrespace::toOgre(v.nx, v.ny, v.nz)));
        static_->colour(v.r / 255.f, v.g / 255.f, v.b / 255.f, v.a / 255.f);
    }
    for (uint32_t i : idx) static_->index(i);
    static_->end();
    node_->attachObject(static_);
}
} // namespace platform
