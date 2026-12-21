#include "OgrePaths.h"
#include <unistd.h>
#include "OgreWorld.h"

#include "FirstPerson.h"
#include "OgreSpace.h"
#include "MaterialImages.h"
#include "MaterialCache.h"
#include "ModelDetail.h"
#include "gfx/ProceduralMaterial.h"
#include "StbImages.h"
#include "WorldGroups.h"
#include "WorldSky.h"
#include "WorldLighting.h"
#include "gfx/WorldMaterialTable.h"
#include "gfx/WorldModel.h"

#include "OgreArchiveManager.h"
#include "OgreCamera.h"
#include "OgreHlmsManager.h"
#include "OgreResourceGroupManager.h"
#include "OgreHlmsPbs.h"
#include "OgreHlmsPbsDatablock.h"
#include "OgreHlmsSamplerblock.h"
#include "OgreLight.h"
#include "OgreRenderSystem.h"
#include "OgreImage2.h"
#include "OgreTextureGpu.h"
#include "OgreTextureGpuManager.h"
#include "OgreHlmsUnlit.h"
#include "OgreHlmsUnlitDatablock.h"
#include "OgreItem.h"
#include "OgreMesh2.h"
#include "OgreMeshManager2.h"
#include "OgreRoot.h"
#include "OgreSceneManager.h"
#include "OgreSubItem.h"
#include "OgreSubMesh2.h"
#include "Vao/OgreAsyncTicket.h"
#include "Vao/OgreIndexBufferPacked.h"
#include "Vao/OgreVaoManager.h"
#include "Vao/OgreVertexArrayObject.h"
#include "Vao/OgreVertexBufferPacked.h"

#include <chrono>
#include <filesystem>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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
        {Ogre::VET_FLOAT4, Ogre::VES_TANGENT}, {Ogre::VET_FLOAT4, Ogre::VES_TEXTURE_COORDINATES}};
    return elements;
}

// The legacy renderer never culls (glDisable(GL_CULL_FACE)), and some builders leave one-sided faces
// that are seen from behind. Keep that until a block shows culling hides nothing.
// E06: the sub-group is the render queue's most significant sort key. OGRE's depth sort would order the whole glass
// group against a whole effects group by one distance per item (their AABBs), not per pane or particle. So the order
// is fixed: effects the game marks behind glass (sub-group 0, with the level), then the mist veils (F07a: legacy's
// veil pass comes after the world and before the glass), then the panes, then the other effects.
// E06a: the glass tints only what is behind it, as legacy's tintBehindGlass does.
constexpr Ogre::uint8 kVeilSubGroup = 1, kGlassSubGroup = 2, kFrontEffectsSubGroup = 3;

Ogre::HlmsMacroblock noCull() {
    Ogre::HlmsMacroblock macro;
    macro.mCullMode = Ogre::CULL_NONE;
    return macro;
}

// Byte for byte the same vertices and indices: the group's mesh can be kept.
bool sameGroup(const worldgroups::Group& a, const worldgroups::Group& b) {
    return a.verts.size() == b.verts.size() && a.idx.size() == b.idx.size() &&
           std::memcmp(a.verts.data(), b.verts.data(), b.verts.size() * sizeof(worldgroups::GpuVert)) == 0 &&
           std::memcmp(a.idx.data(), b.idx.data(), b.idx.size() * sizeof(uint32_t)) == 0;
}
} // namespace

OgreWorld::OgreWorld(Ogre::Root& root, Ogre::SceneManager& scene, Ogre::Camera& camera, const std::string& mediaDir)
    : root_(root), scene_(scene), camera_(camera), grids_(root) {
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
    pbs_ = static_cast<Ogre::HlmsPbs*>(hlms->getHlms(Ogre::HLMS_PBS));
    if (!pbs_) {
        Ogre::String folder;
        Ogre::StringVector paths;
        Ogre::HlmsPbs::getDefaultPaths(folder, paths);
        auto& archives = Ogre::ArchiveManager::getSingleton();
        Ogre::ArchiveVec libraries;
        for (const auto& path : paths) libraries.push_back(archives.load(mediaDir + "/" + path, "FileSystem", true));
        // The game's own pieces: vertex colour and glow (OGRE-Next 3.0 PBS has no vertex colour).
        libraries.push_back(archives.load("assets/ogre/hlms", "FileSystem", true));
        pbs_ = OGRE_NEW Ogre::HlmsPbs(archives.load(mediaDir + "/" + folder, "FileSystem", true), &libraries);
        hlms->registerHlms(pbs_);
    }
    pbs_->setListener(&grids_);   // the floor paint and zone grids (W06)
    pbs_->setShadowSettings(Ogre::HlmsPbs::PCF_3x3);   // as legacy's 3x3 shadow filter (W09)
    // Photo materials load through OGRE's resource system (W04).
    std::filesystem::create_directories(ogrepaths::textureCache());
    auto& resources = Ogre::ResourceGroupManager::getSingleton();
    if (!resources.resourceGroupExists("DeadzoneWorld")) {
        resources.addResourceLocation("assets/textures", "FileSystem", "DeadzoneWorld");
        resources.addResourceLocation(ogrepaths::textureCache(), "FileSystem", "DeadzoneWorld");
        resources.initialiseResourceGroup("DeadzoneWorld", false);
    }
    node_ = scene_.getRootSceneNode()->createChildSceneNode();
    viewNode_ = scene_.getRootSceneNode()->createChildSceneNode();
    posedNode_ = viewNode_->createChildSceneNode();
    viewCamera_ = scene_.findCameraNoThrow(firstperson::kCamera);   // made by the workspace's owner (main.mm)
    scene_.setForwardClustered(true, worldlighting::kClusterWidth, worldlighting::kClusterHeight,
                               worldlighting::kClusterSlices, worldlighting::kMaxLamps, 0, 0, 5, 2000);
    // The sun (W07: set from the game's View each frame in setCamera).
    sun_ = scene_.createLight();
    sunNode_ = scene_.getRootSceneNode()->createChildSceneNode();
    sunNode_->attachObject(sun_);
    sun_->setType(Ogre::Light::LT_DIRECTIONAL);
    skyCube_ = root_.getRenderSystem()->getTextureGpuManager()->createTexture(
        "world/sky-cube", Ogre::GpuPageOutStrategy::Discard, Ogre::TextureFlags::ManualTexture,
        Ogre::TextureTypes::TypeCube);
    skyCube_->setResolution(envcube::kSize, envcube::kSize, 6u);
    skyCube_->setPixelFormat(Ogre::PFG_RGBA8_UNORM_SRGB);
    skyCube_->setNumMipmaps(envcube::kMips);
    skyCube_->scheduleTransitionTo(Ogre::GpuResidency::Resident);
    setLighting(w3d::View());
    skyCubeFrame_ -= kSkyCubeFrames;   // that was a placeholder sky: the game's first one replaces it at once
    makeSky();
}

