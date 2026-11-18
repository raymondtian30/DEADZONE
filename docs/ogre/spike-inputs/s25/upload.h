#include "OgreHlmsPbs.h"
#include "OgreHlmsPbsDatablock.h"
#include "OgreManualObject2.h"
#include <fstream>
#include <array>
#include <map>
#include <unordered_map>
#include <vector>
#include "Vao/OgreVertexArrayObject.h"
#include "Vao/OgreIndexBufferPacked.h"
struct SourceVertex {
    float x,y,z,nx,ny,nz;
    unsigned char rgba[4];
    float mat,glow,u,v,layer;
};
static_assert(sizeof(SourceVertex)==48);
using Tri=std::array<uint32_t,3>;
using Group=std::array<int,3>;
// S25: combined=true also uploads cutouts (alpha-tested checker) and glass (blended).
// Cutout/glass groups use sentinel keys {-1,..} and {-2,..} so they get their own datablocks.
void uploadMap(Ogre::SceneManager* scene, Ogre::HlmsPbs* pbs, bool combined=false) {
    std::ifstream in("s08/compound.dzm",std::ios::binary);
    char magic[8]; uint32_t nv,ni;
    in.read(magic,8); in.read((char*)&nv,4); in.read((char*)&ni,4);
    if(std::string(magic,8)!="DZMAP001" || nv!=466837 || ni!=921900) throw std::runtime_error("unexpected snapshot");
    std::vector<SourceVertex> verts(nv);
    in.read((char*)verts.data(),nv*sizeof(SourceVertex));
    std::map<Group,std::vector<Tri>> groups;
    unsigned leaves=0,glass=0,flipped=0,degenerate=0;
    auto pos=[](const SourceVertex& v){return Ogre::Vector3(v.x,v.z,-v.y);};
    auto norm=[](const SourceVertex& v){return Ogre::Vector3(v.nx,v.nz,-v.ny);};
    for(unsigned i=0;i<ni;i+=3) {
        Tri t;
        if(!in.read((char*)t.data(),12)) throw std::runtime_error("short index list");
        auto &a=verts.at(t[0]), &b=verts.at(t[1]), &c=verts.at(t[2]);
        Group key{int(a.mat),int(b.mat),int(c.mat)};
        if(a.mat==20 || a.layer < -1.5f){ ++leaves; if(!combined) continue; key={-1,0,0}; }
        else if(a.mat==15){ ++glass; if(!combined) continue; key={-2,0,0}; }
        auto cross=(pos(b)-pos(a)).crossProduct(pos(c)-pos(a));
        if(cross.squaredLength()==0) ++degenerate;
        if(cross.dotProduct(norm(a)+norm(b)+norm(c))<0){std::swap(t[1],t[2]); ++flipped;}
        groups[key].push_back(t);
    }
    std::cout<<"excluded "<<leaves<<" "<<glass<<" reversed "<<flipped<<" degenerate "<<degenerate<<std::endl;
    Ogre::Vector3 lo(1e9f),hi(-1e9f);
    for(auto &[key,tris]:groups){
        std::string name="m"+std::to_string(key[0])+"_"+std::to_string(key[1])+"_"+std::to_string(key[2]);
        auto* mat=static_cast<Ogre::HlmsPbsDatablock*>(pbs->createDatablock(name,name,Ogre::HlmsMacroblock(),Ogre::HlmsBlendblock(),{}));
        mat->setDiffuse(Ogre::Vector3(0.45f));
        if(key[0]==-1){
            Ogre::HlmsSamplerblock sampler; sampler.mU=sampler.mV=Ogre::TAM_WRAP;
            mat->setTexture(Ogre::PBSM_DIFFUSE,"cutout_checker.png",&sampler);
            mat->setAlphaTest(Ogre::CMPF_GREATER_EQUAL);
            mat->setAlphaTestThreshold(0.5f);
            mat->setTwoSidedLighting(true);
        } else if(key[0]==-2){
            mat->setDiffuse(Ogre::Vector3(0.55f,0.65f,0.7f));
            mat->setTransparency(0.35f,Ogre::HlmsPbsDatablock::Transparent);
        }
        size_t uploaded=0;
        for(size_t first=0;first<tris.size();first+=16000){
            size_t end=std::min(first+16000,tris.size());
            auto* obj=scene->createManualObject();
            std::unordered_map<uint32_t,uint32_t> local;
            std::vector<uint32_t> draw;
            obj->estimateVertexCount((end-first)*3);obj->estimateIndexCount((end-first)*3);
            obj->begin(name,Ogre::OT_TRIANGLE_LIST);
            for(size_t j=first;j<end;++j) for(uint32_t idx:tris[j]){
                auto [it,added]=local.emplace(idx,local.size());
                draw.push_back(it->second);
                if(!added)continue;
                auto &v=verts[idx]; auto p=pos(v);
                obj->position(p); obj->normal(norm(v));
                obj->colour(v.rgba[0]/255.f,v.rgba[1]/255.f,v.rgba[2]/255.f);
                obj->textureCoord(v.u,v.v);obj->textureCoord(v.mat,v.layer);
                lo.makeFloor(p); hi.makeCeil(p);
            }
            for(auto i:draw)obj->index(i);
            auto* section=obj->end();
            uploaded+=section->getVaos(Ogre::VpNormal)[0]->getIndexBuffer()->getNumElements();
            scene->getRootSceneNode()->createChildSceneNode()->attachObject(obj);
        }
        std::cout<<"group "<<key[0]<<" "<<key[1]<<" "<<key[2]<<" "<<uploaded/3<<std::endl;
    }
    std::cout<<"bounds "<<std::setprecision(10)<<lo.x<<" "<<lo.y<<" "<<lo.z<<" "<<hi.x<<" "<<hi.y<<" "<<hi.z<<std::endl;
}