void OgreWorld::setSky(bool shown) { skyItem_->setVisible(shown); }

void OgreWorld::disableClusteredLights() { scene_.setForwardClustered(false, 1, 1, 1, 1, 0, 0, 1, 1); }

void OgreWorld::makeSky() {
    w3d::MeshData box;   // a unit sphere round the eye, scaled to just inside the far plane by setCamera
    box.ellipsoid(0, 0, 0, 1, 1, 1, worldsky::kSegments, worldsky::kRings, 0xffffff, static_cast<w3d::Mat>(worldsky::kSky));
    worldgroups::Stats stats;
    const auto groups = worldgroups::split(box, stats);
    const auto it = groups.find("world/sky");
    if (it == groups.end()) throw std::runtime_error("The sky box has no world/sky group");
    ensureDatablock(it->first);
    skyMesh_ = makeMesh("world/sky/", it->first, it->second);
    skyItem_ = scene_.createItem(skyMesh_);
    skyItem_->setCastShadows(false);
    skyItem_->setRenderQueueGroup(worldsky::kQueue);
    skyNode_ = scene_.getRootSceneNode()->createChildSceneNode();
    skyNode_->attachObject(skyItem_);
    skyItem_->setVisible(false);
}

// V14c: a cache file is written under a name of its own and renamed into place, so another running instance (two
// capture runs share the cache) never reads a half-written PNG.
static bool writeCached(const std::string& path, const platform::Image& image, const std::string& key) {
    const std::string tmp = path + ".tmp" + std::to_string(::getpid());
    std::error_code ec;
    if (!platform::StbImages().writePng(tmp, image)) {
        std::filesystem::remove(tmp, ec);   // a partial file
        return false;
    }
    const auto digest = materialcache::fingerprint(tmp);
    std::filesystem::rename(tmp, path, ec);
    if (!ec) materialcache::publish(path, key, digest);
    const bool ok = !ec;   // (remove below reuses ec)
    if (!ok) std::filesystem::remove(tmp, ec);
    return ok;
}

// Only split a packed JPEG when first needed or when the source changes.
// Missing sources must fall back even if an older conversion is still cached.
static bool cacheScanSurface(const std::filesystem::path& source, const std::string& base) {
    const std::string prefix = ogrepaths::textureCache() + "/" + base;
    const std::string xy = prefix + "_xy.png", roughPath = prefix + "_rough.png";
    const auto fingerprint = materialcache::fingerprint(source.string());
    if (fingerprint.empty()) return false;
    // Bump the revision when unpackSurface changes.
    const auto key = "scan-v1-" + fingerprint;
    if (materialcache::hit(xy, key) && materialcache::hit(roughPath, key)) return true;
    auto normal = platform::StbImages().decode(source.string());
    if (!normal) return false;
    platform::Image rough{normal->width, normal->height, {}};
    matimages::unpackSurface(normal->pixels, rough.pixels);
    return writeCached(xy, *normal, key) && writeCached(roughPath, rough, key);
}

std::string OgreWorld::paintedPhoto(const std::string& material) {
    const std::string file = material + "_painted.png";
    const std::string path = ogrepaths::textureCache() + "/" + file;
    const std::string source = "assets/textures/" + material + "_color.png";
    const auto fingerprint = materialcache::fingerprint(source);
    const auto key = "paint-v1-" + fingerprint;
    if (!fingerprint.empty() && materialcache::hit(path, key)) return file;
    if (auto image = platform::StbImages().decode(source)) {
        platform::Image grey{image->width, image->height,
                             matimages::paintedAlbedo(image->pixels.data(), size_t(image->width) * image->height)};
        if (!writeCached(path, grey, key))
            std::fprintf(stderr, "OgreWorld: could not write %s\n", path.c_str());
    }
    return file;
}

// Both backends consume the same wrapped, upsampled texels. PBS stores roughness
// separately, whereas the legacy renderer packs its inverse in normal alpha.
static void bindProcedural(Ogre::HlmsPbsDatablock* db, w3d::Mat mat, const Ogre::HlmsSamplerblock& sampler) {
    constexpr int size = w3d::procedural::kTex;
    // Bump the revision when the procedural recipe or channel conversion changes.
    const auto key = "proc-v2-" + std::to_string(mat) + "-" + std::to_string(size);
    const std::string base = std::string("dz_proc_") + w3d::kMatName[mat];
    const std::string files[] = {base + "_color.png", base + "_normal.png", base + "_rough.png"};
    const Ogre::PbsTextureTypes slots[] = {Ogre::PBSM_DIFFUSE, Ogre::PBSM_NORMAL, Ogre::PBSM_ROUGHNESS};
    const int count = mat == w3d::kFoliage ? 1 : 3;
    const auto dir = ogrepaths::textureCache() + "/";
    bool missing[3] = {};
    for (int i = 0; i < count; ++i) missing[i] = !materialcache::hit(dir + files[i], key);
    if (missing[0] || missing[1] || missing[2]) {
        platform::Image images[3];
        images[0] = {size, size, std::vector<uint8_t>(size * size * 4)};
        images[1] = images[0];
        auto& normal = images[1].pixels;
        w3d::procedural::generate(mat, images[0].pixels.data(), normal.data());
        if (missing[2]) images[2] = images[1];
        for (size_t i = 0; count == 3 && i < normal.size(); i += 4) {
            if (missing[2]) {
                std::fill_n(&images[2].pixels[i], 3, 255 - normal[i + 3]);
                images[2].pixels[i + 3] = 255;
            }
            normal[i + 3] = 255;
        }
        for (int i = 0; i < count; ++i)
            if (missing[i] && !writeCached(dir + files[i], images[i], key))
                throw std::runtime_error("Could not write procedural texture " + files[i]);
    }
    for (int i = 0; i < count; ++i) db->setTexture(slots[i], files[i], &sampler);
    if (mat == w3d::kFoliage) {
        const auto gloss = static_cast<uint8_t>(w3d::procedural::texelOf(mat, 0, 0).gloss * 255);
        db->setRoughness(1.0f - gloss / 255.0f);
        return;
    }
    db->setRoughness(1.0f);
}

void OgreWorld::ensureDatablock(const std::string& name) {
    if (root_.getHlmsManager()->getDatablockNoDefault(name)) return;
    auto* db = static_cast<Ogre::HlmsPbsDatablock*>(
        pbs_->createDatablock(name, name, noCull(), Ogre::HlmsBlendblock(), Ogre::HlmsParamVec()));
    db->setWorkflow(Ogre::HlmsPbsDatablock::MetallicWorkflow);
    db->setMetalness(0.0f);
    db->setDiffuse(Ogre::Vector3(1, 1, 1));   // the vertex colour (and photo) set the albedo
    Ogre::HlmsSamplerblock wrap;
    wrap.setAddressingMode(Ogre::TAM_WRAP);
    wrap.mMaxAnisotropy = 8;
    wrap.setFiltering(Ogre::TFO_ANISOTROPIC);
    Ogre::HlmsSamplerblock clamp = wrap;
    clamp.setAddressingMode(Ogre::TAM_CLAMP);
    auto cutout = [&] {
        db->setTwoSidedLighting(true, true, Ogre::CULL_NONE);
        // Shadow maps use fixed coverage. The camera pass lowers its cutoff with distance.
        db->setAlphaTest(Ogre::CMPF_GREATER_EQUAL, true);
        db->setAlphaTestThreshold(0.45f);
    };
    auto starts = [&](const char* prefix) { return name.rfind(prefix, 0) == 0; };
    if (starts("world/mat/")) {
        const int mat = std::atoi(name.c_str() + std::strlen("world/mat/"));
        const bool photo = mat >= 0 && mat < w3d::kMatCount && w3d::kPhotoScale[mat] > 0;
        if (photo) {
            db->setMetalness(w3d::metalness(mat));
            // OGRE's own loader (as in S11): a resource location for assets/textures, and the painted photos'
            // grey versions written once to build/ogre-textures.
            const std::string name = w3d::kMatName[mat];
            db->setTexture(Ogre::PBSM_DIFFUSE, w3d::kPhotoPainted[mat] ? paintedPhoto(name) : name + "_color.png", &wrap);
            db->setTexture(Ogre::PBSM_NORMAL, name + "_normal.png", &wrap);
            db->setTexture(Ogre::PBSM_ROUGHNESS, name + "_rough.png", &wrap);
            if (mat == w3d::kGrass) {
                // PBS samples gravel as detail 0. The world piece supplies its ground-only weight.
                db->setTexture(Ogre::PBSM_DETAIL0, "gravel_color.png", &wrap);
                db->setDetailMapWeight(0, 0);
                const float scale = w3d::kPhotoScale[w3d::kGrass] / w3d::kPhotoScale[w3d::kGravel];
                db->setDetailMapOffsetScale(0, Ogre::Vector4(0, 0, scale, scale));
            }
            db->setRoughness(1.0f);   // the map's value
            if (w3d::metalness(mat) > 0) {   // metal mirrors the sky cube (EnvCube.h)
                Ogre::HlmsSamplerblock cube = clamp;
                cube.setFiltering(Ogre::TFO_TRILINEAR);
                db->setTexture(Ogre::PBSM_REFLECTION, skyCube_, &cube);
                reflective_.push_back(db);
            }
        } else {
            bindProcedural(db, static_cast<w3d::Mat>(mat), wrap);
        }
    } else if (name == "world/effects" || name == "world/effects-behind-glass" || name == "world/veil") {
        db->setTransparency(1, Ogre::HlmsPbsDatablock::Fade);
        auto depth = noCull();
        depth.mDepthWrite = false;
        db->setMacroblock(depth);
    } else if (name == "world/glass") {
        db->setRoughness(0.05f);
        // F03: straight alpha; the world piece sets each pixel's cover and colour as legacy's glass pass.
        db->setTransparency(1.0f, Ogre::HlmsPbsDatablock::Fade);
        // E06: as in legacy, panes blend without writing depth, so a pane behind another pane (and a pane's far
        // face) still shows. Panes draw between the effects behind glass and the rest; see kGlassSubGroup.
        auto blended = noCull();
        blended.mDepthWrite = false;
        db->setMacroblock(blended);
    } else if (name == "world/sky") {
        // F02a/F07e: after the opaque level (queue worldsky::kQueue), depth tested so only uncovered pixels shade;
        // the piece colours it.
        auto sky = noCull();
        sky.mDepthWrite = false;
        db->setMacroblock(sky);
    } else if (name == "world/foliage") {
        bindProcedural(db, w3d::kFoliage, clamp);
        cutout();
    } else if (starts("world/model/") || starts("world/model-cutout/")) {
        const bool modelCutout = starts("world/model-cutout/");
        std::string asset = name.substr(modelCutout ? std::strlen("world/model-cutout/") : std::strlen("world/model/"));
        const bool packed = asset.rfind("packed/", 0) == 0;
        const std::filesystem::path path = packed ? asset.substr(7) : asset;
        // The model's folder joins the resource group the first time one of its textures is used.
        const std::string folder = path.parent_path().string();
        auto& resources = Ogre::ResourceGroupManager::getSingleton();
        if (!resources.resourceLocationExists(folder, "DeadzoneWorld")) {
            resources.addResourceLocation(folder, "FileSystem", "DeadzoneWorld");
            resources.initialiseResourceGroup("DeadzoneWorld", false);
        }
        db->setTexture(Ogre::PBSM_DIFFUSE, path.filename().string(), &clamp);
        db->setRoughness(0.7f);   // legacy: no normal map, gloss 0.3
        if (packed) {
            const std::string stem = path.stem().string();
            const auto source = path.parent_path() / (stem.substr(0, stem.size() - 2) + "_n.jpg");
            const std::string base = "dz_scan_" + stem;
            if (cacheScanSurface(source, base)) {
                db->setTexture(Ogre::PBSM_NORMAL, base + "_xy.png", &clamp);
                db->setTexture(Ogre::PBSM_ROUGHNESS, base + "_rough.png", &clamp);
                db->setRoughness(1.0f);
            }
        }
        if (modelCutout) cutout();
    } else {
        db->setRoughness(0.8f);
    }
}

OgreWorld::~OgreWorld() {
    destroyHeldGun();
    for (SoldierSlot& slot : soldiers_) {
        slot.node->detachAllObjects();
        scene_.destroyItem(slot.item);
        scene_.destroySceneNode(slot.node);
        if (slot.fade) pbs_->destroyDatablock(slot.fade->getName());   // C09b's fading copy, unused once its item is gone
    }
    soldiers_.clear();
    for (auto& [look, mesh] : soldierMeshes_) Ogre::MeshManager::getSingleton().remove(mesh);
    soldierMeshes_.clear();
    for (auto& pool : coverPools_) {
        for (auto& slot : pool.slots) {
            slot.node->detachObject(slot.item);
            scene_.destroyItem(slot.item);
            scene_.destroySceneNode(slot.node);
        }
        if (pool.mesh) Ogre::MeshManager::getSingleton().remove(pool.mesh);
    }
    setModels({});   // instances and model meshes
    if (pbs_->getListener() == &grids_) pbs_->setListener(nullptr);
    for (auto* light : lamps_) {
        auto* node = light->getParentSceneNode();
        node->detachObject(light);
        scene_.destroyLight(light);
        scene_.destroySceneNode(node);
    }
    skyNode_->detachObject(skyItem_);
    scene_.destroyItem(skyItem_);
    Ogre::MeshManager::getSingleton().remove(skyMesh_);
    scene_.destroySceneNode(skyNode_);
    sunNode_->detachObject(sun_);
    scene_.destroyLight(sun_);
    scene_.destroySceneNode(sunNode_);
    clearStatic();
    setViewmodel({}, lens_);
    scene_.destroySceneNode(posedNode_);
    scene_.destroySceneNode(viewNode_);
    for (auto& [name, g] : dynamic_)
        if (g.item) destroy(g.mesh, g.item);
    for (auto& [name, g] : vehicles_)
        if (g.item) destroy(g.mesh, g.item);
    scene_.destroySceneNode(node_);
    // The datablocks outlive this world (Root owns them), so they let go of the cube first.
    for (auto* db : reflective_) db->setTexture(Ogre::PBSM_REFLECTION, static_cast<Ogre::TextureGpu*>(nullptr));
    root_.getRenderSystem()->getTextureGpuManager()->destroyTexture(skyCube_);
}

void OgreWorld::updateSkyCube(const w3d::View& view) {
    const uint32_t frame = root_.getRenderSystem()->getVaoManager()->getFrameCount();
    const envcube::Key key = envcube::key(view);
    if (skyCubeFilled_ && (key == skyCubeKey_ || frame - skyCubeFrame_ < kSkyCubeFrames)) return;
    const std::vector<uint8_t> texels = envcube::build(view);
    auto* data = static_cast<uint8_t*>(OGRE_MALLOC_SIMD(texels.size(), Ogre::MEMCATEGORY_RESOURCE));
    std::memcpy(data, texels.data(), texels.size());
    Ogre::Image2 image;   // owns data
    image.loadDynamicImage(data, envcube::kSize, envcube::kSize, 6u, Ogre::TextureTypes::TypeCube,
                           Ogre::PFG_RGBA8_UNORM_SRGB, true, envcube::kMips);
    image.uploadTo(skyCube_, 0, envcube::kMips - 1);
    skyCubeKey_ = key;
    skyCubeFrame_ = frame;
    skyCubeFilled_ = true;
}

void OgreWorld::setLighting(const w3d::View& view) {
    // W07: the game's sun and sky light (WorldLighting.h). OGRE folds 1/pi into the diffuse colour (kD) for direct
    // light, so the sun carries pi to give legacy's albedo * light.
    grids_.setView(view);
    updateSkyCube(view);
    const size_t count = std::min(view.lights.size(), worldlighting::kMaxLamps);
    while (lamps_.size() < count) {
        auto* light = scene_.createLight();
        light->setType(Ogre::Light::LT_POINT);
        light->setCastShadows(false);
        scene_.getRootSceneNode()->createChildSceneNode()->attachObject(light);
        lamps_.push_back(light);
    }
    for (size_t i = 0; i < lamps_.size(); ++i) {
        auto* light = lamps_[i];
        light->setVisible(i < count);
        if (i >= count) continue;
        const auto& source = view.lights[i];
        const auto lamp = worldlighting::lamp(source);
        light->getParentSceneNode()->setPosition(vec(lamp.position));
        light->setDiffuseColour(source.r, source.g, source.b);
        // The world piece evaluates legacy's falloff. OGRE clusters by unsigned range;
        // the linear coefficient carries the room flag and floor base with each clustered light.
        light->setAttenuation(lamp.reach, 1, lamp.roomCode(), 0);
    }
    const worldlighting::Light l = worldlighting::fromView(view);
    constexpr float kPi = 3.14159265f;
    // The ambient path does not fold in 1/pi: ambient x 1 matched legacy's ground brightness at day (108,95,77 vs
    // 106,95,76) and night (21,24,33 vs 22,22,23); x pi was too bright (W07 record).
    constexpr float kAmbient = 1.0f;
    sun_->setDiffuseColour(l.sun[0], l.sun[1], l.sun[2]);
    sun_->setSpecularColour(l.sun[0], l.sun[1], l.sun[2]);
    sun_->setPowerScale(kPi);
    sun_->setDirection(vec(l.direction).normalisedCopy());
    sun_->setCastShadows(true);
    scene_.setAmbientLight(Ogre::ColourValue(l.upper[0], l.upper[1], l.upper[2]) * kAmbient,
                           Ogre::ColourValue(l.lower[0], l.lower[1], l.lower[2]) * kAmbient, Ogre::Vector3::UNIT_Y);
}

void OgreWorld::setCamera(const w3d::View& view) {
    setLighting(view);
    lastView_ = view;
    for (auto& in : instances_) updateDetail(in, view);
    placeViewmodel();
    const ogrespace::Basis b = ogrespace::cameraBasis(view);
    camera_.setPosition(vec(ogrespace::toOgre(view.ex, view.ey, view.ez)));
    skyNode_->setPosition(camera_.getPosition());
    skyNode_->setScale(Ogre::Vector3(Ogre::Real(view.farZ * worldsky::kRadius)));
    camera_.setOrientation(Ogre::Quaternion(vec(b.right), vec(b.up), vec(b.back)));
    const ogrespace::Extents e = ogrespace::extents(view);
    camera_.setNearClipDistance(Ogre::Real(view.nearZ));
    camera_.setFarClipDistance(Ogre::Real(view.farZ));
    camera_.setFrustumExtents(Ogre::Real(e.left), Ogre::Real(e.right), Ogre::Real(e.top), Ogre::Real(e.bottom),
                              Ogre::FET_TAN_HALF_ANGLES);
}

// C05: the first-person node and camera share the world camera's eye and axes (lean roll included); the camera has the
// viewmodel lens's extents.
void OgreWorld::placeViewmodel() {
    const ogrespace::Basis b = ogrespace::cameraBasis(lastView_);
    const Ogre::Vector3 eye = vec(ogrespace::toOgre(lastView_.ex, lastView_.ey, lastView_.ez));
    const Ogre::Quaternion axes(vec(b.right), vec(b.up), vec(b.back));
    viewNode_->setPosition(eye);
    viewNode_->setOrientation(axes);
    if (!viewCamera_) return;
    viewCamera_->setPosition(eye);
    viewCamera_->setOrientation(axes);
    const ogrespace::Extents e = firstperson::extents(lens_, lastView_);
    viewCamera_->setNearClipDistance(Ogre::Real(lens_.nearZ));
    viewCamera_->setFarClipDistance(Ogre::Real(firstperson::kFar));
    viewCamera_->setFrustumExtents(Ogre::Real(e.left), Ogre::Real(e.right), Ogre::Real(e.top), Ogre::Real(e.bottom),
                                   Ogre::FET_TAN_HALF_ANGLES);
}

void OgreWorld::setViewmodel(const w3d::MeshData& viewSpace, const m3::Camera& lens) {
    lens_ = lens;
    worldgroups::Stats split;
    auto groups = worldgroups::split(firstperson::toGroupSpace(viewSpace), split);
    // Unchanged groups keep their meshes (most frames: the gun is rebuilt only when its parts change).
    std::vector<Group> kept;
    for (Group& old : viewmodel_) {
        auto it = groups.find(old.datablock);
        const bool same = it != groups.end() && sameGroup(it->second, old.cpu);
        if (same) {
            groups.erase(it);
            kept.push_back(std::move(old));
        } else {
            posedNode_->detachObject(old.item);
            scene_.destroyItem(old.item);
            Ogre::MeshManager::getSingleton().remove(old.mesh);
        }
    }
    viewmodel_ = std::move(kept);
    for (auto& [name, group] : groups) {
        ensureDatablock(name);
        Ogre::MeshPtr meshPtr = makeMesh("world/viewmodel/", name, group);
        Ogre::Item* item = scene_.createItem(meshPtr);
        item->setRenderQueueGroup(firstperson::kQueue);
        item->setCastShadows(false);   // legacy: the held items are not in the world's shadow pass
        // The E06 order inside the first-person queue too: a scope's glass after the gun, a muzzle effect after it.
        item->getSubItem(0)->setRenderQueueSubGroup(name == "world/glass"     ? firstperson::kHeldGlassSubGroup
                                                    : name == "world/effects" ? firstperson::kHeldEffectsSubGroup
                                                                              : firstperson::kHeldSubGroup);
        posedNode_->attachObject(item);
        viewmodel_.push_back({meshPtr, item, name, std::move(group)});
    }
    placeViewmodel();
}

void OgreWorld::setViewmodelPose(const m3::Xform& pose) {
    double m[9], t[3];
    firstperson::poseToNode(pose, m, t);
    const Ogre::Matrix3 linear{Ogre::Real(m[0]), Ogre::Real(m[1]), Ogre::Real(m[2]), Ogre::Real(m[3]), Ogre::Real(m[4]),
                               Ogre::Real(m[5]), Ogre::Real(m[6]), Ogre::Real(m[7]), Ogre::Real(m[8])};
    Ogre::Matrix3 rotation;
    Ogre::Vector3 scale, shear;
    linear.QDUDecomposition(rotation, scale, shear);   // legacy poses rotate and scale; they do not shear
    posedNode_->setOrientation(Ogre::Quaternion(rotation));
    posedNode_->setScale(scale);
    posedNode_->setPosition(Ogre::Real(t[0]), Ogre::Real(t[1]), Ogre::Real(t[2]));
}

void OgreWorld::destroy(Ogre::MeshPtr& mesh, Ogre::Item* item) {
    node_->detachObject(item);
    scene_.destroyItem(item);
    Ogre::MeshManager::getSingleton().remove(mesh);   // its SubMesh destroys the VAO and both buffers
    mesh.reset();
}

void OgreWorld::clearStatic() {
    for (Group& g : static_) destroy(g.mesh, g.item);
    static_.clear();
}

void OgreWorld::setDynamic(const w3d::MeshData& mesh) {
    Ogre::VaoManager* vaos = root_.getRenderSystem()->getVaoManager();
    if (vaos->getFrameCount() == lastDynamicFrame_)
        throw std::logic_error("OgreWorld::setDynamic called twice in one frame");
    lastDynamicFrame_ = vaos->getFrameCount();
    writeGroups(mesh, dynamic_, "world/dynamic/");
}

// C08e: the helicopter in groups of its own (pooled like setDynamic's), so its flight does not stretch the bounds of
// the dynamic groups it shares materials with. It casts sun shadows like the rest of the dynamic geometry (owner's
// choice; legacy drew it without one).
void OgreWorld::setVehicles(const w3d::MeshData& mesh) {
    Ogre::VaoManager* vaos = root_.getRenderSystem()->getVaoManager();
    if (vaos->getFrameCount() == lastVehicleFrame_)
        throw std::logic_error("OgreWorld::setVehicles called twice in one frame");
    lastVehicleFrame_ = vaos->getFrameCount();
    writeGroups(mesh, vehicles_, "world/vehicle/");
}

void OgreWorld::writeGroups(const w3d::MeshData& mesh, std::map<std::string, DynamicGroup>& pool, const char* prefix) {
    Ogre::VaoManager* vaos = root_.getRenderSystem()->getVaoManager();
    worldgroups::Stats split;
    const auto groups = worldgroups::split(mesh, split);
    for (auto& [name, g] : pool)
        if (g.item && !groups.count(name)) g.item->setVisible(false);
    for (const auto& [name, group] : groups) {
        DynamicGroup& g = pool[name];
        if (group.verts.size() > g.vertexCapacity || group.idx.size() > g.indexCapacity) {
            if (g.item) {
                destroy(g.mesh, g.item);
                g.item = nullptr;   // not left dangling if creating the larger buffers throws
                g.vertexCapacity = g.indexCapacity = 0;
            }
            g.vertexCapacity = std::max<size_t>(256, group.verts.size() * 2);
            g.indexCapacity = std::max<size_t>(768, group.idx.size() * 2);
            ensureDatablock(name);
            auto* vb = vaos->createVertexBuffer(layout(), g.vertexCapacity, Ogre::BT_DYNAMIC_DEFAULT, nullptr, false);
            auto* ib = vaos->createIndexBuffer(Ogre::IndexBufferPacked::IT_32BIT, g.indexCapacity,
                                               Ogre::BT_DYNAMIC_DEFAULT, nullptr, false);
            auto* vao = vaos->createVertexArrayObject({vb}, ib, Ogre::OT_TRIANGLE_LIST);
            g.mesh = Ogre::MeshManager::getSingleton().createManual(
                prefix + std::to_string(++meshSerial_), Ogre::ResourceGroupManager::DEFAULT_RESOURCE_GROUP_NAME);
            Ogre::SubMesh* sub = g.mesh->createSubMesh();
            sub->mVao[Ogre::VpNormal].push_back(vao);
            sub->mVao[Ogre::VpShadow].push_back(vao);
            sub->mMaterialName = name;
            g.mesh->_setBounds(Ogre::Aabb::BOX_INFINITE, false);
            g.item = scene_.createItem(g.mesh);
            const bool effects = name == "world/effects" || name == "world/effects-behind-glass" || name == "world/veil";
            g.item->setCastShadows(!effects);
            if (effects || name == "world/glass") g.item->setRenderQueueGroup(worldsky::kBlendQueue);   // F07e: over the sky
            if (name == "world/glass") g.item->getSubItem(0)->setRenderQueueSubGroup(kGlassSubGroup);   // car windows
            if (name == "world/effects") g.item->getSubItem(0)->setRenderQueueSubGroup(kFrontEffectsSubGroup);
            if (name == "world/veil") g.item->getSubItem(0)->setRenderQueueSubGroup(kVeilSubGroup);   // F07a
            node_->attachObject(g.item);
            if (&pool == &dynamic_) ++dynamicAllocations_;
        }
        // BT_DYNAMIC_DEFAULT buffers are multi-buffered by OGRE: each map() writes a region the GPU is not reading.
        Ogre::VertexArrayObject* vao = g.mesh->getSubMesh(0)->mVao[Ogre::VpNormal][0];
        auto* vb = vao->getVertexBuffers()[0];
        std::memcpy(vb->map(0, group.verts.size()), group.verts.data(), group.verts.size() * sizeof(group.verts[0]));
        vb->unmap(Ogre::UO_UNMAP_ALL);
        auto* ib = vao->getIndexBuffer();
        std::memcpy(ib->map(0, group.idx.size()), group.idx.data(), group.idx.size() * sizeof(uint32_t));
        ib->unmap(Ogre::UO_UNMAP_ALL);
        vao->setPrimitiveRange(0, static_cast<uint32_t>(group.idx.size()));
        const Ogre::Vector3 lo(group.lo[0], group.lo[1], group.lo[2]), hi(group.hi[0], group.hi[1], group.hi[2]);
        g.item->setLocalAabb(Ogre::Aabb::newFromExtents(lo, hi));
        g.item->setVisible(true);
    }
}

void OgreWorld::setStatic(const w3d::MeshData& mesh) {
    using Clock = std::chrono::steady_clock;
    auto ms = [](Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
    const auto t0 = Clock::now();
    worldgroups::Stats split;
    auto groups = worldgroups::split(mesh, split);
    const auto t1 = Clock::now();
    stats_ = {split.triangles, split.flipped, split.degenerate, split.mixedMaterial, 0, ms(t0, t1), 0, 0, 0};
    // Walking re-sends the level whenever scanned models change level of detail, but most groups (walls, ground,
    // floors) come out byte for byte the same: those keep their meshes. Changed and vanished groups are released.
    std::vector<Group> kept;
    for (Group& old : static_) {
        auto it = groups.find(old.datablock);
        const bool same = it != groups.end() && sameGroup(it->second, old.cpu);
        if (same) {
            groups.erase(it);
            kept.push_back(std::move(old));
        } else {
            destroy(old.mesh, old.item);
        }
    }
    static_ = std::move(kept);
    stats_.groupsKept = static_.size();
    const auto t2 = Clock::now();
    stats_.clearMs = ms(t1, t2);
    for (auto& [name, group] : groups) {
        ensureDatablock(name);
        Ogre::MeshPtr meshPtr = makeMesh("world/static/", name, group);
        Ogre::Item* item = scene_.createItem(meshPtr);
        item->setCastShadows(name != "world/glass");   // legacy: static panes are not in its shadow pass (W09)
        // F07e/F07h: everything blended draws over the sky (the game sends only glass here; fixtures send effects too).
        if (name == "world/glass" || name == "world/effects" || name == "world/effects-behind-glass" || name == "world/veil")
            item->setRenderQueueGroup(worldsky::kBlendQueue);
        const Ogre::uint8 sub = name == "world/glass" ? kGlassSubGroup : name == "world/effects" ? kFrontEffectsSubGroup
                              : name == "world/veil" ? kVeilSubGroup : 0;
        for (size_t i = 0; i < item->getNumSubItems(); ++i) item->getSubItem(i)->setRenderQueueSubGroup(sub);
        node_->attachObject(item);
        static_.push_back({meshPtr, item, name, std::move(group)});
        ++stats_.groupsUploaded;
    }
    stats_.uploadMs = ms(t2, Clock::now());
}

size_t OgreWorld::dynamicBufferBytes() const {
    size_t bytes = 0;
    for (const auto& [name, g] : dynamic_)
        bytes += g.vertexCapacity * sizeof(worldgroups::GpuVert) + g.indexCapacity * sizeof(uint32_t);
    return bytes * root_.getRenderSystem()->getVaoManager()->getDynamicBufferMultiplier();
}

std::map<std::string, worldgroups::Checksum> OgreWorld::readBackChecksums() const {
    std::map<std::string, worldgroups::Checksum> out;
    for (const Group& g : static_) {
        Ogre::VertexArrayObject* vao = g.mesh->getSubMesh(0)->mVao[Ogre::VpNormal][0];
        Ogre::VertexBufferPacked* vb = vao->getVertexBuffers()[0];
        Ogre::IndexBufferPacked* ib = vao->getIndexBuffer();
        Ogre::AsyncTicketPtr vt = vb->readRequest(0, vb->getNumElements());
        Ogre::AsyncTicketPtr it = ib->readRequest(0, ib->getNumElements());
        const auto* verts = static_cast<const worldgroups::GpuVert*>(vt->map());   // waits for the GPU copy
        const auto* idx = static_cast<const uint32_t*>(it->map());
        out[g.datablock] = worldgroups::checksum(verts, vb->getNumElements(), idx, ib->getNumElements());
        it->unmap();
        vt->unmap();
    }
    return out;
}

Ogre::MeshPtr OgreWorld::makeMesh(const std::string& prefix, const std::string& datablock, const worldgroups::Group& group) {
    Ogre::VaoManager* vaos = root_.getRenderSystem()->getVaoManager();
    // keepAsShadow false: OGRE copies the data and the vectors stay ours.
    auto* vb = vaos->createVertexBuffer(layout(), group.verts.size(), Ogre::BT_IMMUTABLE,
                                        const_cast<worldgroups::GpuVert*>(group.verts.data()), false);
    auto* ib = vaos->createIndexBuffer(Ogre::IndexBufferPacked::IT_32BIT, group.idx.size(), Ogre::BT_IMMUTABLE,
                                       const_cast<uint32_t*>(group.idx.data()), false);
    auto* vao = vaos->createVertexArrayObject({vb}, ib, Ogre::OT_TRIANGLE_LIST);
    Ogre::MeshPtr mesh = Ogre::MeshManager::getSingleton().createManual(
        prefix + std::to_string(++meshSerial_), Ogre::ResourceGroupManager::DEFAULT_RESOURCE_GROUP_NAME);
    Ogre::SubMesh* sub = mesh->createSubMesh();
    sub->mVao[Ogre::VpNormal].push_back(vao);
    sub->mVao[Ogre::VpShadow].push_back(vao);
    const Ogre::Vector3 lo(group.lo[0], group.lo[1], group.lo[2]), hi(group.hi[0], group.hi[1], group.hi[2]);
    mesh->_setBounds(Ogre::Aabb::newFromExtents(lo, hi), false);
    // The radius is measured from the mesh origin, so take the farthest corner.
    mesh->_setBoundingSphereRadius(Ogre::Vector3(std::max(std::abs(lo.x), std::abs(hi.x)), std::max(std::abs(lo.y), std::abs(hi.y)),
                                                 std::max(std::abs(lo.z), std::abs(hi.z))).length());
    // Name the datablock on the submesh: with none, the Item asks the default Hlms for its default datablock.
    sub->mMaterialName = datablock;
    return mesh;
}

void OgreWorld::updateDetail(Instance& in, const w3d::View& view) {
    const auto& p = in.placement;
    const float dx = (p.x0 + p.x1) * 0.5f - view.ex, dy = (p.y0 + p.y1) * 0.5f - view.ey;
    const int band = modeldetail::band(dx * dx + dy * dy, in.band);
    if (band == in.band) return;
    in.band = band;
    in.items.resize(in.model->parts.size());
    for (size_t i = 0; i < in.items.size(); ++i) {
        auto& item = in.items[i];
        const auto& mesh = in.model->parts[i].levels[band];
        if (item && item->getMesh() == mesh) continue;
        if (item) {
            in.node->detachObject(item);
            scene_.destroyItem(item);
        }
        item = scene_.createItem(mesh);
        in.node->attachObject(item);
    }
}

void OgreWorld::setGroundCover(const std::vector<cover::Placement>& placements) {
    std::array<size_t, cover::Count> used{};
    for (const auto& p : placements) {
        auto& pool = coverPools_[p.kind];
        if (!pool.mesh) {
            worldgroups::Stats stats;
            const auto groups = worldgroups::split(cover::mesh(p.kind), stats);
            if (groups.empty()) continue;
            const auto& [name, group] = *groups.begin();
            ensureDatablock(name);
            pool.mesh = makeMesh("world/cover/", name, group);
        }
        const size_t index = used[p.kind]++;
        if (index == pool.slots.size()) {
            auto* node = node_->createChildSceneNode();
            auto* item = scene_.createItem(pool.mesh);
            item->setCastShadows(false);
            node->attachObject(item);
            pool.slots.push_back({node, item});
        }
        auto& slot = pool.slots[index];
        if (index >= pool.active) slot.item->setVisible(true);
        slot.node->setPosition(p.x, 0, p.y);
        slot.node->setScale(p.size, p.size, p.size);
        slot.node->setOrientation(Ogre::Quaternion(Ogre::Radian(p.lean), Ogre::Vector3::UNIT_Z) *
                                  Ogre::Quaternion(Ogre::Radian(p.yaw), Ogre::Vector3::UNIT_Y));
    }
    for (size_t k = 0; k < coverPools_.size(); ++k) {
        auto& pool = coverPools_[k];
        for (size_t i = used[k]; i < pool.active; ++i) pool.slots[i].item->setVisible(false);
        pool.active = used[k];
    }
}

void OgreWorld::setModels(const std::vector<w3d::ModelPlacement>& placements) {
    // Consume each matching instance once, including coincident duplicates.
    std::multimap<decltype(modeldetail::key(w3d::ModelPlacement{})), Instance*> old;
    for (auto& in : instances_) old.emplace(modeldetail::key(in.placement), &in);
    std::vector<Instance> kept;
    std::map<std::string, std::vector<const w3d::ModelPlacement*>> byModel;
    for (const auto& p : placements) {
        auto& pending = byModel[p.file + (p.solidOnly ? "#solid" : "")];
        const auto it = old.find(modeldetail::key(p));
        if (it == old.end()) pending.push_back(&p);
        else {
            kept.push_back(std::move(*it->second));
            old.erase(it);
        }
    }
    for (auto& entry : old) {
        Instance& in = *entry.second;
        for (Ogre::Item* item : in.items) {
            in.node->detachObject(item);
            scene_.destroyItem(item);
        }
        scene_.destroySceneNode(in.node);
    }
    instances_ = std::move(kept);
    for (auto it = models_.begin(); it != models_.end();) {
        if (byModel.count(it->first)) {
            ++it;
            continue;
        }
        for (auto& part : it->second.parts)
            for (int i = 2; i >= 0; --i)
                if (!i || part.levels[i] != part.levels[i - 1])
                    Ogre::MeshManager::getSingleton().remove(part.levels[i]);
        it = models_.erase(it);
    }
    for (const auto& [key, list] : byModel) {
        if (list.empty()) continue;
        const w3d::ModelPlacement& first = *list.front();
        ModelMeshes& model = models_[key];
        if (model.parts.empty() && worldmodel::modelSize(first.file, model.size)) {
            // The model at its own size, standing on the origin; each placement scales and moves it (W10).
            w3d::MeshData mesh;
            const float* s = model.size;
            worldmodel::append(mesh, first.file, -s[0] / 2, -s[1] / 2, 0, s[0] / 2, s[1] / 2, s[2], false, first.solidOnly);
            worldgroups::Stats split;
            for (auto& [name, group] : worldgroups::split(mesh, split)) {
                ensureDatablock(name);
                if (group.idx.empty()) continue;
                modeldetail::weld(group);
                if (!modeldetail::optimize(group, 0)) continue;
                auto& part = model.parts.emplace_back();
                part.levels[0] = makeMesh("world/model/", name, group);
                part.triangles[0] = group.idx.size() / 3;
                for (int level = 1; level < 3; ++level) {
                    auto lod = group;
                    if (modeldetail::optimize(lod, level) && lod.idx.size() / 3 < part.triangles[level - 1]) {
                        part.levels[level] = makeMesh("world/model/", name, lod);
                        part.triangles[level] = lod.idx.size() / 3;
                    } else {
                        part.levels[level] = part.levels[level - 1];
                        part.triangles[level] = part.triangles[level - 1];
                    }
                }
            }
        }
        for (const w3d::ModelPlacement* p : list) {
            Instance in;
            in.node = node_->createChildSceneNode();
            // OGRE (x, y, z) is game (x, z, y); scale the model's own size to the placement's box.
            in.node->setPosition(vec(ogrespace::toOgre((p->x0 + p->x1) / 2, (p->y0 + p->y1) / 2, p->z0)));
            const float dx = p->x1 - p->x0, dy = p->y1 - p->y0;
            in.node->setScale(((p->turns & 1) ? dy : dx) / model.size[0], (p->z1 - p->z0) / model.size[2],
                              ((p->turns & 1) ? dx : dy) / model.size[1]);
            if (p->turns) in.node->yaw(Ogre::Radian(-1.570796327f * p->turns));
            in.placement = *p;
            in.model = &model;
            updateDetail(in, lastView_);
            instances_.push_back(std::move(in));
        }
    }
}

OgreWorld::ModelStats OgreWorld::modelStats() const {
    ModelStats s;
    s.placements = instances_.size();
    s.models = models_.size();
    for (const auto& [key, m] : models_)
        for (const auto& part : m.parts)
            for (int i = 0; i < 3; ++i)
                s.meshes += !i || part.levels[i] != part.levels[i - 1];
    for (const Instance& in : instances_) {
        s.items += in.items.size();
        for (const auto& part : in.model->parts) s.instancedTriangles += part.triangles[in.band];
    }
    return s;
}

std::vector<OgreWorld::Piece> OgreWorld::uploaded() const {
    std::vector<Piece> out;
    for (const Group& g : static_) {
        const Ogre::VertexArrayObject* vao = g.mesh->getSubMesh(0)->mVao[Ogre::VpNormal][0];
        const Ogre::Aabb box = g.mesh->getAabb();
        const Ogre::Vector3 lo = box.getMinimum(), hi = box.getMaximum();
        const bool bound = g.item->getSubItem(0)->getDatablock() == root_.getHlmsManager()->getDatablockNoDefault(g.datablock);
        out.push_back({bound ? g.datablock : "unbound:" + g.datablock,
                       vao->getVertexBuffers()[0]->getNumElements(), vao->getIndexBuffer()->getNumElements(),
                       {lo.x, lo.y, lo.z}, {hi.x, hi.y, hi.z}});
    }
    return out;
}
} // namespace platform
